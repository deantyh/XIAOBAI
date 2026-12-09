#pragma once
#include "sdkconfig.h"

#include <lvgl.h>
#include <memory>
#include <thread>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "camera.h"
#include "esp_camera.h"
#include "jpg/image_to_jpeg.h"

struct JpegChunk {
    uint8_t* data;
    size_t len;
};

class Esp32Camera : public Camera {
private:
    void ApplySensorOrientation();  // V0.2.4: mirror/flip after every (re)init
    bool streaming_on_ = false;
    bool swap_bytes_enabled_ = true;  // Swap pixel byte order for RGB565, enabled by default
    bool swap_rb_channels_enabled_ = false;  // BGR565<->RGB565 R/B channel reorder (OV5640)
    std::string explain_url_;
    std::string explain_token_;
    std::thread encoder_thread_;
    camera_fb_t* current_fb_ = nullptr;
    camera_config_t config_ = {};  // V0.2.4: init config kept for high-res re-init
    uint8_t* encode_buf_ = nullptr;  // RGB565 preview buffer (with optional byte swap)
    size_t encode_buf_size_ = 0;
    uint8_t* yuv_corrected_buf_ = nullptr;  // White-balance corrected YUYV (V0.0.4)
    size_t yuv_corrected_buf_size_ = 0;

public:
    Esp32Camera(const camera_config_t& config);
    ~Esp32Camera();

    virtual void SetExplainUrl(const std::string& url, const std::string& token) override;
    virtual bool Capture() override;
    // V0.2.0: encode the last captured frame to JPEG (quality 80) for local
    // storage (SD card). Caller frees *jpeg_data with free().
    bool EncodeCurrentFrameToJpeg(uint8_t** jpeg_data, size_t* jpeg_size);
    // V0.2.4: re-init the camera in JPEG mode at the sensor's maximum
    // resolution (OV5640 QSXGA 2592x1944), grab one settled JPEG frame, then
    // restore the preview pipeline. Caller frees *jpeg_data with
    // heap_caps_free(). The stored photo is the sensor's own JPEG (hardware
    // AWB), not the 320x240 preview re-encode.
    bool CaptureHighResJpeg(uint8_t** jpeg_data, size_t* jpeg_size);
    virtual bool SetHMirror(bool enabled) override;
    virtual bool SetVFlip(bool enabled) override;
    virtual bool SetSwapBytes(bool enabled) override;
    virtual bool SetSwapRBChannels(bool enabled) override;
    virtual std::expected<std::string, std::string> Explain(const std::string& question) override;
    std::expected<std::string, std::string> Explain(const std::string& question,
                                                    const std::string& url,
                                                    const std::string& token) override;
};
