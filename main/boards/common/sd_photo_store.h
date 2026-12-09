#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <driver/gpio.h>

// V0.2.0: SD card photo storage.
//
// Mounts a TF card over SDSPI (sharing the LCD SPI bus, per-device clocks
// handled by the SPI master) and stores JPEG photos under /sdcard/DCIM/.
// If any pin is GPIO_NUM_NC (slot not wired / unknown) or the mount fails,
// the store degrades gracefully: IsMounted() stays false and callers skip
// saving; the photo album shows a "no SD card" message.

class SdPhotoStore {
public:
    static SdPhotoStore& GetInstance() {
        static SdPhotoStore instance;
        return instance;
    }

    // Mount the card. `mosi`/`sclk` are the LCD bus pins (already initialized
    // by the board); `miso`/`cs` are TF-slot specific. Safe to call repeatedly.
    bool Mount(gpio_num_t miso, gpio_num_t mosi, gpio_num_t sclk, gpio_num_t cs);

    bool IsMounted() const { return mounted_; }

    // Write a JPEG blob as /sdcard/DCIM/IMG_YYYYMMDD_HHMMSS.jpg
    // (sequence suffix _1/_2 on name collisions). Returns the saved path or
    // an empty string on failure.
    std::string SaveJpeg(const uint8_t* data, size_t len);

    // Newest-first photo list (path names sort like timestamps).
    // max_count == 0 means all.
    std::vector<std::string> ListPhotos(size_t max_count = 0) const;
    size_t PhotoCount() const { return ListPhotos(0).size(); }

    // Load a photo file into a PSRAM buffer (caller frees with free()).
    bool ReadPhoto(const std::string& path, uint8_t** out, size_t* out_len) const;

private:
    SdPhotoStore();
    ~SdPhotoStore();

    SdPhotoStore(const SdPhotoStore&) = delete;
    SdPhotoStore& operator=(const SdPhotoStore&) = delete;

    bool mounted_ = false;
    SemaphoreHandle_t mutex_ = nullptr;
};
