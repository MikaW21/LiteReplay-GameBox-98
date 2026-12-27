# LiteReplay GameBox 98

LiteReplay GameBox 98（Win98 Edition）是 Yuzi_Lj 制作的 Windows x64 游戏回放工具。按快捷键保存刚才的游戏画面，在素材库中找到录像，直接选取片段并剪辑导出。可以使用紧凑播放器，也可以切换到带开始菜单和任务栏的复古桌面。

**[下载 2.3.26 完整 ZIP](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/download/v2.3.26/LiteReplay-Win98-Edition-2.3.26.zip)** · [更新说明和校验值](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.26) · [使用说明](versions/LiteReplay-Win98-Edition-2.3.26/README.md) · [全部版本](https://github.com/MikaW21/LiteReplay-GameBox-98/releases)

## 开始使用

1. 从 Windows 系统托盘退出正在运行的 LiteReplay。
2. 下载上方的单个版本 ZIP，完整解压，保留随附的 DLL、素材和工具文件夹。
3. 打开解压后的版本文件夹，运行 `bin\windows-x64\LiteReplay-Win98.exe`。

Win98 指界面风格，程序面向现代 64 位 Windows。Win98 Edition 从 LiteReplay Retro Edition 派生，在本仓库独立维护。部分版本的「关于」窗口会打开 LiteReplay 原版仓库，下载 Win98 版请使用本页的链接。

**English** · Download and extract the [Windows x64 ZIP](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/download/v2.3.26/LiteReplay-Win98-Edition-2.3.26.zip). Exit any running copy from the system tray, then start `bin\windows-x64\LiteReplay-Win98.exe` inside the extracted folder.

## 2.3.26 更新

主播放器、独立预览、素材库和剪辑页按视频时间戳同步音画。连续拖动进度条时以最后一次定位为准，暂停后恢复播放也会重新对齐。原始录像和导出方式保持不变。

## 在剪辑页选择素材

在 2.3.25 中打开「剪辑」→「素材库」，按文件名、目录或日期搜索 MP4、MKV 和 MOV 录像。双击即可添加一段。按住 Ctrl 或 Shift 多选，再点「加入工程」，所选片段会按列表顺序追加到时间轴。点「撤销」即可撤回本次添加。

![2.3.25 剪辑页右侧的素材库和下方的多片段时间轴](versions/LiteReplay-Win98-Edition-2.3.25/docs/editor-library.png)

## 录制和回放

- **回放与录屏**　保存最近一段画面，或从按下录屏键时开始记录。可分别选择系统声音和麦克风，按游戏应用录制配置。
- **媒体管理**　按游戏和日期查找素材，跳转到录屏标记，查看游戏会话和磁盘占用。
- **播放与剪辑**　悬停查看对应画面，缩放时间轴，拖动手柄裁剪片段，预览后导出。
- **音频与性能**　调节应用音量，比较两套均衡器设置，查看 CPU、GPU、内存和帧率等指标。

## 历史版本

点击版本范围可下载该批次中任一版本的完整 ZIP。每份均包含运行文件、源码、测试代码和说明。[浏览各版本目录](versions)

| 下载范围 | 主要变化 | 对应目录 |
| --- | --- | --- |
| [2.3.26](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.26) | 修正预览音画同步、画面闪烁和连续拖动定位 | [2.3.26](versions/LiteReplay-Win98-Edition-2.3.26) |
| [2.3.21 至 2.3.25](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.25) | 剪辑素材库、悬停预览、播放偏好 | [2.3.25](versions/LiteReplay-Win98-Edition-2.3.25) |
| [2.3.16 至 2.3.20](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.20) | 快捷操作、原位剪辑、时间轴缩略图和音频峰值 | [2.3.20](versions/LiteReplay-Win98-Edition-2.3.20) |
| [2.3.11 至 2.3.15](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.15) | 可折叠的十段均衡器和播放控件 | [2.3.15](versions/LiteReplay-Win98-Edition-2.3.15) |
| [2.3.6 至 2.3.10](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.10) | 翻盖式侧栏和回放参数分组 | [2.3.10](versions/LiteReplay-Win98-Edition-2.3.10) |
| [2.3.1 至 2.3.5](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.5) | 紧凑播放器、均衡器曲线和滑杆定位 | [2.3.5](versions/LiteReplay-Win98-Edition-2.3.5) |
| [1.9 至 2.3](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v2.3.0) | 异常录屏恢复、独立播放器和兼容采集 | [2.3](versions/LiteReplay-Win98-Edition-2.3) |
| [1.7 至 1.8](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v1.8.0) | CRT 效果、直接录屏、自动开启回放 | [1.8](versions/LiteReplay-Win98-Edition-1.8) |

<details>
<summary>早期版本与复古桌面截图（1.0 至 1.6）</summary>

| 版本目录 | 主要变化 |
| --- | --- |
| [1.6](versions/LiteReplay-Win98-Edition-1.6) | 游戏会话、按游戏归档和磁盘管理 · [发布页](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v1.6.0) |
| [1.5](versions/LiteReplay-Win98-Edition-1.5) | 桌面、窗口、任务栏和媒体库右键菜单 |
| [1.4](versions/LiteReplay-Win98-Edition-1.4) | 关于窗口和托盘图标 · [发布页](https://github.com/MikaW21/LiteReplay-GameBox-98/releases/tag/v1.4.0) |
| [1.3](versions/LiteReplay-Win98-Edition-1.3) | 云天启动动画、启动音效、窄任务栏图标和悬停提示 |
| [1.2](versions/LiteReplay-Win98-Edition-1.2) | 媒体库、剪辑工作区和可关闭的启动动画 |
| [1.1](versions/LiteReplay-Win98-Edition-1.1) | 首轮界面改版 |
| [1.0](versions/LiteReplay-Win98-Edition) | 早期工作目录，包含后来写入的界面预览 |

![早期版本的复古桌面](screenshots/desktop.png)

| 媒体资源管理器 | 视频剪辑 |
| --- | --- |
| ![媒体资源管理器](screenshots/media-library.png) | ![视频剪辑](screenshots/video-editor.png) |
| **性能监视器** | **控制面板** |
| ![性能监视器](screenshots/performance-monitor.png) | ![控制面板](screenshots/control-panel.png) |
| **即时回放与音频设备** | **保存、快捷键与编码设置** |
| ![即时回放与音频设备](screenshots/instant-replay.png) | ![保存、快捷键与编码设置](screenshots/replay-controls.png) |
| **关于窗口** | |
| ![关于 LiteReplay](screenshots/about.png) | |

</details>

## 源码和许可

[LiteReplay 许可证](LICENSE) · [第三方组件说明](versions/LiteReplay-Win98-Edition-2.3.26/THIRD_PARTY.md) · [FFmpeg、AMF 和 NV Codec Headers 源码归档](https://github.com/MikaW21/LiteReplay/tree/e7acdc6210d63f0ea6eaed0d67b297fc5cb0b7a9/third_party_sources) · [作者 Yuzi_Lj / MikaW21](https://github.com/MikaW21)
