#include "photo_album.h"

#include <cstdlib>
#include <cstring>
#include <algorithm>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_jpeg_dec.h>
#include <esp_lvgl_port.h>

#include "board.h"
#include "lvgl_theme.h"
#include "mcp_server.h"
#include "sd_photo_store.h"

#define TAG "PhotoAlbum"

namespace {
constexpr int kGridCols = 3;
constexpr int kGridRows = 3;
constexpr int kPhotosPerPage = kGridCols * kGridRows;

constexpr int kThumbW = 72;
constexpr int kThumbH = 54;
constexpr int kCellW = 78;
constexpr int kCellH = 82;
constexpr int kGridTop = 28;

constexpr int kGridLeftPad = 3;

constexpr int kFsButtonH = 40;
constexpr int kFsTopH = 28;
// V0.2.8: fixed fullscreen framebuffer. LVGL 9's image cache is keyed by the
// lv_image_dsc_t pointer and keeps the data pointer from the first decode.
// A stable buffer address means cache hits always reference valid, current
// pixels instead of a freed buffer.
constexpr int kFsW = 320;
constexpr int kFsH = 240;

// V0.2.4: sample the decoded RGB565 buffer; if every sampled pixel is black
// (0x0000), the decode silently produced garbage (e.g. SIMD misalignment) —
// treat it as a failure so the slot is hidden and counted instead of showing
// an empty black thumbnail.
bool DecodedImageLooksBlack(const uint8_t* rgb565, size_t rgb_len) {
    const size_t total = rgb_len / 2;
    if (total == 0) {
        return true;
    }
    const size_t step = total < 4096 ? 1 : total / 4096;  // sample <=~4k pixels
    for (size_t i = 0; i < total; i += step) {
        uint16_t px;
        memcpy(&px, rgb565 + i * 2, sizeof(px));
        if (px != 0) {
            return false;
        }
    }
    return true;
}

bool DecodeJpegToRgb565(const uint8_t* in, size_t in_len, uint8_t** out, size_t* out_len,
                        int* out_w, int* out_h, int max_w, int* out_black_pct) {
    *out = nullptr;
    *out_len = 0;
    *out_w = 0;
    *out_h = 0;
    if (out_black_pct) {
        *out_black_pct = -1;
    }

    jpeg_dec_io_t* io = (jpeg_dec_io_t*)calloc(1, sizeof(jpeg_dec_io_t));
    jpeg_dec_header_info_t* info = (jpeg_dec_header_info_t*)heap_caps_aligned_alloc(
        16, sizeof(jpeg_dec_header_info_t), MALLOC_CAP_SPIRAM);
    bool ok = false;
    uint8_t* rgb = nullptr;
    jpeg_dec_handle_t dec = nullptr;
    if (io == nullptr || info == nullptr) {
        if (io) free(io);
        if (info) heap_caps_free(info);
        return false;
    }

    // V0.2.5: a QSXGA photo (2560x1920) needs ~9.4 MB as full-size RGB565,
    // which does not fit in the 8 MB PSRAM — the V0.2.4 "decode failed 7"
    // screen. esp_new_jpeg has a built-in scale stage (target resolution must
    // be multiples of 8, ratio at most 1/8), so we cap the decoded width:
    // 320 for thumbnails (~150 KB), 640 for fullscreen (~600 KB).
    //
    // Two passes: open without scaling just to parse the header dimensions,
    // then reopen with the scale stage configured and decode.
    jpeg_dec_config_t probe_config = {};
    probe_config.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    probe_config.rotate = JPEG_ROTATE_0D;

    int src_w = 0;
    int src_h = 0;
    do {
        if (jpeg_dec_open(&probe_config, &dec) != JPEG_ERR_OK) {
            ESP_LOGE(TAG, "jpeg_dec_open failed");
            dec = nullptr;
            break;
        }
        io->inbuf = (unsigned char*)in;
        io->inbuf_len = in_len;
        if (jpeg_dec_parse_header(dec, io, info) < 0) {
            ESP_LOGE(TAG, "jpeg_dec_parse_header failed");
            break;
        }
        src_w = info->width;
        src_h = info->height;
    } while (false);
    if (dec) {
        jpeg_dec_close(dec);
        dec = nullptr;
    }
    if (src_w <= 0 || src_h <= 0) {
        free(io);
        heap_caps_free(info);
        return false;
    }

    int dst_w = src_w;
    int dst_h = src_h;
    if (max_w > 0 && src_w > max_w) {
        // esp_new_jpeg scale: ratio at most 1/8, target multiples of 8.
        int target = src_w / 8;
        if (target > max_w) {
            target = max_w;
        }
        target &= ~7;
        if (target >= 8 && target < src_w) {
            dst_w = target;
            dst_h = (int)(((int64_t)src_h * target / src_w)) & ~7;
            if (dst_h < 8) {
                dst_h = 8;
            }
        }
    }

    jpeg_dec_config_t config = {};
    config.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    config.rotate = JPEG_ROTATE_0D;
    if (dst_w != src_w || dst_h != src_h) {
        config.scale.width = dst_w;
        config.scale.height = dst_h;
        ESP_LOGI(TAG, "scaling decode %dx%d -> %dx%d", src_w, src_h, dst_w, dst_h);
    }

    do {
        if (jpeg_dec_open(&config, &dec) != JPEG_ERR_OK) {
            ESP_LOGE(TAG, "jpeg_dec_open failed");
            dec = nullptr;
            break;
        }
        io->inbuf = (unsigned char*)in;
        io->inbuf_len = in_len;
        int ret = jpeg_dec_parse_header(dec, io, info);
        if (ret < 0) {
            ESP_LOGE(TAG, "jpeg_dec_parse_header failed: %d", ret);
            break;
        }
        // Slight overallocation (4 KB) guards against MCU-aligned output
        // being a few bytes larger than the scale target.
        size_t rgb_size = (size_t)dst_w * dst_h * 2 + 4096;
        // esp_new_jpeg uses SIMD on ESP32-S3 and requires 16-byte aligned
        // input/output buffers; plain heap_caps_malloc does not guarantee it.
        rgb = (uint8_t*)heap_caps_aligned_alloc(16, rgb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (rgb == nullptr) {
            ESP_LOGE(TAG, "Failed to allocate %u bytes for decoded RGB565", (unsigned)rgb_size);
            break;
        }
        // Rebase the input after header parsing consumed part of it.
        int consumed = io->inbuf_len - io->inbuf_remain;
        io->inbuf = (unsigned char*)in + consumed;
        io->inbuf_len = io->inbuf_remain;
        io->outbuf = rgb;
        io->out_size = rgb_size;

        ret = jpeg_dec_process(dec, io);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "jpeg_dec_process failed: %d", ret);
            break;
        }
        size_t data_size = (size_t)dst_w * dst_h * 2;
        if (DecodedImageLooksBlack(rgb, data_size)) {
            ESP_LOGE(TAG, "decoded image is all-black (%dx%d), treating as failure", dst_w, dst_h);
            break;
        }
        // V0.2.6 diagnostic: count non-black pixels (0x0000) so the on-screen
        // status label can show how much real content the decoder produced.
        const size_t total_px = data_size / 2;
        size_t nonzero_px = 0;
        for (size_t n = 0; n < total_px; ++n) {
            uint16_t px;
            memcpy(&px, rgb + n * 2, sizeof(px));
            if (px != 0) {
                ++nonzero_px;
            }
        }
        if (out_black_pct) {
            *out_black_pct = (int)(100 - nonzero_px * 100 / total_px);
        }
        *out = rgb;
        *out_len = data_size;
        *out_w = dst_w;
        *out_h = dst_h;
        rgb = nullptr;
        ok = true;
    } while (false);

    if (rgb) {
        heap_caps_free(rgb);
    }
    if (io) {
        free(io);
    }
    if (info) {
        heap_caps_free(info);
    }
    if (dec) {
        jpeg_dec_close(dec);
    }
    return ok;
}

// Nearest-neighbor downscale of an RGB565 image.
void DownscaleRgb565(const uint8_t* src, int src_w, int src_h, uint8_t* dst, int dst_w, int dst_h) {
    const uint16_t* s = (const uint16_t*)src;
    uint16_t* d = (uint16_t*)dst;
    for (int ty = 0; ty < dst_h; ++ty) {
        int sy = (int)((int64_t)ty * src_h / dst_h);
        const uint16_t* srow = s + (size_t)sy * src_w;
        uint16_t* drow = d + (size_t)ty * dst_w;
        for (int tx = 0; tx < dst_w; ++tx) {
            int sx = (int)((int64_t)tx * src_w / dst_w);
            drow[tx] = srow[sx];
        }
    }
}

void FillImageDsc(lv_image_dsc_t* dsc, uint8_t* data, int w, int h) {
    memset(dsc, 0, sizeof(lv_image_dsc_t));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    // V0.2.6: no flags — identical to the working camera preview
    // (LvglAllocatedImage), which also leaves flags zeroed.
    dsc->header.w = w;
    dsc->header.h = h;
    dsc->header.stride = w * 2;
    dsc->data_size = (size_t)w * h * 2;
    dsc->data = data;
}

} // namespace

const lv_font_t* PhotoAlbum::GetUiFont() {
    auto theme = LvglThemeManager::GetInstance().GetTheme("dark");
    if (theme != nullptr && theme->text_font() != nullptr) {
        return theme->text_font()->font();
    }
    return nullptr;
}

void PhotoAlbum::Init() {
    auto& mcp_server = McpServer::GetInstance();
    mcp_server.AddTool("self.album.open",
                       "打开屏幕上的相册（缩略图网格视图，可翻页）。当用户想浏览、查看拍过的照片时使用。",
                       PropertyList(),
                       [this](const PropertyList& properties) -> ToolResult {
                           bool ok = Open();
                           if (!ok) {
                               return std::unexpected(std::string("Failed to open album"));
                           }
                           auto& store = SdPhotoStore::GetInstance();
                           if (!store.IsMounted()) {
                               // Surface the reason so the assistant can tell the user.
                               std::string err = store.MountError();
                               if (err.empty()) {
                                   err = "未检测到SD卡";
                               }
                               return ReturnValue{std::string(
                                   "{\"opened\": true, \"sd\": false, \"photos\": 0, \"error\": \"" +
                                   err + "\"}，请把该错误信息告诉用户")};
                           }
                           return ReturnValue{std::string("{\"opened\": true, \"sd\": true, \"photos\": " +
                                                          std::to_string(photos_.size()) + "}")};
                       });

    mcp_server.AddTool("self.album.show_latest",
                       "打开相册并全屏显示最新拍的一张照片。",
                       PropertyList(),
                       [this](const PropertyList& properties) -> ToolResult {
                           bool ok = OpenLatest();
                           if (!ok) {
                               return std::unexpected(std::string("Failed to open latest photo"));
                           }
                           return ReturnValue{std::string("{\"show_latest\": true, \"photos\": " +
                                                          std::to_string(photos_.size()) + "}")};
                       });

    mcp_server.AddTool("self.album.next",
                       "相册翻到下一张（全屏视图）或下一页（网格视图）。",
                       PropertyList(),
                       [this](const PropertyList& properties) -> ToolResult {
                           Next();
                           return ReturnValue{true};
                       });

    mcp_server.AddTool("self.album.prev",
                       "相册翻到上一张（全屏视图）或上一页（网格视图）。",
                       PropertyList(),
                       [this](const PropertyList& properties) -> ToolResult {
                           Prev();
                           return ReturnValue{true};
                       });

    mcp_server.AddTool("self.album.close",
                       "关闭相册，回到机器人聊天界面。",
                       PropertyList(),
                       [this](const PropertyList& properties) -> ToolResult {
                           Close();
                           return ReturnValue{true};
                       });
    ESP_LOGI(TAG, "Album MCP tools registered");
}

bool PhotoAlbum::Open() {
    auto& store = SdPhotoStore::GetInstance();

    // Card may have been inserted after boot: retry the mount on each open.
    if (!store.IsMounted()) {
        store.RetryMount();
    }

    if (!store.IsMounted()) {
        lvgl_port_lock(0);
        if (root_ == nullptr) {
            BuildUI();
        }
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(grid_container_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(fs_container_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(empty_label_,
                          store.MountError().empty() ? "未检测到SD卡"
                                                     : store.MountError().c_str());
        open_ = true;
        fullscreen_ = false;
        lvgl_port_unlock();
        return true;
    }

    // Decode outside the lock: refresh the photo list first.
    auto photos = store.ListPhotos(0);

    lvgl_port_lock(0);
    if (root_ == nullptr) {
        BuildUI();
    }
    photos_ = photos;
    grid_page_ = 0;
    fullscreen_ = false;
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(fs_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    if (photos_.empty()) {
        lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(empty_label_, "相册为空\n拍一张照试试");
    } else {
        ShowGrid();
    }
    lvgl_port_unlock();
    return true;
}

bool PhotoAlbum::OpenLatest() {
    if (!Open()) {
        return false;
    }
    if (photos_.empty()) {
        return false;
    }
    ShowFullscreen(0);
    return true;
}

void PhotoAlbum::ShowFullscreen(int index) {
    if (photos_.empty()) {
        return;
    }
    if (index < 0) {
        index = (int)photos_.size() - 1;
    }
    if (index >= (int)photos_.size()) {
        index = 0;
    }

    // Decode (no lock held).
    uint8_t* jpeg = nullptr;
    size_t jpeg_len = 0;
    if (!SdPhotoStore::GetInstance().ReadPhoto(photos_[index], &jpeg, &jpeg_len)) {
        return;
    }
    uint8_t* rgb = nullptr;
    size_t rgb_len = 0;
    int w = 0;
    int h = 0;
    // V0.2.5: fullscreen decodes at 640px width — enough for the 240x320
    // panel, and the only way a QSXGA photo fits in PSRAM.
    bool decoded = DecodeJpegToRgb565(jpeg, jpeg_len, &rgb, &rgb_len, &w, &h, 640, nullptr);
    free(jpeg);
    if (!decoded) {
        return;
    }

    // V0.2.8 ROOT FIX: LVGL 9's image cache is keyed by the lv_image_dsc_t
    // POINTER and retains the draw buffer built on first open. Allocating a
    // fresh fs_data_ each photo (V0.2.0-0.2.7) made the cache keep pointing at
    // the FREED buffer -> black screen. Allocate the framebuffer ONCE and
    // overwrite it in place; keep fs_dsc_ bound to the same address forever.
    if (fs_data_ == nullptr) {
        fs_data_ = (uint8_t*)heap_caps_aligned_alloc(
            16, (size_t)kFsW * kFsH * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (fs_data_ == nullptr) {
            heap_caps_free(rgb);
            return;
        }
        FillImageDsc(&fs_dsc_, fs_data_, kFsW, kFsH);  // permanent binding
    }
    DownscaleRgb565(rgb, w, h, fs_data_, kFsW, kFsH);
    heap_caps_free(rgb);

    lvgl_port_lock(0);
    view_idx_ = index;
    fullscreen_ = true;
    lv_obj_add_flag(grid_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(fs_container_, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_src(fs_image_, &fs_dsc_);  // re-bind like the working red block
    char label[64];
    snprintf(label, sizeof(label), "第%d张 / 共%d张", index + 1, (int)photos_.size());
    lv_label_set_text(fs_label_, label);
    // V0.2.8: invalidate so LVGL re-reads the (modified in-place) buffer even
    // when the dsc pointer is unchanged and a cache entry exists.
    lv_obj_invalidate(fs_image_);
    lvgl_port_unlock();
}

void PhotoAlbum::Close() {
    if (root_ == nullptr) {
        open_ = false;
        return;
    }
    lvgl_port_lock(0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    open_ = false;
    fullscreen_ = false;
    // V0.2.8: keep thumbs_/fs_data_ buffers alive across close/open. LVGL's
    // image cache entries (keyed by dsc pointer) can outlive a Close(); freeing
    // here leaves them holding dangling pointers -> black on next open.
    // Buffers are reused in place on the next Open().
    lvgl_port_unlock();
}

void PhotoAlbum::Next() {
    if (!open_) {
        return;
    }
    if (fullscreen_ && !photos_.empty()) {
        ShowFullscreen((view_idx_ + 1) % (int)photos_.size());
    } else if (!photos_.empty()) {
        int total_pages = ((int)photos_.size() + kPhotosPerPage - 1) / kPhotosPerPage;
        grid_page_ = (grid_page_ + 1) % total_pages;
        LoadGridThumbs();
        RefreshStatusLabel();
    }
}

void PhotoAlbum::Prev() {
    if (!open_) {
        return;
    }
    if (fullscreen_ && !photos_.empty()) {
        ShowFullscreen((view_idx_ - 1 + (int)photos_.size()) % (int)photos_.size());
    } else if (!photos_.empty()) {
        int total_pages = ((int)photos_.size() + kPhotosPerPage - 1) / kPhotosPerPage;
        grid_page_ = (grid_page_ - 1 + total_pages) % total_pages;
        LoadGridThumbs();
        RefreshStatusLabel();
    }
}

void PhotoAlbum::BuildUI() {
    int hor = LV_HOR_RES;
    int ver = LV_VER_RES;

    root_ = lv_obj_create(lv_layer_top());
    lv_obj_set_size(root_, hor, ver);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    const lv_font_t* font = GetUiFont();

    // ---- grid view ----
    grid_container_ = lv_obj_create(root_);
    lv_obj_set_size(grid_container_, hor, ver);
    lv_obj_set_pos(grid_container_, 0, 0);
    lv_obj_set_style_bg_opa(grid_container_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid_container_, 0, 0);
    lv_obj_set_style_pad_all(grid_container_, 0, 0);
    lv_obj_clear_flag(grid_container_, LV_OBJ_FLAG_SCROLLABLE);

    status_label_ = lv_label_create(grid_container_);
    lv_obj_set_pos(status_label_, 6, 6);
    if (font) {
        lv_obj_set_style_text_font(status_label_, font, 0);
    }
    lv_obj_set_style_text_color(status_label_, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t* close_btn = lv_button_create(grid_container_);
    lv_obj_set_size(close_btn, 44, 24);
    lv_obj_align(close_btn, LV_ALIGN_TOP_RIGHT, -6, 4);
    lv_obj_t* close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, "X");
    lv_obj_center(close_lbl);
    lv_obj_add_event_cb(close_btn, CloseClickCb, LV_EVENT_CLICKED, this);

    for (int i = 0; i < kPhotosPerPage; ++i) {
        int row = i / kGridCols;
        int col = i % kGridCols;
        thumb_imgs_[i] = lv_image_create(grid_container_);
        lv_obj_set_size(thumb_imgs_[i], kThumbW, kThumbH);
        lv_obj_set_pos(thumb_imgs_[i],
                       kGridLeftPad + col * kCellW + (kCellW - kThumbW) / 2,
                       kGridTop + row * kCellH + (kCellH - kThumbH) / 2);
        lv_obj_set_style_border_color(thumb_imgs_[i], lv_color_hex(0x555555), 0);
        lv_obj_set_style_border_width(thumb_imgs_[i], 2, 0);
        lv_obj_add_event_cb(thumb_imgs_[i], GridThumbClickCb, LV_EVENT_CLICKED, this);
        lv_obj_add_flag(thumb_imgs_[i], LV_OBJ_FLAG_CLICKABLE);
    }

    page_label_ = lv_label_create(grid_container_);
    lv_obj_align(page_label_, LV_ALIGN_BOTTOM_MID, 0, -12);
    if (font) {
        lv_obj_set_style_text_font(page_label_, font, 0);
    }
    lv_obj_set_style_text_color(page_label_, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t* prev_page_btn = lv_button_create(grid_container_);
    lv_obj_set_size(prev_page_btn, 70, 32);
    lv_obj_align(prev_page_btn, LV_ALIGN_BOTTOM_LEFT, 8, -6);
    lv_obj_t* prev_page_lbl = lv_label_create(prev_page_btn);
    // V0.2.8: this board has no touch/indev — on-screen buttons are visuals
    // only. BOOT short press = wake (never intercepted); long press = next.
    lv_label_set_text(prev_page_lbl, "语音 上一页");
    if (font) {
        lv_obj_set_style_text_font(prev_page_lbl, font, 0);
    }
    lv_obj_center(prev_page_lbl);
    lv_obj_add_event_cb(prev_page_btn, PageClickCb, LV_EVENT_CLICKED, this);

    lv_obj_t* next_page_btn = lv_button_create(grid_container_);
    lv_obj_set_size(next_page_btn, 70, 32);
    lv_obj_align(next_page_btn, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
    lv_obj_t* next_page_lbl = lv_label_create(next_page_btn);
    lv_label_set_text(next_page_lbl, "长按 下一页");
    if (font) {
        lv_obj_set_style_text_font(next_page_lbl, font, 0);
    }
    lv_obj_center(next_page_lbl);
    lv_obj_add_event_cb(next_page_btn, PageClickCb, LV_EVENT_CLICKED, this);

    // ---- empty state ----
    empty_label_ = lv_label_create(root_);
    lv_obj_align(empty_label_, LV_ALIGN_CENTER, 0, 0);
    if (font) {
        lv_obj_set_style_text_font(empty_label_, font, 0);
    }
    lv_obj_set_style_text_color(empty_label_, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_text(empty_label_, "相册为空");
    lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);

    // ---- fullscreen view ----
    fs_container_ = lv_obj_create(root_);
    lv_obj_set_size(fs_container_, hor, ver);
    lv_obj_set_pos(fs_container_, 0, 0);
    lv_obj_set_style_bg_color(fs_container_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(fs_container_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(fs_container_, 0, 0);
    lv_obj_set_style_pad_all(fs_container_, 0, 0);
    lv_obj_clear_flag(fs_container_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(fs_container_, LV_OBJ_FLAG_HIDDEN);

    fs_image_ = lv_image_create(fs_container_);
    lv_obj_set_size(fs_image_, hor, ver - kFsButtonH - kFsTopH);
    lv_obj_align(fs_image_, LV_ALIGN_TOP_MID, 0, kFsTopH);
    lv_obj_set_style_bg_color(fs_image_, lv_color_black(), 0);
    lv_image_set_inner_align(fs_image_, LV_IMAGE_ALIGN_CONTAIN);

    fs_label_ = lv_label_create(fs_container_);
    lv_obj_align(fs_label_, LV_ALIGN_TOP_MID, 0, 8);
    if (font) {
        lv_obj_set_style_text_font(fs_label_, font, 0);
    }
    lv_obj_set_style_text_color(fs_label_, lv_color_hex(0xFFFFFF), 0);

    // V0.2.8: no indev on this board — labels are key hints, not tappable.
    // BOOT short press = wake, long press = next, voice = previous / close.
    static const char* nav_labels[3] = { "语音 上一张", "语音关闭", "长按 下一张" };
    for (int i = 0; i < 3; ++i) {
        lv_obj_t* btn = lv_button_create(fs_container_);
        lv_obj_set_size(btn, hor / 3 - 12, kFsButtonH);
        lv_obj_align(btn, LV_ALIGN_BOTTOM_MID, (i - 1) * (hor / 3), -8);
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, nav_labels[i]);
        if (font) {
            lv_obj_set_style_text_font(lbl, font, 0);
        }
        lv_obj_center(lbl);
        lv_obj_add_event_cb(btn, FsNavClickCb, LV_EVENT_CLICKED, this);
    }
}

void PhotoAlbum::ShowGrid() {
    fullscreen_ = false;
    lv_obj_add_flag(fs_container_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(grid_container_, LV_OBJ_FLAG_HIDDEN);
    LoadGridThumbs();
    RefreshStatusLabel();
}

void PhotoAlbum::RefreshStatusLabel() {
    if (photos_.empty()) {
        return;
    }
    // Recursive lock: safe both from locked contexts (Open) and unlocked
    // ones (Next/Prev called from MCP task).
    lvgl_port_lock(0);
    int total_pages = ((int)photos_.size() + kPhotosPerPage - 1) / kPhotosPerPage;
    char label[64];
    if (decode_failed_ > 0) {
        // V0.2.4: surface per-page decode failures on screen (no serial needed).
        snprintf(label, sizeof(label), "相册 共%d张 解码失败%d", (int)photos_.size(), decode_failed_);
    } else if (decode_black_pct_ >= 0) {
        // V0.2.6 diagnostic: how much of the last decoded image is black.
        snprintf(label, sizeof(label), "相册 共%d张 黑%d%%", (int)photos_.size(), decode_black_pct_);
    } else {
        snprintf(label, sizeof(label), "相册 共%d张", (int)photos_.size());
    }
    lv_label_set_text(status_label_, label);
    snprintf(label, sizeof(label), "%d / %d页", grid_page_ + 1, total_pages);
    lv_label_set_text(page_label_, label);
    lvgl_port_unlock();
}

void PhotoAlbum::ClearThumbSlot(int slot) {
    // V0.2.8: no longer free the buffer here — thumbs_[slot].data is a permanent
    // framebuffer bound to thumbs_[slot].dsc for the lifetime of the album
    // (LVGL image cache is keyed by the dsc pointer). Just make sure the dsc has
    // a valid, permanent binding so a cache hit always points to live memory.
    if (thumbs_[slot].data == nullptr) {
        thumbs_[slot].data = (uint8_t*)heap_caps_malloc(
            (size_t)kThumbW * kThumbH * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (thumbs_[slot].data != nullptr) {
            FillImageDsc(&thumbs_[slot].dsc, thumbs_[slot].data, kThumbW, kThumbH);
        }
    }
}

void PhotoAlbum::LoadGridThumbs() {
    int first = grid_page_ * kPhotosPerPage;
    decode_failed_ = 0;  // V0.2.4: reset per page load, shown in status label
    decode_black_pct_ = -1;

    for (int i = 0; i < kPhotosPerPage; ++i) {
        int idx = first + i;
        lv_obj_t* img = thumb_imgs_[i];

        if (idx >= (int)photos_.size()) {
            lvgl_port_lock(0);
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            lvgl_port_unlock();
            continue;
        }

        // Decode outside the lock so the UI keeps animating between photos.
        uint8_t* jpeg = nullptr;
        size_t jpeg_len = 0;
        if (!SdPhotoStore::GetInstance().ReadPhoto(photos_[idx], &jpeg, &jpeg_len)) {
            ++decode_failed_;
            lvgl_port_lock(0);
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            lvgl_port_unlock();
            continue;
        }
        uint8_t* rgb = nullptr;
        size_t rgb_len = 0;
        int w = 0;
        int h = 0;
        // V0.2.5: decode at thumbnail scale — full QSXGA decode does not fit PSRAM.
        int black_pct = -1;
        bool decoded = DecodeJpegToRgb565(jpeg, jpeg_len, &rgb, &rgb_len, &w, &h, 320, &black_pct);
        free(jpeg);
        if (!decoded) {
            ++decode_failed_;
            lvgl_port_lock(0);
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            lvgl_port_unlock();
            continue;
        }

        // V0.2.8 ROOT FIX: permanent per-slot framebuffer, bound to a permanent
        // dsc once. Never free/realloc on each load — LVGL 9 caches decoded
        // images by the dsc POINTER; swapping the underlying data made the
        // cache show a freed buffer (black). Decode into the SAME buffer.
        if (thumbs_[i].data == nullptr) {
            thumbs_[i].data = (uint8_t*)heap_caps_malloc(
                (size_t)kThumbW * kThumbH * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (thumbs_[i].data == nullptr) {
                ++decode_failed_;
                heap_caps_free(rgb);
                lvgl_port_lock(0);
                lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
                lvgl_port_unlock();
                continue;
            }
            FillImageDsc(&thumbs_[i].dsc, thumbs_[i].data, kThumbW, kThumbH);
            lv_image_set_src(img, &thumbs_[i].dsc);  // bind once, permanently
        }
        if (decode_black_pct_ < 0) {
            decode_black_pct_ = black_pct;  // report the first decoded photo
        }
        DownscaleRgb565(rgb, w, h, thumbs_[i].data, kThumbW, kThumbH);
        heap_caps_free(rgb);

        lvgl_port_lock(0);
        // V0.2.8: re-bind every load, exactly like the working red test block.
        // The buffer address is permanent, but repeating set_src mirrors the
        // one path already proven to render on this board/LVGL build.
        lv_image_set_src(img, &thumbs_[i].dsc);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(img);
        lvgl_port_unlock();
    }
}

void PhotoAlbum::GridThumbClickCb(lv_event_t* e) {
    auto* self = (PhotoAlbum*)lv_event_get_user_data(e);
    lv_obj_t* img = (lv_obj_t*)lv_event_get_target(e);
    for (int i = 0; i < kPhotosPerPage; ++i) {
        if (img == self->thumb_imgs_[i]) {
            int idx = self->grid_page_ * kPhotosPerPage + i;
            self->ShowFullscreen(idx);
            break;
        }
    }
}

void PhotoAlbum::PageClickCb(lv_event_t* e) {
    auto* self = (PhotoAlbum*)lv_event_get_user_data(e);
    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    // V0.2.7: labels are now key hints; detect direction by keyword instead
    // of a leading '<'. These callbacks only fire if a touch indev is ever
    // added; on this board navigation is via the BOOT key.
    const char* txt = lv_label_get_text((lv_obj_t*)lv_obj_get_child(btn, 0));
    if (txt && strstr(txt, "上一页") != nullptr) {
        self->Prev();
    } else {
        self->Next();
    }
}

void PhotoAlbum::FsNavClickCb(lv_event_t* e) {
    auto* self = (PhotoAlbum*)lv_event_get_user_data(e);
    lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
    const char* txt = lv_label_get_text((lv_obj_t*)lv_obj_get_child(btn, 0));
    if (txt && strstr(txt, "上一张") != nullptr) {
        self->Prev();
    } else if (txt && strstr(txt, "下一张") != nullptr) {
        self->Next();
    } else {
        self->ShowGrid();  // "关闭" returns to the grid view
    }
}

void PhotoAlbum::CloseClickCb(lv_event_t* e) {
    auto* self = (PhotoAlbum*)lv_event_get_user_data(e);
    self->Close();
}
