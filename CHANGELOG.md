# 修改日志 / Changelog

本项目（XIAOBAI）的所有版本变更记录。版本号规则见 `VERSIONING.md`。
格式参考 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/)。

## [V0.2.8] - 2026-12-12

小版本：**修复相册黑屏（真凶）+ 恢复 BOOT 唤醒**。V0.2.7 实机反馈：相册缩略图与单张照片仍黑（状态栏「黑1%」证明解码数据正常）、BOOT 键点不动翻页、进入相册后唤醒不灵。

### 根因（本次终于定位到真正的根因）
1. **缩略图/全屏黑屏 = LVGL 9 图像缓存持有已释放缓冲**
   - 三条独立证据交叉锁定：①V0.2.6 第 0 格红块能显示 → widget/dsc/set_src/图层链路正常；②状态栏「黑1%」→ JPEG 解码出的 RGB565 数据 99% 非黑，数据正确；③导出照片在电脑正常 → 拍照与 JPEG 编码正常。唯一可疑的是「解码数据 → 图像组件」这一步。
   - LVGL 9.5 的图像缓存以 **`lv_image_dsc_t` 指针**为 key（`try_cache()` 里 `search_key.src = dsc->src`），缓存条目持有首次打开时基于 `dsc->data` 构建的 draw buffer。
   - V0.2.0–V0.2.7 每次翻页/重开都 `free(old data)` → `malloc(new data)`，但 dsc 指针（`&thumbs_[i].dsc`、`&fs_dsc_`）不变。缓存命中后返回指向**已释放内存**的 draw buffer → 缩略图/全屏黑、空。
   - 能正常显示的两条路径恰好都避开了这一点：红块用静态 data（永不变址），拍照预览每次 `new LvglAllocatedImage`（新 dsc 指针，缓存 miss）。
2. **进入相册后唤醒不灵 = V0.2.7 把 BOOT 短按拦去翻页**
   - V0.2.7 的 `OnClick` 里 `if (album.IsOpen()) { album.Next(); return; }` 短路了 `ToggleChatState()`，相册一开短按 BOOT 就不再唤醒/打断。

### 修改 / Changed
- `photo_album.cc`：
  - 缩略图 9 个槽位与全屏 framebuffer 改为**永久缓冲、原地覆盖**（分配一次，永不 free）；dsc 与其永久绑定。移除 `ClearThumbSlot`/`Close` 里的 free。
  - 全屏固定 320×240 缓冲（`kFsW/kFsH`），解码后原地 `DownscaleRgb565`。
  - 每次加载仍重新 `lv_image_set_src` + `lv_obj_invalidate`（与已验证能显示的红块路径一致），确保原地更新的内容被重绘。
  - 移除 V0.2.6 第 0 格红块诊断（真凶已定位，不再需要）。
- `compact_wifi_board_s3cam.cc`：BOOT **短按永远 = 唤醒/打断**（恢复核心行为）；翻页改为**长按 = 下一张/下一页**；「上一张/上一页」保留语音指令 `self.album.prev`。屏幕提示文字同步更新。
- `VERSION` / `CMakeLists.txt` → 0.2.8。

### 未改动 / Known limitation
- 语音「你好小白」变迟钝：阈值链路经核实**已生效**（build-custom.yml 用 `--wake-word custom5`，index.json 写入阈值 0.1，与 `CONFIG_CUSTOM_WAKE_WORD_THRESHOLD=10` 一致）。本版不臆改阈值（调更低会误唤醒激增），留待实机进一步区分是环境噪声/发音还是识别状态机冷却问题。

### 需实机验证 / Verification
- 烧录后：①「打开相册」缩略图应全部显示，状态栏不应再有黑格；②点一张进全屏应看到照片；③长按 BOOT 应能翻到下一张（顶部数字变）；④相册打开时短按 BOOT 应立即唤醒/打断。

## [V0.2.7] - 2026-12-10

小版本：**BOOT 键翻页**——修复「相册翻页 / 照片翻页完全没反应」。V0.2.6 实机反馈：第 0 格红块正常显示（证明显示链路完好），但点「上一页/下一页」「< >」页码与数字完全不变。

### 根因（硬件层，非固件 bug）
- 这块 GOOJUU ESP32-S3-CAM 板 `TOUCH_BUTTON_GPIO = GPIO_NUM_NC`，且全项目仅 chd 板注册了 LVGL 输入设备（indev）。s3cam 板**没有任何 indev**。
- LVGL 按钮的 `LV_EVENT_CLICKED` 必须由触摸/按键 indev 驱动。没有 indev，相册界面上画的「上一页/下一页」「< >」「X」只是彩色图案，点了永不触发。
- 这是 V0.2.0 设计相册 UI 时的疏漏：给无触摸屏的板子画了只能靠触摸的按钮。

### 修法（不改动硬件接线）
- 复用板上唯一的物理按键 BOOT（GPIO0）：
  - **短按**：相册打开 → 下一张/下一页（`Next()`）；相册关闭 → 原逻辑（唤醒 / 配网），零延迟，不影响核心对话。
  - **长按**：相册打开 → 上一张/上一页（`Prev()`）；相册关闭 → 无操作。
  - 关闭相册仍用语音「关闭相册」（已有 MCP 工具）。
  - 不用双击：iot_button 注册双击会让单击延迟约 0.5s，拖慢平时按 BOOT 唤醒。
- 长按无需改构造参数：`long_press_time=0` 时 iot_button 用 Kconfig 默认阈值（TIME_TO_TICKS 逻辑），BOOT 长按当前未被占用。
- 屏幕按钮文字改为**按键提示**（「单击 下一页」「长按 上一页」「单击 下一张」「长按 上一张」「语音关闭」），避免误导；回调方向判断从首字符 `<`/`>` 改为关键字匹配（若将来加 indev 仍可用）。
- MCP 语音翻页（`self.album.next/prev`）保持不变。

### 未在本版处理（用户选择「先不折腾硬件」）
- **说话时绿灯不亮**：板载 WS2812 数据线在 GPIO48，V0.2.3 为扬声器 BCLK 牺牲，`GetLed()` 返回 `NoLed`。恢复需飞线把彩灯挪到空闲 GPIO（如 GPIO22）+ 固件改引脚。
- **待机不熄屏**：背光 BLK 与 SD_CMD 共用 GPIO38，用户拔掉 BLK 线后 SD 才稳定，背光不再受控 → 常亮。恢复需飞线把 BLK 挪到空闲 GPIO + 固件改背光引脚。

### 修改 / Changed
- `main/boards/bread-compact-wifi-s3cam/compact_wifi_board_s3cam.cc`：BOOT 单击/长按在相册打开时驱动翻页。
- `main/boards/common/photo_album.cc`：按钮文字改为按键提示；方向判断改关键字匹配。
- `VERSION` / `CMakeLists.txt` → 0.2.7

### 需实机验证 / Verification
- 语音「打开相册」→ 短按 BOOT 页码应前进、长按应后退；不按 BOOT 时单击仍能唤醒/打断对话（确认零延迟）。
- 语音「显示最新照片」进全屏 → 短按/长按 BOOT 应切到相邻照片，顶部「第N张/共M张」随之变化。

## [V0.2.6] - 2026-12-10

小版本：**诊断自检版**——V0.2.5 实机解码全部成功（无「解码失败」计数）但缩略图/全屏仍黑。问题锁定在「解码成功 → 显示」链路（该链路自 V0.2.0 起从未真正显示过一张图，此前一直被 SD 挂载/解码失败等前置问题遮挡）。

### 诊断设计（一次烧录即可二分定位）
1. **第 0 格内置纯红测试图**：72×54 全红（0xF800）RGB565 静态数据，**不经过 SD 读取与 JPEG 解码**，直接走 widget→dsc→set_src→顶层渲染的完整显示路径：
   - 红块**显示** → 显示链路完好，问题在解码输出数据本身；
   - 红块**不显示** → bug 在 widget/渲染路径（与解码无关）。
2. **解码黑率上屏**：状态栏显示「相册 共N张 黑M%」——M 为第一张解码照片中黑色（0x0000）像素占比。黑率高（>90%）→ 解码器输出接近全黑（数据问题）；黑率低（如 5-20%）→ 数据有真实内容但没画出来（显示问题）。
3. **dsc flags 去除**：相册 dsc 原设 `LV_IMAGE_FLAGS_ALLOCATED|MODIFIABLE`，而**正常工作的拍照预览（LvglAllocatedImage）flags=0**——对齐为 0，排除唯一已知的实现差异（LVGL 9.5 源码确认这两 flag 在 decoder 中仅用于 post_process，理论无害，但按「与已验证正常的路径完全一致」原则消除变量）。

### 修改 / Changed
- `main/boards/common/photo_album.cc`：slot 0 红色测试图；解码黑率统计与状态栏显示；FillImageDsc 去除 flags。
- `main/boards/common/photo_album.h`：新增 `decode_black_pct_`。
- `VERSION` / `CMakeLists.txt` → 0.2.6

### 判定表（烧录后对照）
| 现象 | 结论 | 下一步 |
|---|---|---|
| 第 0 格红块 + 黑率低 | 显示链路 OK，解码数据 OK | 查 widget 刷新时机（极不可能） |
| 第 0 格红块 + 黑率高 | 显示链路 OK，解码数据黑/坏 | 专攻 esp_new_jpeg 输出（格式/缓冲/scale） |
| 第 0 格无红块 | widget/渲染路径 bug | 专攻 lv_image + 覆盖层绘制 |

注：第 0 格被测试图占用，第一张照片的缩略图暂不显示（诊断版限定）。

## [V0.2.5] - 2026-12-09

小版本：修复 V0.2.4 实机「解码失败7」——缩略图/全屏照片仍然不显示。

### 实机反馈与根因
- V0.2.4 实机：拍照 2560×1920 ✓、唤醒灵敏度 ✓、存卡速度 ✓，但相册状态栏显示「**相册 共11张 解码失败7**」，缩略图仍黑；打开单张也不显示。
- **根因：PSRAM 装不下全尺寸解码**。QSXGA 照片全尺寸解码为 RGB565 需要 2560×1920×2 ≈ **9.4MB**，板载 PSRAM 只有 8MB——解码输出缓冲分配必然失败。V0.2.4 的 SIMD 对齐修复方向没错，但内存这道墙没过（7 张失败 ≈ 7 张 QSXGA 新照片；旧小图不受影响）。

### 修复：esp_new_jpeg 内置缩放解码
- esp_new_jpeg（工程锁定 1.0.2，README 明确支持）解码器自带 **scale 级**（目标分辨率 8 倍数、最大 1/8），解码时直接输出缩小后的图，**不再分配全尺寸 RGB565**：
  - **缩略图**：按宽度上限 320 解码（2560×1920 → 320×240，约 150KB）；
  - **全屏查看**：按宽度上限 640 解码（→640×480，约 600KB；屏只有 240×320，CONTAIN 显示足够清晰）。
- `DecodeJpegToRgb565` 增加 `max_w` 参数：两遍解析（第一遍拿原始尺寸，第二遍按 scale 目标解码），输出缓冲 16 字节对齐 + 4KB 余量；缩略图的最近邻降采样逻辑不变（320→72）。
- 全黑检测、失败计数上屏逻辑保留。

### 修改 / Changed
- `main/boards/common/photo_album.cc`：`DecodeJpegToRgb565` 加 scale 解码（`max_w` 参数）；缩略图/全屏调用点分别传 320/640。
- `VERSION` / `CMakeLists.txt` → 0.2.5

### 需实机验证 / Verification
- 「打开相册」：11 张缩略图应全部显示（含 2560×1920 的新照片）；状态栏不应出现「解码失败N」。
- 点击缩略图 / 「下一张/上一张」：全屏应显示照片（640×480 级别清晰度），顶部「第N张 / 共M张」与所点照片对应。
- 若仍有失败计数：截图给我（可判断是渐进式 JPEG 还是其他原因）。

## [V0.2.4] - 2026-12-09

小版本：四项实机反馈一次解决——①相册缩略图黑/空；②导出照片分辨率太小；③SD 写卡慢（400kHz）；④「你好小白」唤醒迟钝（V0.1.1 换小模型后）。

### 1. 缩略图黑/空修复
V0.2.3 实机（拔掉 BLK 线后）SD 挂载成功、相册列出 4 张、按钮正常——只剩 JPEG 解码→显示失败。根因与对策：
1. **esp_new_jpeg SIMD 对齐要求**：esp_new_jpeg 在 ESP32-S3 上走 SIMD，输入/输出缓冲必须 **16 字节对齐**，普通 `heap_caps_malloc` 不保证。补齐两处：
   - 解码输出缓冲（RGB565）与输入缓冲（JPEG 文件 `ReadPhoto`）：`heap_caps_aligned_alloc(16, ...)`。
2. **全黑检测兜底**：解码成功后抽样像素全 0 判为失败，不再显示黑图。
3. **失败计数上屏**：缩略图读取/解码失败时状态栏显示「相册 共N张 解码失败M」，无串口可判断故障层级。

### 2. 照片按最大分辨率存储（OV5640 QSXGA）
- **原路径照片只有 320×240**：旧逻辑用预览帧（QVGA YUV422）经 image_to_jpeg 再编码。用户导出照片后分辨率过小。
- **新路径 `CaptureHighResJpeg()`**：拍照存卡时临时把摄像头重初始化为 **JPEG 模式 + QSXGA（2592×1944，5MP）**，丢 4 帧等曝光/白平衡收敛后取 JPEG 帧，直接存卡（sensor 硬件 AWB 直出，无需软件编码）；随后恢复预览管线（QVGA YUV422 + 方向设置）并重抓预览帧。JPEG 缓冲 16 字节对齐（缩略图 SIMD 解码）。
- 取舍：拍照耗时约增加 2–3 秒（两次摄像头重初始化 + 丢帧），存卡照片与预览分辨率不再相同属预期。

### 3. SD 写卡提速（20MHz 优先 + 400kHz 自动降级）
- V0.2.3 的 400kHz 是 BLK 干扰存在时的保守值；**BLK 已拔线，干扰源已移除**。本版挂载先试 20MHz（`SDMMC_FREQ_DEFAULT`），失败自动降级 400kHz 重试（旧行为保留兜底）。
- 效益：QSXGA 照片约 300–600KB，20MHz 下写卡 <1s；若仍停留在 400kHz 档写一张需 6–12s——若实机拍照存卡明显偏慢，语音会报挂载信息可确认落在哪一档。

### 4. 唤醒灵敏度补偿（阈值 20 → 10）
- V0.1.1 把 MultiNet 模型 mn6_cn 换成 mn5q8_cn（省 1.48MB flash 解决联网重启），实机反馈唤醒变迟钝——与当时 CHANGELOG 预判的「准确率略降」吻合。
- 本版 `-dl` 变体注入 `CONFIG_CUSTOM_WAKE_WORD_THRESHOLD=10`（默认 20，越小越灵敏），无内存代价。**取舍**：误唤醒概率会上升，若出现频繁误唤醒可回调至 15；若调阈值后仍不理想，下一步评估回退 mn6_cn（需重验联网重启问题）。

### 修改 / Changed
- `main/boards/common/photo_album.{h,cc}`：解码缓冲 16 字节对齐、全黑检测、失败计数与状态栏显示。
- `main/boards/common/sd_photo_store.cc`：`ReadPhoto` 对齐分配；挂载 20MHz 优先 + 400kHz 降级。
- `main/boards/common/esp32_camera.{h,cc}`：保存初始 config；新增 `CaptureHighResJpeg()`（QSXGA JPEG 直拍）；`Capture()` 存卡钩子改走高分辨率路径；sensor 方向设置抽为 `ApplySensorOrientation()` 供重初始化复用。
- `main/boards/bread-compact-wifi-s3cam/config.json`：`-dl` 变体注入 `CONFIG_CUSTOM_WAKE_WORD_THRESHOLD=10`。
- `VERSION` / `CMakeLists.txt` → 0.2.4

### 需实机验证 / Verification
1. 「打开相册」：缩略图应显示（QSXGA 直拍 JPEG 为 baseline，解码兼容）；若状态栏出现「解码失败N」→ 用换卡/换照片排查。
2. 「拍一张照」：导出照片应为 2592×1944；拍照到存卡完成约 3–5 秒属预期（重初始化+丢帧+写卡）。
3. 喊「你好小白」：应明显更易唤醒；留意是否出现误唤醒。
4. SD 日志/行为：挂载落在 20MHz 档（写卡快）；若 20MHz 失败自动回 400kHz，功能不丢但写卡慢。

## [V0.2.3] - 2026-12-09

小版本：针对 V0.2.2 实机两个反馈的修复尝试。

### 反馈与对策
1. **SD 挂载错误 `ESP_ERR_INVALID_RESPONSE`**：卡能应答但信号级失败。两个可疑因素一起修：
   - **挂载时钟降到 400kHz**（`SDMMC_FREQ_PROBING`）：卡识别在 400kHz 后，CSD/SCR 读取按 max_freq 走——20MHz 在内部上拉+信号完整性不足时会出 INVALID_RESPONSE。先低速打通，验证后再提频。
   - （备用诊断：若 400kHz 仍 INVALID_RESPONSE → 重点怀疑卡座接触/卡本身/V1.6 引脚差异，需换卡或重插卡试验。）
2. **喇叭无声音**：用户是否已移线未确认。固件侧消除一个潜在故障源——**板载 WS2812 彩灯驱动（RMT）彻底移除**：`GetLed()` 改为返回 `NoLed` 空操作。此前 RMT 在音频启动后若抢占 GPIO48 会杀死 BCLK 导致无声；移除后 GPIO48 只归 I2S。若移线正确仍无声，下一步怀疑 DOUT/BCLK 线序对调。

### 修改 / Changed
- `main/boards/common/sd_photo_store.cc`：挂载时钟 20MHz → 400kHz。
- `main/boards/bread-compact-wifi-s3cam/compact_wifi_board_s3cam.cc`：`GetLed()` 返回 `NoLed`（彩灯功能移除，GPIO48 完全归音频）。
- `VERSION` / `CMakeLists.txt` → 0.2.3

### 需实机验证 / Verification
- 确认 2 根杜邦线已移（39→14、40→48，LRC 留 41），烧录本版后：喇叭应恢复发声（若仍无声，尝试把 14 和 48 上的两根线互换——DOUT/BCLK 可能接反）。
- 语音「打开相册」看是否挂载成功；仍失败则报出新的错误码。

## [V0.2.2] - 2026-12-09

小版本：**SD 挂载失败可诊断**。V0.2.1 实机反馈 SD 仍挂载失败（相册显示「未检测到SD卡」），但用户没有串口看不到具体原因。本版把挂载错误暴露到两个通道：

### 新增 / Added
- `SdPhotoStore` 记录最近一次挂载失败的错误码与名称（如 `0x109 ESP_ERR_NOT_FOUND`），新增 `RetryMount()`（用已保存引脚重试）。
- **打开相册自动重试挂载**：卡是开机后才插的也能在下次「打开相册」时被识别。
- **相册界面显示具体错误**：原来只有「未检测到SD卡」，现在显示错误码。
- **语音直接播报原因**：`self.album.open` 返回 JSON 增加 `sd` 与 `error` 字段，并指示助手把错误告诉用户（例如卡没插好 → 提示重插；格式不对 → 提示格 FAT32）。

### 修改 / Changed
- `main/boards/common/sd_photo_store.{h,cc}`（错误记录 + RetryMount + TryMountLocked）
- `main/boards/common/photo_album.cc`（重试挂载 + 界面/工具错误透出）
- `VERSION` / `CMakeLists.txt` → 0.2.2

### 判定 / Diagnostics
- 烧录本版后喊「打开相册」，语音会报出挂载失败的具体错误码：
  - `ESP_ERR_NOT_FOUND` 类 → 卡未识别：检查卡是否插到位 / 卡座引脚（V1.6 板如与 39/38/40 不符需再查）；
  - `ESP_ERR_INVALID_STATE`/`ESP_FAIL` 类 → 卡能通信但挂载失败：**卡不是 FAT32**（exFAT/NTFS 需格式化为 FAT32）。

## [V0.2.1] - 2026-12-09

小版本：SD 卡从「SPI 共享总线待定引脚」改为**板载卡座真实接线（SDMMC 1-bit）**，激活 GOOUUU ESP32-S3-CAM 上的 TF 卡。

### 背景 / Context
- 用户提供板子照片，确认板型为 **GOOJUU（果云）ESP32-S3-CAM V1.6**（ESP32-S3-WROOM-1 N16R8，OV5640 摄像头引脚与 ESP32S3_EYE 一致，与本板 config.h 完全吻合）。
- 板载 TF 卡座为**硬连线 SDMMC 单线模式**：CLK=GPIO39、CMD=GPIO38、D0=GPIO40（多个独立来源交叉验证：GitHub GOOUUU_ESP32-S3-CAM 引脚图、CSDN 实测 v1.3、果云开发指南原理图）。
- V0.2.0 预研的「SD SPI 与 LCD 共享总线（GPIO3/14）」方案作废：GPIO3 实际被充电检测占用，且卡座引脚根本不可选。

### 引脚冲突解决（需用户移动 2 根杜邦线）
- **扬声器 DOUT：GPIO39 → GPIO14**（板上唯一完全空闲引脚）。
- **扬声器 BCLK：GPIO40 → GPIO48**（板载 WS2812 彩灯牺牲：音频启动后彩灯熄灭，纯装饰损失）。
- **LCD 背光 BLK 留在 GPIO38 与 SD_CMD 共享**：SD 挂载成功后背光固定最亮（亮度调节失效）；挂载失败则亮度调节正常。构造顺序保证 SD 后挂载、独占引脚。
- 电量/充电检测（GPIO3）、串口烧录（GPIO43/44）完整保留。

### 修改 / Changed
- `sd_photo_store`：SDSPI → **SDMMC 1-bit**（`SDMMC_HOST_DEFAULT()` 20MHz + `SDMMC_SLOT_FLAG_INTERNAL_PULLUP`），挂载失败日志注明卡需 FAT32。
- `config.h`：SD 引脚宏 39/38/40；扬声器 DOUT=14、BCLK=48（注释说明改线原因）。
- `main/CMakeLists.txt`：PRIV_REQUIRES 增加 `esp_driver_sdmmc`。
- 板级 `InitializeSpi` MISO 恢复 `GPIO_NUM_NC`（不再与 SD 共享 SPI 总线）。
- `VERSION` / `CMakeLists.txt` → 0.2.1。

### 需实机验证 / Verification
- 用户移动 2 根杜邦线（DOUT 39→14，BCLK 40→48）并烧录本版后：
  - 语音「打开相册」应列出卡内照片（卡须 **FAT32** 格式，exFAT 无法挂载）；
  - 拍照自动存卡、缩略图/全屏/翻页、语音翻页；
  - 扬声器发声正常（新引脚）、彩灯熄灭属预期、背光固定最亮属预期。

## [V0.2.0] - 2026-12-09

大版本：**SD 卡照片存储 + 屏幕相册 + 语音调取**（用户三阶段路线的第二阶段）。

### 新增 / Added
- **SD 卡照片存储**（`main/boards/common/sd_photo_store.{h,cc}`）：
  - SDSPI 方式挂载 FATFS 到 `/sdcard`，**与 LCD 共享 SPI3 总线**（ESP-IDF SPI master 每设备独立时钟：屏 40MHz / SD 20MHz 自动切换）；
  - 每次拍照自动存卡：`Esp32Camera::Capture()` 成功后用与预览/AI 上传同一份白平衡数据编码 JPEG（质量 80），写入 `/sdcard/DCIM/IMG_YYYYMMDD_HHMMSS.jpg`（重名自动加 `_1/_2` 后缀；时钟未同步时用 tick 命名）；
  - 引脚未知/未接线/挂载失败时**优雅降级**：拍照照常、不存卡，相册显示「未检测到SD卡」。
- **屏幕相册（完整版）**（`main/boards/common/photo_album.{h,cc}`）：
  - 缩略图网格 3×3（每张从 JPEG 解码并降采样到 72×54 RGB565），底部翻页按钮；
  - 点缩略图进入全屏（240×320 自适应 CONTAIN 显示），「上一张/下一张/关闭」，顶部显示「第N张/共M张」；
  - 点右上角 X 整体退出；解码在显示锁外进行，UI 不冻结；退出相册释放全部解码内存。
- **语音调取（MCP 工具）**：`self.album.open / show_latest / next / prev / close`——"打开相册""看最新照片""下一张/上一页""关闭相册"即可语音操控。
- 相机新增 `EncodeCurrentFrameToJpeg()` 公共方法（与 `Explain()` 共用同一套编码选择逻辑）。

### 技术要点 / Notes
- 缩略图/全屏解码用 `esp_new_jpeg`（工程已有依赖），参考 sensecap-watcher 的解码流程；
- FATFS 长文件名支持：`-dl` 变体新增 `CONFIG_FATFS_LFN_HEAP=y` + `CONFIG_FATFS_MAX_LFN=255`；
- **TF 卡座引脚待定**：整板成品板载卡座实际接线需用户提供板子型号/丝印/照片后确认（GPIO3 已被充电检测占用，不能按共享总线预研方案用 GPIO3）。当前 `config.h` 中 `SD_CARD_MISO_PIN`/`SD_CARD_CS_PIN` 为 `GPIO_NUM_NC`，固件可正常构建运行，只是不挂载 SD；确认引脚后填入宏即可激活。
- 已知引脚现状：GPIO3 = 充电检测输入（PowerManager）；GPIO14 = LAMP 宏（本板未实例化，实际空闲备用）；屏 CLK/MOSI = GPIO19/20（SD 共享）。

### 修改 / Changed（文件）
- `main/boards/common/sd_photo_store.{h,cc}`（新增）
- `main/boards/common/photo_album.{h,cc}`（新增）
- `main/boards/common/esp32_camera.{h,cc}`（存卡钩子 + 编码方法）
- `main/boards/bread-compact-wifi-s3cam/config.h`（SD 引脚宏）+ `compact_wifi_board_s3cam.cc`（挂载+相册初始化+SPI 总线 MISO）+ `config.json`（FATFS LFN）
- `main/CMakeLists.txt`（新增源文件）
- `VERSION` / `CMakeLists.txt` / `CHANGELOG.md`

### 需实机验证 / Verification
- 无卡状态：拍照正常、语音"打开相册"显示「未检测到SD卡」、不崩溃。
- 插卡状态（引脚确认后）：拍照自动存卡、相册缩略图/翻页/全屏正常、语音翻页正常。

## [V0.1.1] - 2026-12-09

小版本：「你好小白」最后一次软件手段——把 MultiNet 中文模型从 `mn6_cn` 换成更小的 `mn5q8_cn`。

### 背景 / Context
- V0.1.0 实机反馈：关闭唤醒词音频上传后**联网仍重启**，确认常规内存优化无效，剩余根因为 MultiNet 模型基础开销（PSRAM/内部RAM）或供电 brownout。
- 本版是软件层面最后一张牌：换用 esp-sr 更小的中文命令词模型，若仍重启则基本锁定供电问题，需硬件改善。

### 核实结论（esp-sr 2.4.7，工程锁定版本）
- Kconfig 符号存在：`SR_MN_CN_MULTINET5_RECOGNITION_QUANT8`（mn5q8_cn，支持 ESP32-S3）。
- 模型体积：mn5q8_cn 2.20MB vs mn6_cn 3.68MB，**省约 1.48MB flash**，运行时内存占用与算力开销同步更低。
- ESP32-S3 预编译 `libmultinet.a` 内含 `multinet5_quantized8` 算子（11 处符号）。
- 固件代码兼容：`custom_wake_word.cc` 按模型名通用加载（`esp_mn_handle_from_name`），无 mn6 专属调用。

### 修改 / Changed
- `scripts/build.py`：`_wake_word_sdkconfig_options()` 新增 `custom5` 特殊值（`CONFIG_USE_CUSTOM_WAKE_WORD=y` + `CONFIG_SR_MN_CN_MULTINET5_RECOGNITION_QUANT8=y`），原有 `custom`（mn6）保留不动。
- `.github/workflows/build-custom.yml`：构建参数 `--wake-word custom` → `--wake-word custom5`。
- `VERSION` / `CMakeLists.txt`：0.1.0 → 0.1.1。

### 预期与风险 / Expectations
- 预期固件体积比 V0.1.0 缩约 1.4MB（模型变小）。
- 已知取舍：mn5q8 为量化 mn5 代模型，对部分发音的识别准确率略低于 mn6，唤醒灵敏度可能有轻微变化；「你好小白」为常规命令词，理论可用，需实机验证。
- 判定标准：本版若联网后仍重启 → 软件层面再无优化空间，基本锁定供电 brownout（改善方向：更粗短电源线、5V/2A 以上电源、电源入口加 470µF 以上电容），同时建议直接退回 V0.0.9 WakeNet 配置推进 V0.2.0 SD 卡功能。

### 修改 / Changed（文件）
- `scripts/build.py`
- `.github/workflows/build-custom.yml`
- `VERSION` / `CMakeLists.txt` / `CHANGELOG.md`

## [V0.1.0] - 2026-12-09

大版本：恢复「你好小白」自定义唤醒词（MultiNet），并做针对性内存优化，缓解 V0.0.6/0.7 出现的联网重启问题。

### 背景 / Context
- V0.0.8 单变量验证确认：重启根因是 MultiNet 大模型的资源压力（WakeNet 版不重启）。
- MultiNet 固有开销：约 3.4MB 模型常驻 PSRAM + 独立检测路径；此外唤醒词音频上传链路还会带来一次性开销：28KB 编码任务栈（PSRAM）+ Opus 编码器内存 + 32KB 音频缓存。
- 本版策略：保留 MultiNet，砍掉「唤醒词音频上传」整条链路。

### 新增 / Changed
- **唤醒词恢复**：云端构建 `--wake-word` 由 `nihaoxiaozhi` 改回 `custom`（MultiNet `mn6_cn`「你好小白」）。
- **关闭唤醒词音频上传**：config.json（240x320-dl 变体）注入 `CONFIG_SEND_WAKE_WORD_DATA=n`：
  - 应用层走 `#else` 干净分支（只放提示音进聆听态，不再上传唤醒词音频，对话音频不受影响）；
  - `custom_wake_word.cc` 的 32KB 音频缓存不再分配（原 `#if` 保护）。
- **编码任务彻底短路**：`afe_audio_engine.cc` 的 `EncodeWakeWordData()` 入口新增 `#if !CONFIG_SEND_WAKE_WORD_DATA return;`。此前该调用点（`BeginWakeWordInvoke`）不受开关保护，即使配置关闭仍会创建编码任务、分配 28KB 栈并打开 Opus 编码器；短路后这些开销全部消除。对 `SEND_WAKE_WORD_DATA=y` 的构建编译产物无任何影响。

### 保留 / Unchanged
- V0.0.9 的屏幕反色修复（NO_IPS 变体）、12 张小白表情、`--disable-ota-upgrade` 关闭自动 OTA。

### 风险与验证 / Verification
- 若本版联网后仍重启 → 内存优化不足，剩余根因为供电（brownout）或 PSRAM 余量不足，软件层面无更多安全余量可挤，需硬件改善（更粗短电源线、5V/2A 以上电源、电源入口加 470µF 以上电容）。
- 需实机验证：喊「你好小白」能稳定唤醒、联网不重启、表情/主题颜色保持正常。

### 修改 / Changed（文件）
- `.github/workflows/build-custom.yml`
- `main/boards/bread-compact-wifi-s3cam/config.json`
- `main/audio/engines/afe_audio_engine.cc`
- `main/boards/bread-compact-wifi-s3cam/README.md`
- `VERSION` / `CMakeLists.txt` / `CHANGELOG.md` / `releases/README.md`

## [V0.0.9] - 2026-12-09

修复从 V0.0.1 起就存在的**屏幕整体反色**问题（历史遗留，与唤醒词/表情改动无关）。

### 根因 / Root cause
- `config.h` 的 `CONFIG_LCD_ST7789_240X320`（IPS）分支设 `DISPLAY_INVERT_COLOR=true`，经 `esp_lcd_panel_invert_color(panel, true)` 使 LCD 面板对所有像素按位取反。该标志是面板寄存器级，**同时作用于三条独立渲染路径**：LVGL 主题 UI、PNG 表情图片、摄像头预览帧缓冲。
- 因此用户同时观察到：深色主题（代码 `0x000000`）显示白底、浅色主题（`0xFFFFFF`）显示黑底；深蓝圆底+白色机器人的表情取反成橙黄底+**黑色**头像（即"黑色小人"）；拍照预览颜色失真。
- 这也解释了 V0.0.1–V0.0.5 连续多版修摄像头白平衡"都不太理想"：白平衡在数据层修正，抵消不了显示层的整体取反。
- RGB 元素顺序错只会导致红蓝互换，不会黑白颠倒，故排除 RGB order。

### 修复 / Fixed
- `main/boards/bread-compact-wifi-s3cam/config.json`：两个 build 变体的 LCD 配置由 `CONFIG_LCD_ST7789_240X320=y`（IPS, invert=true）切到项目现成的 `CONFIG_LCD_ST7789_240X320_NO_IPS=y`（Non-IPS, invert=false）。
- 该变体在 `config.h` 中除 `DISPLAY_INVERT_COLOR` 外，其余 11 项（尺寸/镜像/swap/offset/RGB 顺序/背光/SPI 模式）与 IPS 分支完全一致，属严格单变量修改，不改板级已有定义、不新增变体。

### 保留 / Unchanged
- 唤醒词 WakeNet「你好小智」（V0.0.8 的稳定配置，不重启）；12 张小白表情；`--disable-ota-upgrade` 关闭自动 OTA。

### 验证 / Verification
- 本地已验证：config.json 合法、两分支逐项 diff 仅 `invert` 不同、build.py 能解析 `NO_IPS` 且 choice 内合法、版本一致性。
- 需实机验证：主题深浅色背景正常、表情恢复为深蓝底白色机器人、拍照预览颜色正常、仍不重启。

### 修改 / Changed（文件）
- `main/boards/bread-compact-wifi-s3cam/config.json`
- `VERSION`
- `CMakeLists.txt`
- `CHANGELOG.md`
- `releases/README.md`
- `main/boards/bread-compact-wifi-s3cam/README.md`

## [V0.0.8] - 2026-12-09

诊断版本：唤醒词退回 V0.0.5 的 WakeNet 固定模型，用于验证 V0.0.6/0.7「联网后一直重启」是否由 MultiNet 自定义唤醒词大模型引起。本版相对 V0.0.7 **只改唤醒词一项**，表情与关闭自动 OTA 的设置均保留。

### 背景 / Context
- V0.0.5（正常）用 WakeNet `wn9_nihaoxiaozhi_tts`，固件 9.65 MB；V0.0.6 起换成 MultiNet `mn6_cn`，固件 13.23 MB（+3.58 MB，几乎全是 MultiNet 模型）。
- MultiNet 引入独立处理任务（28 KB PSRAM 栈 + 内部 RAM 断言）、更大的模型常驻内存；该板内部堆预留仅 100 KB，联网时 TLS/协议 buffer 叠加，怀疑触发内存耗尽或欠压（brownout）重启。
- 表情仅 248 KB 图片、开机即正常显示，嫌疑较低。

### 修改 / Changed
- **唤醒词回退**：云端构建 `--wake-word` 由 `custom` 改回 `nihaoxiaozhi`（S3 上解析为 `wn9_nihaoxiaozhi_tts` + `CONFIG_USE_AFE_WAKE_WORD=y`），唤醒词恢复为「你好小智」。
- **保留项**：12 张小白表情、`CONFIG_DISABLE_OTA_UPGRADE`（关闭自动 OTA）不变。
- 根 `CMakeLists.txt` `PROJECT_VER` → `0.0.8`；`VERSION` → `V0.0.8`。
- 板级 README 更新唤醒词说明，标注 V0.0.8 为诊断状态。

### 验证 / Verification
- 预期：若本版联网后不再重启 → 确认 MultiNet 是根因，后续在保留「你好小白」前提下做内存/供电优化（如关闭 wake-word 上传、增大内部堆预留、外置供电）。
- 若仍重启 → 排除唤醒词，转向表情资源或供电方向，需串口日志（brownout / OOM / 断言）定位。

## [V0.0.7] - 2026-12-09

诊断版本：关闭固件自动 OTA 升级，用于验证 V0.0.6 实机「联网后一直重启」是否由 OTA 升级/ reboot 循环引起。唤醒词「你好小白」与 12 张小白表情全部保留。

### 修复 / Fixed
- **联网后反复重启（待验证）**：V0.0.6 联网后屏幕停在「检查新版本...」并持续重启。V0.0.7 保留 OTA 端点查询（MQTT/WebSocket/激活配置仍从该端点下发，缺了设备连不上服务器），但不再下载/刷写服务器报告的固件镜像，从而断开可能的「检测到新版本 → 刷入 → 自动重启 → 再次检测」循环。若本版不再重启，即可确认根因在 OTA 环节；若仍重启，则转向供电/PSRAM/Multinet 资源方向排查。

### 新增 / Added
- **Kconfig 开关 `CONFIG_DISABLE_OTA_UPGRADE`（实际符号 `CONFIG_DISABLE_OTA_UPGRADE`）**：默认 `n`（保持原有自动升级行为），置 `y` 时跳过固件刷写分支但保留配置拉取。
- **构建参数 `--disable-ota-upgrade`**：`scripts/build.py` 新增该开关，向 sdkconfig 注入 `CONFIG_DISABLE_OTA_UPGRADE=y` 并做 Kconfig 校验；仅影响构建配置，不改唤醒词/表情/网络协议。云端 `build-custom.yml` 已启用。

### 修改 / Changed
- `main/application.cc`：`CheckNewVersion()` 的升级分支用编译期开关包裹；禁用时打印 `Automatic firmware OTA upgrade disabled by config; ignoring server firmware ...` 日志并继续正常启动。
- 根 `CMakeLists.txt`：`PROJECT_VER` 由 `0.0.6` 改为 `0.0.7`（固件命名/内部版本取自此处）。
- `VERSION`：`V0.0.6` → `V0.0.7`。

### 验证 / Verification
- 本地已验证：Python 语法、参数贯穿 CLI→build_board→sdkconfig→校验链路、Kconfig 符号存在、版本比较逻辑不受影响。
- 需实机验证：烧录本版后联网不再重启；若仍重启，需抓串口日志（重点看 `Ota:` 输出与是否出现 panic/Guru Meditation）以区分供电/内存问题。

### 修改 / Changed（文件）
- `VERSION`
- `CMakeLists.txt`
- `CHANGELOG.md`
- `main/Kconfig.projbuild`
- `main/application.cc`
- `scripts/build.py`
- `.github/workflows/build-custom.yml`

## [V0.0.6] - 2026-12-09

唤醒词从「你好小智」改为「你好小白」，并为小白换上专属表情图片集，覆盖完整交互状态机。

### 新增 / Added
- **自定义唤醒词「你好小白」**：唤醒词实现从 WakeNet 固定模型切换为 Multinet 自定义命令词（esp-sr `mn6_cn`），离线识别拼音 `ni hao xiao bai`，显示/问候文本为「你好小白」。阈值沿用 `CONFIG_CUSTOM_WAKE_WORD_THRESHOLD=20`（越小越灵敏，range 1–99，可在 menuconfig 调整）。
- **构建参数 `--wake-word custom`**：`scripts/build.py` 新增 `custom` 特殊值，自动设置 `CONFIG_USE_CUSTOM_WAKE_WORD=y` 与 `CONFIG_SR_MN_CN_MULTINET6_QUANT=y`，并限定仅在 ESP32-S3/P4/S31 + PSRAM 目标可用；云端构建工作流改用它。
- **小白专属表情图片集**：新增 `main/assets/xiaobai-emoji/`，含 12 张深蓝圆形徽章风格的白色机器人表情 PNG（128×128，合计约 248KB）：`neutral`、`happy`、`listening`、`thinking`、`surprised`、`sleepy`、`speaking`、`warning`、`excited`、`sad`、`angry`、`love`。图片按 emotion 名命名，直接由 `index.json` 的 `emoji_collection` 加载。
- **项目内表情资源路径**：`scripts/build_default_assets.py` 的 `get_emoji_collection_path()` 优先查找 `main/assets/<collection>`；`main/CMakeLists.txt` 的表情依赖 glob 同步覆盖该目录。

### 修改 / Changed
- **表情状态机**：`main/application.cc` 在唤醒瞬间显示 `surprised`（经 `Schedule()` 切回主线程），连接状态显示 `thinking`，聆听状态显示 `listening`；说话状态不覆盖表情，让服务器下发的 `happy`/`sad` 等生效；图片缺失时由字体图标兜底。
- **消除开机双报错**：开机表情由 `robot_2` 改为 `neutral`，不再因该板表情包未声明 `robot_2` 而打印两条错误日志。
- **固件版本命名修复**：根 `CMakeLists.txt` 的 `PROJECT_VER` 从 `2.6.0` 改为 `0.0.6`（`scripts/build.py` 的 zip 命名取自此处而非 `VERSION` 文件），使固件产物正确命名为 `v0.0.6_...zip` / `_merged.bin`。

### 验证 / Verification
- 本地已验证：Python 语法、`custom` 唤醒词配置映射（S3 通过、ESP32 正确拒绝）、表情资源路径解析、12 张图片齐全、表情包体积 284KB（远小于 8MB assets 分区）。
- 需实机验证：喊「你好小白」能稳定唤醒、屏幕表情随状态切换、电流/内存无异常。
- 固件产物由 GitHub Actions `build-custom` 云端构建后放入 `releases/`。

### 修改 / Changed（文件）
- `main/Kconfig.projbuild`
- `main/CMakeLists.txt`
- `main/application.cc`
- `main/assets/xiaobai-emoji/*.png`（新增 12 张）
- `scripts/build.py`
- `scripts/build_default_assets.py`
- `.github/workflows/build-custom.yml`
- `VERSION`

## [V0.0.5] - 2026-11-27

修复 V0.0.4 固定白平衡校正无效的问题。V0.0.4 发布后实拍反馈"与上一版差不多"；在相同条件下重新拍白纸与人物，白纸仍呈青蓝（RGB 约 15/130/254，红通道几乎为零），人物整体深蓝。用 BT.601 反推原始 YUYV 约为 U≈200 / V≈69（中性应为 128/128），说明 V0.0.4 的 −36/+41 固定偏移仅为实际所需的一半左右——其数值来自"手机拍屏幕照片"的二次推算，中间叠加了屏幕色偏和手机 ISP，不可靠。

### 修复 / Fixed
- **改用灰度世界自动白平衡（Gray World AWB）**：`CorrectYuyvWhiteBalance()` 不再使用固定偏移，而是在每帧上采样统计 U/V 均值，自动把均值拉回中性 128。校正量按每帧实际数据计算，能自适应传感器输出偏差与光照变化，无需任何手工标定常量。
- **校正限幅**：单通道校正量限制在 ±80，避免拍摄大面积纯色物体时过度校正。
- **诊断日志**：每次采集打印 `AWB: raw U=... V=... -> offset U=... V=...`，可通过串口直接读取传感器真实 UV 值，便于后续精确诊断。
- **预览与上传一致**：校正后的 YUYV 仍缓存于 `yuv_corrected_buf_`，同时供预览的 YUYV→RGB565 转换和 `Explain()` 的 JPEG 编码使用。

### 验证 / Verification
- 对着白纸拍照：白纸应恢复中性白/浅灰，红通道不再缺失；人物肤色应自然。
- 若仍有偏差，读取串口 AWB 日志中的 raw U/V 值反馈，可据此调整 `kAwbNeutral` 目标或限幅。

### 修改 / Changed
- `main/boards/common/esp32_camera.cc`（新增 `<cstdint>`，重写白平衡函数）

## [V0.0.4] - 2026-11-26

修复 V0.0.3 拍照画面整体偏青蓝、红通道不足的问题。白纸测试确认：屏幕 UI 白色文字显示为中性白（约 RGB 203/201/196），而摄像头预览的白纸呈青蓝色（约 RGB 106/192/244），说明屏幕与手机拍摄链路正常，偏色来自摄像头输出数据本身。

### 修复 / Fixed
- **根因**：OV5640 模组的自动白平衡（AWB）虽处于自动模式，但收敛不准。白纸在原始 YUYV 帧中 U≈164、V≈87，而中性白应为 U=V=128，即 U 偏高约 36、V 偏低约 41，导致转换后红色不足、画面偏青蓝。
- **YUV 域白平衡校正**：在 `Esp32Camera::Capture()` 中新增 `CorrectYuyvWhiteBalance()`，对整帧 YUYV 的 U 分量减 36、V 分量加 41（限幅 0–255），把中性色拉回中性。校正系数集中在 `kWhiteBalanceUOffset` / `kWhiteBalanceVOffset` 两个常量，便于后续按实测微调。
- **预览与上传一致**：校正后的 YUYV 帧缓存在 `yuv_corrected_buf_`，既用于预览的 YUYV→RGB565 转换，也作为 `Explain()` 的 JPEG 编码输入，AI 看到的颜色与屏幕预览一致。

### 验证 / Verification
- 用白纸对着摄像头拍照：预览与上传图片中的白纸应恢复中性白/浅灰，不再偏青蓝。

### 修改 / Changed
- `main/boards/common/esp32_camera.h`
- `main/boards/common/esp32_camera.cc`

## [V0.0.3] - 2026-11-26

修复 V0.0.2 拍照仍出现彩虹/等高线状伪彩的问题。根据实拍截图判断，OV5640 在该套件上实际输出的是 **YUYV（YUV422）**，此前强行按 RGB565 解析，导致亮度基本正常但色相被严重打乱；仅调整 RGB565 字节序或 R/B 位域无法根治。

### 修复 / Fixed
- **摄像头输入格式改为原生 YUV422**：定制变体下 `config.pixel_format` 由 `PIXFORMAT_RGB565` 改为 `PIXFORMAT_YUV422`，不再依赖 OV5640 的 RGB565 寄存器配置。
- **新增显式 YUYV→RGB565 转换**：`Esp32Camera::Capture()` 中使用 BT.601 整数公式，把摄像头原生 YUYV 数据转换成 LVGL 可直接显示的 RGB565 预览；每两个像素共享一组 U/V，转换在 PSRAM 缓冲区中完成。
- **AI 上传保持原生 YUYV**：`Explain()` 对 YUV422 帧直接以 `V4L2_PIX_FMT_YUYV` 送给 JPEG 编码器，不再经过有损的 RGB565 中转，去掉了红蓝/伪彩修正链条。
- 移除板级 `SetSwapBytes()` / `SetSwapRBChannels()` 调用；保留这两个接口供其他 RGB565 板型使用，但本定制变体不再需要。

### 说明 / Notes
- 画面中若仍有细密彩色条纹，可能是手机拍摄 LCD 产生的摩尔纹，请以肉眼直视屏幕或改变拍摄角度为准。
- 本版本只改摄像头颜色链路，不影响语音、联网、电池管理和预览缩放逻辑。

### 修改 / Changed
- `main/boards/bread-compact-wifi-s3cam/compact_wifi_board_s3cam.cc`
- `main/boards/common/esp32_camera.cc`

## [V0.0.2] - 2026-11-26

修复 V0.0.1 拍照画面仍红蓝错色的问题：V0.0.1 的代码与说明不一致，实际多开了一次字节交换。

### 修复 / Fixed
- **拍照画面红蓝错色（本版本重点）**：V0.0.1 的变更说明写的是「关闭字节交换 + 只重排 R/B 位域」，但板级代码实际写成了 `SetSwapBytes(true)` + `SetSwapRBChannels(true)`，即字节交换和通道重排同时开启。字节交换会把 5/6/5 位域打乱，再叠加 R/B 重排后颜色依旧错乱。
  - 根因澄清：查阅 Linux 内核 OV5640 驱动源码确认，寄存器 `0x4300 = 0x61` 表示 **RGB565 大端**（字节序 `{r[4:0],g[5:3]},{g[2:0],b[4:0]}`），`0x6F` 才是小端——两者都是 **RGB 顺序，并非 BGR**。此前「OV5640 输出 BGR565」的判断有误。
  - 依据实测反馈反推：仅关字节交换（`swap=false`、不重排）时画面绿色正常、红蓝对调，说明字节序已被 LVGL 正确接受，只差 R/B 两个 5 位通道互换。因此本版本采用 **`SetSwapBytes(false)` + `SetSwapRBChannels(true)`**（四种组合中唯一未真正验证过的一种），一次修正预览与上传 JPEG。
  - 位域重排公式保持不变：`((v & 0x001F) << 11) | (v & 0x07E0) | ((v >> 11) & 0x001F)`，只交换高低 5 位，保留 G[5:0]。
- **预览位置**：全屏预览对象按比例缩放后居中（`LV_IMAGE_ALIGN_CENTER`）。320×240 画面在 240×320 屏幕上以宽度为准铺满，不再缩在一角。

### 说明 / Notes
- 若本版本颜色仍不理想，可快速在 `compact_wifi_board_s3cam.cc` 切换四个独立开关组合（`SetSwapBytes` × `SetSwapRBChannels`）中的任意一种，重新构建即可；两开关相互正交，调整成本很低。

### 修改 / Changed
- `main/boards/bread-compact-wifi-s3cam/compact_wifi_board_s3cam.cc`
- `main/boards/common/esp32_camera.cc`
- `main/display/lcd_display.cc`
- `main/Kconfig.projbuild`

## [V0.0.1] - 2026-11-26

首个版本。基于官方 `78/xiaozhi-esp32` 的 `v2.6.0` tag（commit `4de00ae`）定制，面向面包板 ESP32-S3-CAM（**OV5640** 摄像头 + ST7789 240×320 屏幕），并修复拍照红蓝错色问题。

### 新增 / Added
- 新建 GitHub 仓库 `deantyh/XIAOBAI` 与本地工程 `E:\XIAOBAI`，内容与 GitHub 保持一致。
- 建立版本管理规范：`VERSION`、`VERSIONING.md`、本 `CHANGELOG.md`，后续每次更新按规则递增版本号。
- 新增构建变体 `bread-compact-wifi-s3cam-240x320-dl`：
  - 固定 `CONFIG_LCD_ST7789_240X320=y`，屏幕参数与硬件一致。
  - 开启 `camera_hmirror=true`，摄像头画面方向与旧版固件一致。
- 恢复电池供电能力（官方 v2.6.0 从该板型移除了相关代码）：
  - 从 v2.5.2 移植 `power_manager.h`：ADC2 读取电量、GPIO3 检测充电状态。
  - 新增 Kconfig 选项 `CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT`（默认关闭，仅定制变体开启）。
  - 空闲 60 秒进入低功耗显示、36000 秒（10 小时）请求深度睡眠；外接供电时自动关闭休眠。
  - 实现 `GetBatteryLevel()`，使电量查询与 MCP `self.get_device_status` 能读到真实电量。
- 新增云端构建工作流 `.github/workflows/build-custom.yml`，仅编译本定制变体。

### 修复 / Fixed
- **修复拍照红蓝错色（本版本重点）**：确认硬件摄像头为 **OV5640**。其驱动在 `PIXFORMAT_RGB565` 模式下实际向传感器写入 `0x4300 = 0x61`（RGB565 但字节序为 BGR），导致 R/B 通道对调，拍照预览与上传给 AI 的图片红蓝颠倒。
  - 在 `Camera` 基类新增可选接口 `SetSwapRBChannels(bool)`，`Esp32Camera` 实现之。
  - 在 `Esp32Camera::Capture()` 中新增 BGR565→RGB565 位域重排：`((v & 0x001F) << 11) | (v & 0x07E0) | ((v >> 11) & 0x001F)`，作用对象为 `encode_buf_`，因此**预览画面与上传 JPEG 同时修正**。
  - 板级 `InitializeCamera()` 在 `CONFIG_BREAD_COMPACT_WIFI_CAM_CAMERA_FIXES` 开关下设置 `SetSwapBytes(false)` + `SetSwapRBChannels(true)`：保留原生字节序并仅重排 R/B 位域。
  - 注意：上一版仅改 `SetSwapBytes`（字节序）无法解决通道顺序问题，本次用位域重排从根本上修正。
- 修复拍照预览过小、不满屏：
  - 采集分辨率由官方 `FRAMESIZE_VGA`(640×480) 改为 `FRAMESIZE_QVGA`(320×240)，与屏幕比例匹配。
  - 预览对象由半屏改为全屏 `width_ × height_`，按屏幕 87.5% 等比缩放，接近铺满。
  - 显示层改动同样受 `CONFIG_BREAD_COMPACT_WIFI_CAM_CAMERA_FIXES` 保护。

### 修改 / Changed
- `main/Kconfig.projbuild`：新增 `CONFIG_BREAD_COMPACT_WIFI_CAM_POWER_MANAGEMENT` 与 `CONFIG_BREAD_COMPACT_WIFI_CAM_CAMERA_FIXES` 两个板级开关，均默认关闭，仅定制变体开启，不影响官方默认板型。
- `main/boards/bread-compact-wifi-s3cam/config.json`：新增定制变体及其 `sdkconfig_append`。
- `main/boards/bread-compact-wifi-s3cam/compact_wifi_board_s3cam.cc`：按开关接入电源管理、摄像头色彩修正、深度睡眠前拉低板载 LED 的 RTC GPIO 降低待机功耗。
- `main/boards/common/camera.h`、`esp32_camera.h`、`esp32_camera.cc`：新增 R/B 通道重排接口与实现。
- `main/display/lcd_display.cc`：预览图放大显示（受开关保护）。

### 说明 / Notes
- 基线：官方 tag `v2.6.0`（commit `4de00ae`），上游 `https://github.com/78/xiaozhi-esp32`。
- 编译要求：ESP-IDF `release/v6.1`；Windows 下需使用纯 ASCII 短路径。
- 屏幕：ST7789 SPI，240×320，SPI mode 0，RGB 顺序，IPS 反色开启。
- 未改动官方联网、语音、MCP、OTA 逻辑；未内置任何云端账号或激活信息。
