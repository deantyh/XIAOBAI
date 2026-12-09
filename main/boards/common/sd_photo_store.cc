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
#include <driver/sdspi_host.h>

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

bool SdPhotoStore::Mount(gpio_num_t miso, gpio_num_t mosi, gpio_num_t sclk, gpio_num_t cs) {
    MutexGuard guard(mutex_);
    if (mounted_) {
        return true;
    }
    // TF slot pins unknown (GPIO_NUM_NC): skip silently, degrade gracefully.
    if (miso == GPIO_NUM_NC || mosi == GPIO_NUM_NC || sclk == GPIO_NUM_NC || cs == GPIO_NUM_NC) {
        ESP_LOGI(TAG, "SD card pins not configured (miso=%d mosi=%d sclk=%d cs=%d), skip mount",
                 miso, mosi, sclk, cs);
        return false;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI3_HOST;  // shared with the LCD panel bus (per-device clocks)
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;  // 20 MHz; conservative on shared bus

    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = cs;
    slot_config.host_id = SPI3_HOST;

    esp_vfs_fat_mount_config_t mount_config = {};
    mount_config.format_if_mount_failed = false;
    mount_config.max_files = 4;
    mount_config.allocation_unit_size = 0;

    sdmmc_card_t* card = nullptr;
    esp_err_t err = esp_vfs_fat_sdspi_mount(kMountPoint, &host, &slot_config, &mount_config, &card);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SD card mount failed: %s", esp_err_to_name(err));
        return false;
    }

    // Create the photo directory (fine if it already exists).
    struct stat st;
    if (stat(kPhotoDir, &st) != 0) {
        mkdir(kPhotoDir, 0775);
    }

    mounted_ = true;
    ESP_LOGI(TAG, "SD card mounted at %s (%lluMB)", kMountPoint,
             ((uint64_t)card->csd.capacity) / (1024 * 1024));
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
    uint8_t* buf = (uint8_t*)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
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
