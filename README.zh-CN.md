# Audiometer 中文指南

把 Mac 的系统声音送进响度分析器，再用树莓派 Zero W 驱动独立触屏。Mac 上可以继续全屏使用 Logic，树莓派同时显示响度历史、频谱、峰值、相位和声像。

![雷达页模拟数据](docs/radar.png)

[English](README.md) · [操作说明](docs/controls.md) · [串口协议](docs/protocol.md)

## 先在 Mac 上预览

需要 Apple 芯片 Mac、Xcode 命令行工具和 Homebrew。以下命令从新目录开始。

```sh
git clone https://github.com/owen1820939655/audiometer.git
cd audiometer
brew install pkg-config sdl2 freetype ffmpeg
bash test.sh
open pi/ui0.png
```

预览使用模拟数据，无需连接树莓派。实机发送端要求 macOS 14.2 或更高版本。

## 连接硬件

断电接线。USB 转 TTL 模块的 USB 端连接 Mac，确认数据引脚使用 **3.3 V 逻辑电平**。树莓派独立供电。禁止接入 5 V 逻辑或传统 RS-232 电平。

| 模块 | 树莓派物理引脚 |
| --- | --- |
| GND | 6，地线 |
| TXD | 10，GPIO15，接收测量帧 |
| RXD | 8，GPIO14，回传重置指令 |
| VCC、CTS、RTS、DTR | 悬空 |

屏幕通过 mini-HDMI 接树莓派，触摸数据线接树莓派的 USB OTG 数据口。当前界面针对 1024 × 600 屏幕设计。

## 安装到树莓派

1. 在独立的 Raspberry Pi OS Lite 设备上启用 SSH，使用有 sudo 权限的普通用户。
2. 运行 `sudo raspi-config`，在串口设置中关闭串口登录控制台，开启 UART 硬件并重启。用 `ls -l /dev/serial0` 检查 GPIO 串口。参考设备为 Zero W，使用 ttyAMA0。
3. 回到 Mac 上的项目根目录，将下方账号和主机名换成自己的，然后执行。

```sh
export PI_HOST=pi@audiometer.local
bash Update.command
```

安装程序会检查文件、按需安装依赖、编译并自测，然后注册开机启动服务。升级前备份旧版。首次安装没有可回退的旧版。安装过程不重刷系统，也不修改 UART 映射。

## 启动 Mac 发送端

```sh
bash mac/build.sh
open mac/build
```

将 Audiometer.app 移到应用程序目录后打开。应用使用本地临时签名。首次启动会尝试注册登录项。点菜单栏图标，打开「选择 USB 串口 / Serial port」，选中转接器，退出并重新打开应用。按系统提示允许采集系统音频。以后同一设备重新接入时会重连。

Mac 本地进行 DSP，不把录音写入磁盘。串口帧含有矢量页所需的短波形片段，请连接可信设备。树莓派输入栏显示绿色和采样率后，点输入栏可检查接收和绘制帧率。目标为 60 fps，实际值取决于页面和负载。

## 使用与排查

- 底栏的 SYS 可调屏幕比例。先让雷达横竖直径相同，再微调文字宽度。
- RX 为零时检查 TX/RX 是否交叉、是否共地、串口是否被登录控制台占用。触摸无反应时在 Pi 上运行 `lsusb` 检查数据线。
- Mac 端执行 `bash mac/build.sh test` 可用虚拟串口测试 460 帧，不需要真实音频或串口。
- 保持 PI_HOST 已设置。执行 `bash Report.command` 获取日志，点屏幕右上角 Stereo 后执行 `bash Screenshot.command` 获取截图。如需恢复升级前的显示程序，执行 `bash Restore.command`。

本项目为独立 DIY 立体声仪表，参考 Clarity M 的操作布局。界面用代码绘制。左右柱显示采样峰值，True Peak 显示累计真峰值，频谱和单声道偏差为估算值。尚未做广播合规认证。
