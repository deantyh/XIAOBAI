# 固件发布 / Firmware Releases

本目录存放固件的本地副本，与 GitHub Release 保持一致。

## V0.2.8（当前版本 · 修复相册黑屏 + 恢复 BOOT 唤醒）

- 发布日期：2026-12-12
- 主要变更：**真凶定位并修复相册黑屏**——LVGL 9 图像缓存以 dsc 指针为 key，旧版每次翻页 free/malloc 新 data 却复用同一 dsc，缓存命中后指向已释放内存 → 黑/空（三条证据：红块能显示=显示链路 OK；状态栏「黑1%」=解码数据 OK；导出照片正常=拍照 OK）。本版改永久缓冲原地覆盖、dsc 永久绑定、退场不释放、移除红块诊断。同时恢复 BOOT 短按=唤醒/打断（V0.2.7 曾错误拦截），翻页改为长按=下一张、上一张用语音。绿灯/熄屏仍未恢复（需飞线，用户此前选择先不动硬件）。
- 固件文件：
  - `V0.2.8_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `f9ed27e14fff2d7000f9deec3d0c9017`）
  - `V0.2.8_bread-compact-wifi-s3cam-240x320-dl.zip`（3,958,334 字节，MD5 `c72a9e2d962630f703f9f08794bf1e3c`）
- GitHub Release：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.8>

## V0.2.7（BOOT 键翻页）

- 发布日期：2026-12-10
- 主要变更：修复「相册翻页/照片翻页完全没反应」。根因=这块板无触摸屏、无 LVGL 输入设备，屏幕上的按钮点了永不触发（V0.2.6 红块已证明显示链路完好）。本版复用唯一的物理 BOOT 键：相册打开时**短按=下一张/下一页、长按=上一张/上一页**，相册关闭时短按仍是唤醒/打断（零延迟）；关闭相册用语音。屏幕按钮文字改为按键提示。绿灯/熄屏未恢复（需飞线，用户选择先不动硬件）。
- 固件文件：
  - `V0.2.7_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `457868dfedfae88b43403fba08c3f0fa`）
  - `V0.2.7_bread-compact-wifi-s3cam-240x320-dl.zip`（3,958,506 字节，MD5 `46dddccbd05852ed559ff845909e6d6f`）
- GitHub Release：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.7>

## V0.2.6（诊断自检版）

- 发布日期：2026-12-10
- 主要变更：**诊断自检**——V0.2.5 解码全部成功（无失败计数）但缩略图/全屏仍黑，问题在「解码成功→显示」链路。本版：①第 0 格内置纯红测试图（不经过 SD/JPEG）用于二分定位显示 vs 解码；②状态栏显示解码黑率「黑M%」；③相册 dsc flags 与拍照预览对齐（=0）。**烧录后拍第 0 格与状态栏照片反馈即可定位**。
- 固件文件：
  - `V0.2.6_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `e2fe7c9c15b1c879432c10ee47bacf16`）
  - `V0.2.6_bread-compact-wifi-s3cam-240x320-dl.zip`（3,958,411 字节，MD5 `a506637b3acc10802180818ed30310f2`）
- GitHub Release：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.6>
- 云端构建：Actions run `48481750655`（commit `2cf0e9d`），success。

## V0.2.5（旧版）

- 发布日期：2026-12-09
- 主要变更：**修复「解码失败7」——缩略图/全屏照片不显示**。V0.2.4 实机（拍照 2560×1920 ✓、唤醒 ✓）相册状态栏显示「解码失败7」。根因：QSXGA 照片全尺寸解码为 RGB565 需 ≈9.4MB，8MB PSRAM 装不下。改用 esp_new_jpeg 内置 scale 级（8 倍数目标、最大 1/8）：缩略图按宽 320 解码（≈150KB），全屏按宽 640 解码（≈600KB）。
- 保留：V0.2.4 全部（QSXGA 拍照 / SD 20MHz+降级 / 唤醒阈值 10 / SIMD 对齐 / 全黑检测 / 失败计数）。
- 固件文件：
  - `V0.2.5_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `24c89c0a78a2759ce11e717e583a6811`）
  - `V0.2.5_bread-compact-wifi-s3cam-240x320-dl.zip`（3,958,058 字节，MD5 `d587e7838a9fc6db6a851b5cf3f91406`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.5`；含 SdPhotoStore/PhotoAlbum/self.album.*/QSXGA 拍照路径/缩放解码（scaling decode）；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.5>
- 云端构建：Actions run `48336300616`（commit `b1b3f69`），success。
- 需实机验证：①相册缩略图全部显示、无「解码失败N」；②全屏显示且顶部「第N张/共M张」对应；③若仍有失败计数请截图反馈。

## V0.2.4（旧版）

- 发布日期：2026-12-09
- 主要变更（四项实机反馈一次解决）：
  1. **照片按最大分辨率存储**：新增 `CaptureHighResJpeg()`——拍照存卡时摄像头临时重初始化为 JPEG 模式 + **OV5640 QSXGA（2592×1944，5MP）**，sensor 直出 JPEG 存卡后恢复预览管线。旧版照片是从 320×240 预览帧再编码的（分辨率太小）。拍照到存卡约 3–5 秒属预期。
  2. **SD 写卡提速**：挂载先试 20MHz（BLK 干扰源已拔线移除），失败自动降级 400kHz 兜底。
  3. **唤醒灵敏度补偿**：`CONFIG_CUSTOM_WAKE_WORD_THRESHOLD` 20 → 10（`-dl` 变体注入），补偿 V0.1.1 mn5q8 相对 mn6 的准确率下降；代价是误唤醒概率略升，频繁误唤醒可回调 15。
  4. **缩略图黑/空修复**：esp_new_jpeg SIMD 16 字节对齐（解码输入/输出缓冲 + 存卡 JPEG 共三处）；全黑解码检测；失败时状态栏显示「相册 共N张 解码失败M」。
- 保留：SD 挂载错误透出（V0.2.2）、打开相册自动重试挂载、SDMMC 1-bit（39/38/40）、扬声器 14/48、mn5q8 唤醒词、反色修复、关闭 OTA。
- 固件文件：
  - `V0.2.4_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `a03b68ae75d1c5ce46dd379c3a2b2179`）
  - `V0.2.4_bread-compact-wifi-s3cam-240x320-dl.zip`（3,957,515 字节，MD5 `03d7c9c59b835c37e468e396a916bd54`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.4`；含 SdPhotoStore/PhotoAlbum/self.album.*/QSXGA 拍照路径（high-res capture 字符串）/「解码失败」状态栏文案；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.4>
- 云端构建：Actions run `48325257401`（commit `d8db111`），success（首轮 DecodedImageLooksBlack 作用域错误，修正后通过）。
- 需实机验证：①「拍一张照」导出应为 2592×1944；②「打开相册」缩略图显示（失败会显示解码失败计数）；③「你好小白」更灵敏、留意误唤醒；④存卡速度（若 >8 秒说明落在 400kHz 档）。

## V0.2.3（旧版）

- 发布日期：2026-12-09
- 主要变更：针对 V0.2.2 实机反馈的修复尝试——①SD 挂载时钟 20MHz → **400kHz**（`SDMMC_FREQ_PROBING`），解决 20MHz 下 CSD/SCR 读取报 `ESP_ERR_INVALID_RESPONSE` 的信号完整性问题；②**彩灯驱动彻底移除**（`GetLed()` 返回 `NoLed`），消除 RMT 在音频启动后抢占 GPIO48 杀死 BCLK 的隐患。
- 保留：SD 诊断错误透出（V0.2.2）、打开相册自动重试挂载、SDMMC 1-bit（39/38/40）、扬声器 14/48（需用户移线）、mn5q8 唤醒词、反色修复、关闭 OTA。
- 固件文件：
  - `V0.2.3_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `536977506fd6b0c2c3fdfe15dc6d3822`）
  - `V0.2.3_bread-compact-wifi-s3cam-240x320-dl.zip`（3,956,400 字节，MD5 `e5380dd463519c723875216640e67a8e`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.3`；含 SdPhotoStore/PhotoAlbum/self.album.*/jpeg 解码；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.3>
- 云端构建：Actions run `48306671366`（commit `077323a`），success。
- 需实机验证：移线后喇叭恢复发声（仍无声则互换 14/48 两线）；语音「打开相册」看 SD 是否挂载成功、报什么错误码。

## V0.2.2（旧版）

- 发布日期：2026-12-09
- 主要变更：**SD 挂载失败可诊断**——V0.2.1 实机 SD 仍挂载失败但用户无串口看日志。`SdPhotoStore` 记录挂载错误码与名称；打开相册自动重试挂载（开机后插卡可识别）；相册界面显示具体错误；`self.album.open` 返回 `sd`/`error` 字段让语音直接播报原因。
- 诊断判定：`ESP_ERR_NOT_FOUND` 类 → 卡未识别（检查插卡到位 / 卡座引脚）；`ESP_ERR_INVALID_STATE`/`ESP_FAIL` 类 → 卡能通信但挂载失败 → **卡不是 FAT32**。
- 固件文件：
  - `V0.2.2_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `6ee79fbf5660f1d6a69e3a1d68668f89`）
  - `V0.2.2_bread-compact-wifi-s3cam-240x320-dl.zip`（3,969,612 字节，MD5 `f8cabb956ddc6b8ee077cafbf5713d4c`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.2`；含 SdPhotoStore/PhotoAlbum/self.album.*/jpeg 解码；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.2>
- 云端构建：Actions run `48300222933`（commit `c15666e`），success。
- 需实机验证：改线（扬声器 39→14、40→48）后喇叭恢复发声；烧录本版后语音「打开相册」报出 SD 具体错误码。

## V0.2.1（旧版）

- 发布日期：2026-12-09
- 主要变更：SD 卡激活——板型确认为 **GOOJUU（果云）ESP32-S3-CAM V1.6**，板载 TF 卡座硬连线 SDMMC 1-bit（CLK=39/CMD=38/D0=40，多来源交叉验证），固件从 SDSPI 共享总线切换到原生 SDMMC 1-bit。
- **配套改线（用户执行，烧录前完成）**：扬声器 DOUT 39→**14**、BCLK 40→**48**（牺牲 WS2812 彩灯）；背光 BLK 留 38 与 SD_CMD 共享（SD 挂载后背光固定最亮，挂载失败则亮度调节正常）；电量检测/串口烧录保留。
- SD 卡须 **FAT32**（exFAT 无法挂载）。
- 保留：V0.2.0 全部功能（拍照存卡/相册/语音调取）、mn5q8「你好小白」、反色修复、12 表情、关闭 OTA。
- 固件文件：
  - `V0.2.1_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `cd474f100dbb1c7d76522662809dff1b`）
  - `V0.2.1_bread-compact-wifi-s3cam-240x320-dl.zip`（3,969,493 字节，MD5 `595d8cfc57f5a650b6b8c4ceb466fc24`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.1`；含 SdPhotoStore/PhotoAlbum/self.album.*/jpeg 解码；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.1>
- 云端构建：Actions run `48269590471`（commit `aad4c36`），success（一次通过）。
- 需实机验证：改线+烧录后语音打开相册列出卡内照片、拍照存卡、语音翻页、扬声器发声正常。

## V0.2.0（旧版）

- 发布日期：2026-12-09
- 主要变更：**SD 卡照片存储 + 屏幕相册 + 语音调取**（三阶段第二阶段）。拍照自动存卡（`/sdcard/DCIM/IMG_时间戳.jpg`，与 AI 上传同一份白平衡数据）；LVGL 相册完整版（3×3 缩略图网格 + 翻页 + 点选全屏 + 上一张/下一张/关闭）；MCP 语音工具 `self.album.open/show_latest/next/prev/close`。
- 技术要点：SD 走 SDSPI 与 LCD 共享 SPI3 总线（屏 40MHz/SD 20MHz 按设备切换）；JPEG 解码用 esp_new_jpeg（已有依赖）；解码在显示锁外，UI 不冻结；FATFS 长文件名（`CONFIG_FATFS_LFN_HEAP=y`）。
- **TF 卡座引脚待确认**：`SD_CARD_MISO_PIN`/`SD_CARD_CS_PIN` 当前为 `GPIO_NUM_NC` → 本版可直接烧录，相册显示「未检测到SD卡」，其余功能正常；确认板载卡座接线后填入两个宏重新构建即激活。GPIO3 被充电检测占用不可用。
- 保留：V0.1.1 mn5q8「你好小白」唤醒词、V0.1.0 关上传优化、V0.0.9 反色修复、12 张小白表情、关闭自动 OTA。
- 固件文件：
  - `V0.2.0_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `3faccdef8a724d22eaa18e5556d6f865`）
  - `V0.2.0_bread-compact-wifi-s3cam-240x320-dl.zip`（3,963,822 字节，MD5 `fb46326b12db1c8c6201cd004acd66e8`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.2.0`；含 SdPhotoStore/PhotoAlbum/self.album.*/jpeg 解码；含 mn5q8。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.2.0>
- 云端构建：Actions run `48264579496`（commit `d1d566e`），success。共 4 次构建：3 轮编译错误修复（esp_driver_sdspi/sdmmc 组件依赖、IDF6 API：`driver/sdspi_host.h`、`esp_vfs_fat_mount_config_t`、`lv_event_get_target` 显式转型、ToolCallback lambda 签名、`lvgl_port_lock` 直接调用）。
- 需实机验证：无卡状态拍照正常、语音打开相册显示「未检测到SD卡」不崩溃；引脚确认插卡后自动存卡/相册/语音翻页。

## V0.1.1（旧版）

- 发布日期：2026-12-09
- 主要变更：「你好小白」最后一次软件手段——MultiNet 中文模型由 `mn6_cn`（3.68MB）换成更小的 `mn5q8_cn`（2.20MB），省约 1.48MB flash，运行时内存与算力开销同步下降。已核实 esp-sr 2.4.7（工程锁定版）含该模型与 Kconfig 符号（`SR_MN_CN_MULTINET5_RECOGNITION_QUANT8`）、S3 预编译库含 `multinet5_quantized8` 算子；固件按模型名通用加载，无需改 C++。
- 保留：V0.1.0 关闭唤醒词音频上传（`CONFIG_SEND_WAKE_WORD_DATA=n` + 编码任务短路）、V0.0.9 反色修复（NO_IPS）、12 张小白表情、关闭自动 OTA。
- 已知取舍：mn5q8 为量化 mn5 代模型，识别准确率理论略低于 mn6，唤醒灵敏度可能有轻微变化，需实机验证。
- 固件文件：
  - `V0.1.1_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（11,734,892 字节，MD5 `89e4adca1f33018708051da5cb41dc51`）
  - `V0.1.1_bread-compact-wifi-s3cam-240x320-dl.zip`（3,892,701 字节，MD5 `b5d413a6f7b3eba52321a4df6f489b5f`；内含 merged-binary.bin，与 `_merged.bin` 字节一致）
- 内部版本号核验：二进制内 `0.1.1`（偏移 0x20030）；含 `mn5q8`，**不含** `mn6_cn`；含 `ni hao xiao bai` 唤醒词。
- 体积对比：比 V0.1.0 缩小 1,499,840 字节（13,234,732 → 11,734,892）。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.1.1>
- 云端构建：Actions run `48254426387`（commit `646fbc17`），success。workflow 使用 `--wake-word custom5 --disable-ota-upgrade`。
- 判定标准：本版若联网后仍重启 → 软件层面再无优化空间，基本锁定供电 brownout（改善：更粗短电源线、5V/2A 以上电源、电源入口加 470µF 以上电容），建议退回 V0.0.9 WakeNet 配置推进 V0.2.0 SD 卡功能。

## V0.1.0（旧版）

- 发布日期：2026-12-09
- 主要变更：恢复「你好小白」自定义唤醒词（MultiNet `mn6_cn`），同时关闭唤醒词音频上传（`CONFIG_SEND_WAKE_WORD_DATA=n` + 编码任务编译期短路），消除编码任务栈（28KB PSRAM）、Opus 编码器与 32KB 缓存开销，缓解 V0.0.6/0.7 的联网重启。**实机反馈：联网仍重启**，触发 V0.1.1 换小模型。
- 保留：V0.0.9 反色修复（NO_IPS）、12 张小白表情、关闭自动 OTA。
- 固件文件：
  - `V0.1.0_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（13,234,732 字节，MD5 `c34a31e446aaafa9142d2a42701b5b2a`）
  - `V0.1.0_bread-compact-wifi-s3cam-240x320-dl.zip`（5,460,592 字节，MD5 `9a9678ea60344250561de633a1afa344`；内含 merged-binary.bin）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.1.0>
- 云端构建：Actions run 见 Release 说明（commit 见 tag）。

## V0.0.9（旧版）

- 发布日期：2026-12-09
- 主要变更：修复从 V0.0.1 起就存在的**屏幕整体反色**（历史遗留）。把 LCD 变体由 IPS（`DISPLAY_INVERT_COLOR=true`）切到项目现成的 `CONFIG_LCD_ST7789_240X320_NO_IPS`（`false`），两变体除该标志外其余 11 项显示参数完全一致，属严格单变量修复。
- 修复的现象：深浅色主题背景黑白颠倒、白色机器人表情显示为「黑色小人」、拍照预览颜色失真——三者同源，均为面板寄存器级整体取反。
- 保留：唤醒词 WakeNet「你好小智」（V0.0.8 的稳定配置）、12 张小白表情、关闭自动 OTA。
- 固件文件：
  - `V0.0.9_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,821,827 字节，MD5 `a544c4cee48ff0f200f55a4701263a9c`）——云端 Actions 产物
  - `V0.0.9_bread-compact-wifi-s3cam-240x320-dl.zip`（2,697,738 字节，MD5 `9e639d6fc2634864a79a3c2d1bc1a657`；内含 merged-binary.bin）
    - 注：该 zip 因云端 artifact 下载重定向多次超时，由已核验的 merged 固件本地等价打包，内含文件与 `_merged.bin` 字节完全一致；非 Actions 直接下载原件。
- 内部版本号核验：二进制内 `0.0.9`（偏移 0x20030）；含 `wn9_nihaoxiaozhi_tts`，不含自定义命令词。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.9>
- 云端构建：Actions run `48241644587`（commit `74d27fd5`），success。workflow 保持 `--wake-word nihaoxiaozhi --disable-ota-upgrade`。
- 需实机验证：主题深浅色背景正常、表情恢复深蓝底白色机器人、拍照预览颜色正常、仍不重启。

## V0.0.8（旧版 · 诊断版）

- 发布日期：2026-12-09
- 主要变更：唤醒词退回 V0.0.5 的 WakeNet「你好小智」（`wn9_nihaoxiaozhi_tts`），用于验证 V0.0.6/0.7「联网后一直重启」是否由 MultiNet 自定义唤醒词大模型引起。相对 V0.0.7 **只改唤醒词一项**，表情与关闭自动 OTA 保持不变。
- 固件文件：
  - `V0.0.8_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,821,827 字节，MD5 `797a0a9406a256585179fdddfa0f69ec`）
  - `V0.0.8_bread-compact-wifi-s3cam-240x320-dl.zip`（2,697,744 字节，MD5 `4639d0fe77fc2e614f6c8c9aebfa14aa`；内含 merged-binary.bin）
- 内部版本号核验：二进制内 `0.0.8`（偏移 0x20030）；含 `wn9_nihaoxiaozhi_tts`，**不含** `ni hao xiao bai` 自定义命令；体积由 V0.0.7 的 13.23 MB 缩回 9.82 MB。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.8>
- 云端构建：Actions run `48237189795`（commit `37a81305`），success。workflow 使用 `--wake-word nihaoxiaozhi --disable-ota-upgrade`。
- 预期结果：联网后不再重启 → 确认 MultiNet 是根因，后续在保留「你好小白」前提下优化内存/供电；若仍重启 → 排除唤醒词，转向表情或供电方向，需串口日志。

## V0.0.7（旧版 · 诊断版）

- 发布日期：2026-12-09
- 主要变更：关闭固件自动 OTA 升级，用于验证 V0.0.6 实机「联网后一直重启」是否由 OTA 升级/reboot 循环引起。保留唤醒词「你好小白」与 12 张小白表情；仍查询 OTA 端点以获取 MQTT/WebSocket/激活配置，仅跳过固件的下载与刷写。
- 固件文件：
  - `V0.0.7_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（13,234,732 字节，MD5 `b8276ee7ff1794ac479717e4c4236d93`）
  - `V0.0.7_bread-compact-wifi-s3cam-240x320-dl.zip`（5,461,918 字节，MD5 `093c323ea4704c71a710b95e4b815a2f`；内含 merged-binary.bin）
- 内部版本号核验：二进制内 `0.0.7`（偏移 0x20030），不含 `2.6.0`/`0.0.6`。
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.7>
- 云端构建：Actions run `48227545572`（commit `e41da47`），success。workflow 使用 `--disable-ota-upgrade`。
- 预期结果：烧录本版联网后不再重启 → 确认根因为 OTA；若仍重启 → 转向供电/PSRAM/Multinet 资源方向排查，需抓串口日志。

## V0.0.6（旧版 · 实机存在联网重启问题，诊断中）

> 更正说明：V0.0.6 固件实际内部版本号为 `2.6.0`（非 `0.0.6`），来自首次构建时 `PROJECT_VER` 未同步。此前"已修正并重新构建"的说法未落实到交付产物——两次构建产物字节完全相同（MD5 `0c3612d2...`）。V0.0.7 已彻底修正版本链路并核验内部版本为 `0.0.7`。

- 发布日期：2026-12-09
- 主要变更：唤醒词改为「你好小白」（Multinet 自定义命令词，离线识别）；新增小白专属 12 张交互表情，覆盖待机/唤醒/聆听/思考/开心/困倦/告警等状态；消除开机表情双报错。
- 固件文件：
  - `V0.0.6_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（13,234,732 字节，MD5 `0c3612d2c949e3f140b970ecde51d6ad`）
  - `V0.0.6_bread-compact-wifi-s3cam-240x320-dl.zip`（5,461,848 字节，MD5 `335ccd48d9676f847f28454a763f08cb`；内含 merged-binary.bin）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.6>
- 云端构建：Actions run `48223042699`（commit `3de9cb0`），success。注：该次构建因 `PROJECT_VER` 未同步，包内固件命名为 `v2.6.0`，内容即本版；已修正 `PROJECT_VER=0.0.6` 并重新构建以规范命名。

## V0.0.5（旧版）

- 发布日期：2026-11-27
- 主要变更：修复 V0.0.4 固定白平衡校正幅度不足的问题。改用灰度世界自动白平衡，每帧采样统计 U/V 均值并自动拉回中性 128（限幅 ±80），不依赖手工标定常量；串口日志打印原始 U/V 与校正量。
- 固件文件：
  - `V0.0.5_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,651,265 字节，MD5 `9d3a0da68b08f4807a8331699764af8a`）
  - `V0.0.5_bread-compact-wifi-s3cam-240x320-dl.zip`（2,520,362 字节，MD5 `493a09ef0bd2bed5711bbe59c026a8c8`）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.5>
- 云端构建：Actions run `45939528213`（commit `faf8e62`），success。

## V0.0.4（旧版）

- 发布日期：2026-11-26
- 主要变更：修复 V0.0.3 拍照画面整体偏青蓝、红通道不足的问题。白纸测试确认屏幕显示正常，偏色来自 OV5640 输出；在 YUV 域做白平衡校正（U−36、V+41），预览与 AI 上传使用同一份校正后数据。
- 固件文件：
  - `V0.0.4_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,651,265 字节，MD5 `24be2b9aeeeb8be8c7aad6d9594cc548`）
  - `V0.0.4_bread-compact-wifi-s3cam-240x320-dl.zip`（2,518,799 字节，MD5 `443f20db718d143762e6ba814fe6d327`）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.4>
- 云端构建：Actions run `45836175826`（commit `f021425`），success。

## V0.0.3（旧版）

- 发布日期：2026-11-26
- 主要变更：修复 V0.0.2 拍照出现彩虹/等高线状伪彩的问题。OV5640 实际输出 YUYV（YUV422），V0.0.3 改为原生 YUV422 输入，预览显式转换为 RGB565，AI 上传直接编码原生 YUYV。
- 固件文件：
  - `V0.0.3_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,651,265 字节，MD5 `997d913c36e1d96393ceb5c0f1fc23a1`）
  - `V0.0.3_bread-compact-wifi-s3cam-240x320-dl.zip`（2,518,647 字节，MD5 `bb38105fd410effa0724b464ce24e046`）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.3>
- 云端构建：Actions run `45791755160`（commit `4b544b4`），success。

## V0.0.2（旧版）

- 发布日期：2026-11-26
- 主要变更：修复 V0.0.1 拍照仍红蓝的问题。V0.0.1 的代码与说明不一致，实际多开了一次字节交换；V0.0.2 改为「关闭字节交换 + 只做 R/B 位域重排」，一次修正预览与上传 JPEG，预览图同时居中铺满。
- 固件文件：
  - `V0.0.2_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,651,265 字节，MD5 `d5574ec416628b6eadc77d0a5dfc15b6`）
  - `V0.0.2_bread-compact-wifi-s3cam-240x320-dl.zip`（2,518,425 字节，MD5 `4abeb437c5933625d8ade763f1a46638`）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.2>
- 云端构建：Actions run `45785675949`（commit `ab57cd7`），success。

## V0.0.1（旧版，有问题，勿烧录）

- 发布日期：2026-11-26
- 主要变更：首个版本，尝试修复 OV5640 拍照红蓝错色（基于「BGR565」错误假设），预览与 AI 上传同时处理。
- 固件文件：
  - `V0.0.1_bread-compact-wifi-s3cam-240x320-dl_merged.bin`（9,651,265 字节，MD5 `58fcc0fae9c0c9e9c8f4bc50c250f36b`）
  - `V0.0.1_bread-compact-wifi-s3cam-240x320-dl.zip`（2,518,354 字节，MD5 `f6de60a83be2ff539bb1c5650c90df12`）
- GitHub Release 下载：<https://github.com/deantyh/XIAOBAI/releases/tag/V0.0.1>

## 说明

- 本地文件与 GitHub Release 资产一一对应，MD5 一致。
- 合并固件 `*_merged.bin` 烧录到 `0x0`；ZIP 为完整发布包。
- 后续版本按 `VERSIONING.md` 规则递增，并在此目录与 GitHub 同步更新。
