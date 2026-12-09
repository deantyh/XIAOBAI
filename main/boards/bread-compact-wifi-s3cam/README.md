硬件基于基于ESP32S3CAM开发板，代码基于bread-compact-wifi-lcd修改
使用的摄像头是OV2640
注意因为摄像头占用IO较多，所以占用了ESP32S3的USB 19 20两个引脚
连线方式参考config.h文件中对引脚的定义

 
# 编译配置命令

**配置编译目标为 ESP32S3：**

```bash
idf.py set-target esp32s3
```

**打开 menuconfig：**

```bash
idf.py menuconfig
```

**选择板子：**

```bash
Xiaozhi Assistant -> Board Type ->面包板新版接线（WiFi）+ LCD + Camera
```

**编译烧入：**

```bash
idf.py build flash
```

# 唤醒词与表情（V0.0.6 起）

**唤醒词**：
- **V0.1.0 起**：恢复 Multinet 自定义命令词「你好小白」（拼音 `ni hao xiao bai`），离线识别。同时通过 `CONFIG_SEND_WAKE_WORD_DATA=n` 关闭唤醒词音频上传（省下编码任务栈与 Opus 编码器内存），缓解 V0.0.6/0.7 出现的联网重启问题。
- **V0.0.8 / V0.0.9（诊断期）**：临时退回 WakeNet「你好小智」用于定位重启根因（已确认为 MultiNet 资源压力）。
- V0.0.6 / V0.0.7：Multinet「你好小白」初版，存在联网重启问题（根因：MultiNet 大模型 + 唤醒词上传内存叠加）。

如需调整灵敏度，在 menuconfig 中修改：

```bash
Xiaozhi Assistant -> Wake Word -> Custom Wake Word Threshold (%)
```

数值越小越灵敏（1–99，默认 20）；过于灵敏导致误唤醒时调小数值。

**表情**：小白专属图片集位于 `main/assets/xiaobai-emoji/`，按 emotion 名命名，随固件资源分区打包。交互状态映射：

| 状态 | 表情 |
|---|---|
| 待机 / 退出休眠 | `neutral` |
| 唤醒瞬间 | `surprised` |
| 连接中 | `thinking` |
| 聆听中 | `listening` |
| 休眠 | `sleepy` |
| 网络/电量告警 | `warning` |
| 说话中 | 保留服务器下发的表情（如 `happy` / `sad`） |

服务器下发的表情若图片包中没有对应项，会自动回落到字体图标显示。

# 屏幕显示极性（V0.0.9 修复）

本板 240×320 ST7789 使用 `CONFIG_LCD_ST7789_240X320_NO_IPS`（Non-IPS）变体，即 `DISPLAY_INVERT_COLOR=false`。

V0.0.1–V0.0.8 一直误用 IPS 变体（`invert=true`），导致面板对所有像素整体取反：深浅色主题背景黑白颠倒、白色机器人表情显示为黑色、拍照预览颜色失真。该标志是面板寄存器级，作用于 UI/图片/摄像头预览全部路径。若更换屏幕后再次出现整体反色，只需在 `config.json` 的 `sdkconfig_append` 中于 `CONFIG_LCD_ST7789_240X320` / `..._NO_IPS` 之间切换，不要改 `config.h` 的板级定义。