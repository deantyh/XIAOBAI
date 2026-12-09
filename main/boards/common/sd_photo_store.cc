#include "sd_photo_store.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include <driver/sdmmc_host.h>

#define TAG "SdPhotoStore"

namespace {
constexpr const char* kMountPoint = "/sdcard";
constexpr const char* kPhotoDir = "/sdcard/DCIM";

struct MutexGuard {
    SemaphoreHandle_t m;
    explicit MutexGuard(SemaphoreHandle_t mutex) : m(mutex) { xSemaphoreTake(m, pdMS_TO_TICKS(5000)); }
    ~MutexGuard() { xSemaphoreGive(m); }
};

bool HasPhotoExtension(const std::string& name) {
    size_t n = name.size();
    if (n < 4) return false;
    std::string ext = name.substr(n - 4);
    for (auto& c : ext) c = (char)tolower((unsigned char)c);
    return ext == ".jpg" || ext == ".jpeg";
}
} // namespace

SdPhotoStore::SdPhotoStore() {
    mutex_ = xSemaphoreCreateMutex();
}

SdPhotoStore::~SdPhotoStore() {
    if (mutex_) {
        vSemaphoreDelete(mutex_);
    }
}

bool SdPhotoStore::Mount(gpio_num_t clk, gpio_num_t cmd, gpio_num_t d0) {
    MutexGuard guard(mutex_);
    if (mounted_) {
        return true;
    }
    saved_clk_ = clk;
    saved_cmd_ = cmd;
    saved_d0_ = d0;
    // Fall through to the shared mount attempt below (mutex still held).
    if (clk == GPIO_NUM_NC || cmd == GPIO_NUM_NC || d0 == GPIO_NUM_NC) {
        ESP_LOGI(TAG, "SD card pins not configured (clk=%d cmd=%d d0=%d), skip mount",
                 clk, cmd, d0);
        mount_error_ = "SD卡引脚未配置";
        return false;
    }
    return TryMountLocked();
}

bool SdPhotoStore::RetryMount() {
    MutexGuard guard(mutex_);
    if (mounted_) {
        return true;
    }
    if (saved_clk_ == GPIO_NUM_NC || saved_cmd_ == GPIO_NUM_NC || saved_d0_ == GPIO_NUM_NC) {
        return false;
    }
    return TryMountLocked();
}

// Caller must hold mutex_.
bool SdPhotoStore::TryMountLocked() {
    // Native SDMMC controller, 1-bit mode (GOOUUU ESP32-S3-CAM slot wiring).
    // V0.2.4: try 20 MHz first — the GPIO38 BLK-line interference that forced
    // 400 kHz in V0.2.3 is gone (BLK unplugged). Falls back to 400 kHz
    // automatically if the fast attempt fails, so old behavior is preserved.
    static constexpr struct { uint32_t khz; const char* tag; } kSpeedAttempts[] = {
        { SDMMC_FREQ_DEFAULT, "20MHz" },
        { SDMMC_FREQ_PROBING, "400kHz" },
    };

    esp_vfs_fat_mount_config_t mount_config = {};
    mount_config.format_if_mount_failed = false;
    mount_config.max_files = 4;
    mount_config.allocation_unit_size = 0;

    sdmmc_card_t* card = nullptr;
    esp_err_t err = ESP_FAIL;
    for (const auto& attempt : kSpeedAttempts) {
        sdmmc_host_t host = SDMMC_HOST_DEFAULT();
        host.max_freq_khz = attempt.khz;

        sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
        slot_config.width = 1;
        slot_config.clk = saved_clk_;
        slot_config.cmd = saved_cmd_;
        slot_config.d0 = saved_d0_;
        slot_config.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

        card = nullptr;
        err = esp_vfs_fat_sdmmc_mount(kMountPoint, &host, &slot_config, &mount_config, &card);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "SD card mounted at %s (%lluMB, %s)", kMountPoint,
                     ((uint64_t)card->csd.capacity) / (1024 * 1024), attempt.tag);
            break;
        }
        ESP_LOGW(TAG, "SD mount at %s failed: 0x%x %s", attempt.tag, (unsigned)err,
                 esp_err_to_name(err));
    }
    if (err != ESP_OK) {
        char buf[96];
        snprintf(buf, sizeof(buf), "0x%x %s（卡需FAT32）", (unsigned)err, esp_err_to_name(err));
        mount_error_ = buf;
        ESP_LOGW(TAG, "SD card mount failed at all speeds: %s", buf);
        return false;
    }

    // Create the photo directory (fine if it already exists).
    struct stat st;
    if (stat(kPhotoDir, &st) != 0) {
        mkdir(kPhotoDir, 0775);
    }

    mounted_ = true;
    mount_error_.clear();
    return true;
}

std::string SdPhotoStore::SaveJpeg(const uint8_t* data, size_t len) {
    if (!mounted_ || data == nullptr || len == 0) {
        return "";
    }
    MutexGuard guard(mutex_);

    // Timestamped name; fall back to tick-based name if clock not synced.
    char base[64];
    time_t now = time(nullptr);
    struct tm tm_info;
    localtime_r(&now, &tm_info);
    if (now > 1704067200) {  // 2024-01-01
        snprintf(base, sizeof(base), "IMG_%04d%02d%02d_%02d%02d%02d",
                 tm_info.tm_year + 1900, tm_info.tm_mon + 1, tm_info.tm_mday,
                 tm_info.tm_hour, tm_info.tm_min, tm_info.tm_sec);
    } else {
        snprintf(base, sizeof(base), "IMG_%lld", (long long)(esp_timer_get_time() / 1000000));
    }

    // Resolve collisions with _1, _2, ... suffixes.
    char path[96];
    snprintf(path, sizeof(path), "%s/%s.jpg", kPhotoDir, base);
    for (int seq = 1; seq < 1000; ++seq) {
        struct stat st;
        if (stat(path, &st) != 0) {
            break;
        }
        snprintf(path, sizeof(path), "%s/%s_%d.jpg", kPhotoDir, base, seq);
    }

    FILE* f = fopen(path, "wb");
    if (f == nullptr) {
        ESP_LOGE(TAG, "Failed to open %s for writing", path);
        return "";
    }
    size_t written = fwrite(data, 1, len, f);
    int fsync_ret = fsync(fileno(f));
    fclose(f);
    if (written != len || fsync_ret != 0) {
        ESP_LOGE(TAG, "Failed to write %s (%u/%u)", path, (unsigned)written, (unsigned)len);
        remove(path);
        return "";
    }
    ESP_LOGI(TAG, "Photo saved: %s (%u bytes)", path, (unsigned)len);
    return path;
}

std::vector<std::string> SdPhotoStore::ListPhotos(size_t max_count) const {
    std::vector<std::string> photos;
    if (!mounted_) {
        return photos;
    }
    MutexGuard guard(mutex_);

    DIR* dir = opendir(kPhotoDir);
    if (dir == nullptr) {
        return photos;
    }
    struct dirent* entry;
    while ((entry = readdir(dir)) != nullptr) {
        std::string name = entry->d_name;
        if (HasPhotoExtension(name)) {
            photos.push_back(std::string(kPhotoDir) + "/" + name);
        }
    }
    closedir(dir);

    // Names embed timestamps (IMG_YYYYMMDD_HHMMSS...), so descending string
    // order == newest first.
    std::sort(photos.begin(), photos.end(), std::greater<std::string>());
    if (max_count > 0 && photos.size() > max_count) {
        photos.resize(max_count);
    }
    return photos;
}

bool SdPhotoStore::ReadPhoto(const std::string& path, uint8_t** out, size_t* out_len) const {
    *out = nullptr;
    *out_len = 0;
    if (!mounted_) {
        return false;
    }
    MutexGuard guard(mutex_);

    FILE* f = fopen(path.c_str(), "rb");
    if (f == nullptr) {
        ESP_LOGE(TAG, "Failed to open %s", path.c_str());
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 4 * 1024 * 1024) {
        fclose(f);
        return false;
    }
    // V0.2.4: 16-byte aligned — this buffer is fed straight into esp_new_jpeg,
    // which uses SIMD on ESP32-S3 and requires aligned input. heap_caps_free()
    // below is compatible with aligned allocations.
    uint8_t* buf = (uint8_t*)heap_caps_aligned_alloc(16, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buf == nullptr) {
        fclose(f);
        return false;
    }
    size_t read_len = fread(buf, 1, size, f);
    fclose(f);
    if (read_len != (size_t)size) {
        heap_caps_free(buf);
        return false;
    }
    *out = buf;
    *out_len = (size_t)size;
    return true;
}
