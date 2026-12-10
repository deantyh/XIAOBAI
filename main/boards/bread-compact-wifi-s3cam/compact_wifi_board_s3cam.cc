#include "wifi_board.h"
#include "codecs/no_audio_codec.h"
#include "display/lcd_display.h"
#include "system_reset.h"
#include "application.h"
#include "button.h"
#include "config.h"
#include "mcp_server.h"
#include "lamp_controller.h"
#include "led/single_led.h"
#include "esp32_camera.h"
#include "photo_album.h"
#include "sd_photo_store.h"

#if CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT
#include "power_manager.h"
#include "power_save_timer.h"
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#endif

#include <esp_log.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <driver/spi_common.h>

#if defined(LCD_TYPE_ILI9341_SERIAL)
#include "esp_lcd_ili9341.h"
#endif

#if defined(LCD_TYPE_GC9A01_SERIAL)
#include "esp_lcd_gc9a01.h"
static const gc9a01_lcd_init_cmd_t gc9107_lcd_init_cmds[] = {
    //  {cmd, { data }, data_size, delay_ms}
    {0xfe, (uint8_t[]){0x00}, 0, 0},
    {0xef, (uint8_t[]){0x00}, 0, 0},
    {0xb0, (uint8_t[]){0xc0}, 1, 0},
    {0xb1, (uint8_t[]){0x80}, 1, 0},
    {0xb2, (uint8_t[]){0x27}, 1, 0},
    {0xb3, (uint8_t[]){0x13}, 1, 0},
    {0xb6, (uint8_t[]){0x19}, 1, 0},
    {0xb7, (uint8_t[]){0x05}, 1, 0},
    {0xac, (uint8_t[]){0xc8}, 1, 0},
    {0xab, (uint8_t[]){0x0f}, 1, 0},
    {0x3a, (uint8_t[]){0x05}, 1, 0},
    {0xb4, (uint8_t[]){0x04}, 1, 0},
    {0xa8, (uint8_t[]){0x08}, 1, 0},
    {0xb8, (uint8_t[]){0x08}, 1, 0},
    {0xea, (uint8_t[]){0x02}, 1, 0},
    {0xe8, (uint8_t[]){0x2A}, 1, 0},
    {0xe9, (uint8_t[]){0x47}, 1, 0},
    {0xe7, (uint8_t[]){0x5f}, 1, 0},
    {0xc6, (uint8_t[]){0x21}, 1, 0},
    {0xc7, (uint8_t[]){0x15}, 1, 0},
    {0xf0,
    (uint8_t[]){0x1D, 0x38, 0x09, 0x4D, 0x92, 0x2F, 0x35, 0x52, 0x1E, 0x0C,
                0x04, 0x12, 0x14, 0x1f},
    14, 0},
    {0xf1,
    (uint8_t[]){0x16, 0x40, 0x1C, 0x54, 0xA9, 0x2D, 0x2E, 0x56, 0x10, 0x0D,
                0x0C, 0x1A, 0x14, 0x1E},
    14, 0},
    {0xf4, (uint8_t[]){0x00, 0x00, 0xFF}, 3, 0},
    {0xba, (uint8_t[]){0xFF, 0xFF}, 2, 0},
};
#endif
 
#define TAG "CompactWifiBoardS3Cam"

class CompactWifiBoardS3Cam : public WifiBoard {
private:
 
    Button boot_button_;
#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
    LcdDisplay* display_;
#endif
    Esp32Camera* camera_;

#if CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT
    PowerManager* power_manager_ = nullptr;
    PowerSaveTimer* power_save_timer_ = nullptr;
#endif

#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = DISPLAY_MOSI_PIN;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = DISPLAY_CLK_PIN;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeLcdDisplay() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;
        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = DISPLAY_CS_PIN;
        io_config.dc_gpio_num = DISPLAY_DC_PIN;
        io_config.spi_mode = DISPLAY_SPI_MODE;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片
        ESP_LOGD(TAG, "Install LCD driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = DISPLAY_RST_PIN;
        panel_config.rgb_ele_order = DISPLAY_RGB_ORDER;
        panel_config.bits_per_pixel = 16;
#if defined(LCD_TYPE_ILI9341_SERIAL)
        ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(panel_io, &panel_config, &panel));
#elif defined(LCD_TYPE_GC9A01_SERIAL)
        ESP_ERROR_CHECK(esp_lcd_new_panel_gc9a01(panel_io, &panel_config, &panel));
        gc9a01_vendor_config_t gc9107_vendor_config = {
            .init_cmds = gc9107_lcd_init_cmds,
            .init_cmds_size = sizeof(gc9107_lcd_init_cmds) / sizeof(gc9a01_lcd_init_cmd_t),
        };        
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panel_io, &panel_config, &panel));
#endif
        
        esp_lcd_panel_reset(panel);

        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, DISPLAY_INVERT_COLOR);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
#ifdef  LCD_TYPE_GC9A01_SERIAL
        panel_config.vendor_config = &gc9107_vendor_config;
#endif
        display_ = new SpiLcdDisplay(panel_io, panel,
                                    DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

#endif

    void InitializeCamera() {
        camera_config_t config = {};
        config.pin_d0 = CAMERA_PIN_D0;
        config.pin_d1 = CAMERA_PIN_D1;
        config.pin_d2 = CAMERA_PIN_D2;
        config.pin_d3 = CAMERA_PIN_D3;
        config.pin_d4 = CAMERA_PIN_D4;
        config.pin_d5 = CAMERA_PIN_D5;
        config.pin_d6 = CAMERA_PIN_D6;
        config.pin_d7 = CAMERA_PIN_D7;
        config.pin_xclk = CAMERA_PIN_XCLK;
        config.pin_pclk = CAMERA_PIN_PCLK;
        config.pin_vsync = CAMERA_PIN_VSYNC;
        config.pin_href = CAMERA_PIN_HREF;
        config.pin_sccb_sda = CAMERA_PIN_SIOD;
        config.pin_sccb_scl = CAMERA_PIN_SIOC;
        config.sccb_i2c_port = 0;
        config.pin_pwdn = CAMERA_PIN_PWDN;
        config.pin_reset = CAMERA_PIN_RESET;
        config.xclk_freq_hz = XCLK_FREQ_HZ;
#if CONFIG_BREAD_COMPACT_WIFI_CAM_CAMERA_FIXES
        // The OV5640 on this breadboard kit really outputs YUYV (YUV422).
        // Treating those bytes as RGB565 produced the rainbow/false-color
        // preview. Request YUV422 natively; Esp32Camera::Capture() converts it
        // to RGB565 for the LVGL preview, while JPEG upload keeps native YUYV.
        config.pixel_format = PIXFORMAT_YUV422;
        // QVGA (320x240) matches this board's OV sensor and 240x320 panel,
        // producing a larger, correctly framed preview.
        config.frame_size = FRAMESIZE_QVGA;
#else
        config.pixel_format = PIXFORMAT_RGB565;
        config.frame_size = FRAMESIZE_VGA;
#endif
        config.jpeg_quality = 12;
        config.fb_count = 1;
        config.fb_location = CAMERA_FB_IN_PSRAM;
        config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
        camera_ = new Esp32Camera(config);
#if CONFIG_BREAD_COMPACT_WIFI_CAM_CAMERA_FIXES
        // Color handling now happens per pixel format inside Capture().
        // No RGB565 byte-order or R/B channel swap is needed any more.
#endif
    }

#if CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT
    void InitializePowerManager() {
        power_manager_ = new PowerManager(GPIO_NUM_3);
        power_manager_->OnChargingStatusChanged([this](bool is_charging) {
            // 外接供电时常亮；电池供电时允许空闲后自动休眠
            power_save_timer_->SetEnabled(!is_charging);
        });
        power_manager_->OnLowBatteryStatusChanged([](bool is_low) {
            if (is_low) {
                ESP_LOGW(TAG, "Low battery detected");
            }
        });
    }

    void InitializePowerSaveTimer() {
        // 用板载 LED 所在的 RTC GPIO 作为深度睡眠保持引脚
        rtc_gpio_init(BUILTIN_LED_GPIO);
        rtc_gpio_set_direction(BUILTIN_LED_GPIO, RTC_GPIO_MODE_OUTPUT_ONLY);
        rtc_gpio_set_level(BUILTIN_LED_GPIO, 1);

        power_save_timer_ = new PowerSaveTimer(-1, 60, 36000);
        power_save_timer_->OnEnterSleepMode([this]() {
            ESP_LOGI(TAG, "Entering power save mode");
#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
            display_->SetChatMessage("system", "");
            display_->SetEmotion("sleepy");
#endif
            auto backlight = GetBacklight();
            if (backlight != nullptr) {
                backlight->SetBrightness(1);
            }
        });
        power_save_timer_->OnExitSleepMode([this]() {
            ESP_LOGI(TAG, "Exiting power save mode");
#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
            display_->SetChatMessage("system", "");
            display_->SetEmotion("neutral");
#endif
            auto backlight = GetBacklight();
            if (backlight != nullptr) {
                backlight->RestoreBrightness();
            }
        });
        power_save_timer_->OnShutdownRequest([]() {
            ESP_LOGI(TAG, "Deep sleep requested");
            rtc_gpio_set_level(BUILTIN_LED_GPIO, 0);
            rtc_gpio_hold_en(BUILTIN_LED_GPIO);
            esp_deep_sleep_start();
        });
        power_save_timer_->SetEnabled(true);
    }
#endif

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            // V0.2.7: this board has NO LVGL input device (TOUCH_BUTTON_GPIO=NC),
            // so the album's on-screen < / > buttons can never fire CLICKED.
            // Reuse the only physical key: while the album is open, a short
            // press advances to the next photo/page; a long press goes back.
            // When the album is closed, behaviour is unchanged (wake / config).
            auto& album = PhotoAlbum::GetInstance();
            if (album.IsOpen()) {
                album.Next();
                return;
            }
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });
        // V0.2.7: long press = previous photo/page while the album is open.
        // iot_button uses the Kconfig default long-press time when
        // long_press_time==0 (the constructor default), so no pin/config
        // change is needed. The callback is a no-op when the album is closed.
        boot_button_.OnLongPress([]() {
            auto& album = PhotoAlbum::GetInstance();
            if (album.IsOpen()) {
                album.Prev();
            }
        });
    }

public:
    CompactWifiBoardS3Cam() :
        boot_button_(BOOT_BUTTON_GPIO) {
#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
        InitializeSpi();
        InitializeLcdDisplay();
#endif
        InitializeButtons();
#if CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT
        InitializePowerSaveTimer();
        InitializePowerManager();
#endif
        InitializeCamera();
#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
        if (DISPLAY_BACKLIGHT_PIN != GPIO_NUM_NC) {
            GetBacklight()->RestoreBrightness();
        }
#endif
        // V0.2.1: SD card photo storage (native SDMMC 1-bit, GOOUUU slot
        // wiring 39/38/40) + on-screen album with voice control.
        SdPhotoStore::GetInstance().Mount(SD_CARD_CLK_PIN, SD_CARD_CMD_PIN, SD_CARD_D0_PIN);
        PhotoAlbum::GetInstance().Init();

    }

    virtual Led* GetLed() override {
        // V0.2.3: the WS2812 on GPIO48 was sacrificed for the speaker BCLK
        // (TF slot rewiring). Return a no-op LED so no RMT driver touches
        // GPIO48 — an RMT channel claiming the pin after I2S init would kill
        // the audio bit clock.
        static NoLed led;
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
#ifdef AUDIO_I2S_METHOD_SIMPLEX
        static NoAudioCodecSimplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK, AUDIO_I2S_SPK_GPIO_DOUT, AUDIO_I2S_MIC_GPIO_SCK, AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
#else
        static NoAudioCodecDuplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
#endif
        return &audio_codec;
    }

#ifndef CONFIG_BREAD_COMPACT_WIFI_CAM_DISABLE_LCD
    virtual Display* GetDisplay() override {
        return display_;
    }

    virtual Backlight* GetBacklight() override {
        if (DISPLAY_BACKLIGHT_PIN != GPIO_NUM_NC) {
            static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
            return &backlight;
        }
        return nullptr;
    }
#endif

    virtual Camera* GetCamera() override {
        return camera_;
    }

#if CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT
    virtual bool GetBatteryLevel(int& level, bool& charging, bool& discharging) override {
        if (power_manager_ == nullptr) {
            return false;
        }
        level = power_manager_->GetBatteryLevel();
        charging = power_manager_->IsCharging();
        discharging = power_manager_->IsDischarging();
        return true;
    }
#endif
};

DECLARE_BOARD(CompactWifiBoardS3Cam);
