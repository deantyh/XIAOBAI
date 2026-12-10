#pragma once
#include <string>
#include <vector>

#include <lvgl.h>

// V0.2.0: on-screen photo album (LVGL overlay on lv_layer_top()).
//
// Grid view: 3x3 thumbnails (decoded from JPEG on the fly, 72x54 RGB565),
// page navigation at the bottom. Tapping a thumbnail opens the fullscreen
// view with prev/next/close. All widget changes are guarded by the display
// lock; JPEG decoding happens outside the lock so the UI keeps rendering.
//
// Voice control via MCP tools (registered by Init()):
//   self.album.open / show_latest / next / prev / close

class PhotoAlbum {
public:
    static PhotoAlbum& GetInstance() {
        static PhotoAlbum instance;
        return instance;
    }

    // Registers MCP tools. Call once from the board constructor (after the
    // display exists). Safe to call repeatedly.
    void Init();

    bool Open();        // grid view
    bool OpenLatest();  // grid view + fullscreen on the newest photo
    void Close();
    void Next();  // fullscreen: next photo; grid: next page
    void Prev();  // fullscreen: previous photo; grid: previous page
    bool IsOpen() const { return open_; }

private:
    PhotoAlbum() = default;
    PhotoAlbum(const PhotoAlbum&) = delete;
    PhotoAlbum& operator=(const PhotoAlbum&) = delete;

    // --- UI construction / views ---
    void BuildUI();
    void ShowGrid();
    void ShowFullscreen(int index);
    void RefreshStatusLabel();
    void LoadGridThumbs();
    void ClearThumbSlot(int slot);

    // --- state ---
    bool open_ = false;
    bool fullscreen_ = false;
    std::vector<std::string> photos_;
    int grid_page_ = 0;   // current grid page (0-based, 9 photos per page)
    int view_idx_ = 0;    // fullscreen photo index (newest-first)
    int decode_failed_ = 0;  // V0.2.4: photos that failed to decode (shown in status label)
    int decode_black_pct_ = 100;  // V0.2.6 diagnostic: % of black pixels in last decode

    // --- LVGL widgets (created lazily under display lock) ---
    lv_obj_t* root_ = nullptr;           // overlay container on lv_layer_top()
    lv_obj_t* grid_container_ = nullptr;
    lv_obj_t* fs_container_ = nullptr;
    lv_obj_t* status_label_ = nullptr;   // grid: "相册 共N张 第x/y页"
    lv_obj_t* empty_label_ = nullptr;    // "未检测到SD卡" / "相册为空"
    lv_obj_t* page_label_ = nullptr;
    lv_obj_t* thumb_imgs_[9] = {};
    lv_obj_t* fs_image_ = nullptr;
    lv_obj_t* fs_label_ = nullptr;       // fullscreen: "第3张/共12张"

    // --- image buffers ---
    struct ThumbSlot {
        lv_image_dsc_t dsc;
        uint8_t* data = nullptr;  // RGB565 72x54
    };
    ThumbSlot thumbs_[9] = {};
    lv_image_dsc_t fs_dsc_ = {};
    uint8_t* fs_data_ = nullptr;          // full-size RGB565
    uint8_t* decode_buf_ = nullptr;       // reused JPEG->RGB565 scratch
    size_t decode_buf_size_ = 0;

    // --- event handlers ---
    static void GridThumbClickCb(lv_event_t* e);
    static void PageClickCb(lv_event_t* e);
    static void FsNavClickCb(lv_event_t* e);
    static void CloseClickCb(lv_event_t* e);

    const lv_font_t* GetUiFont();
};
