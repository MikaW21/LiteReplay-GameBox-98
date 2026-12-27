# Win98 Edition 1.7 音效

1.7 的开机音使用 LiteReplay 原创的 D 大调加九和弦。电钢琴音色从低音展开，两侧的短钟音逐渐衰减。时长为 2.40 秒，音频格式为双声道 22,050 Hz、16 位 PCM。控制面板中的「播放启动动画和音效」控制这段声音。动画播放期间可单击画面或按 Esc 跳过。[合成源码](../scripts/make-startup-sound.py)

1.7 将开机音写入本版便携包的 `assets/startup.wav`。如需重建，请在本版源码目录运行 `python scripts/make-startup-sound.py`。

## 游戏状态提示音

以下四个 WAV 改编自 Kenney 发布的 *Interface Sounds 1.0*。发行包选取原版 OGG，降低增益 8 dB，转换为单声道 22,050 Hz、16 位 PCM，供 WinMM 直接播放。素材作者标明 CC0 1.0 许可。[Kenney 素材页面](https://kenney.nl/assets/interface-sounds) · [作者上传的原始包](https://opengameart.org/content/interface-sounds) · [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)

| 事件 | 原始文件 | 便携包内的文件 | 时长 |
| --- | --- | --- | --- |
| 检测到游戏、手动指定游戏 | `Audio/open_002.ogg` | `assets/event-detected.wav` | 314 ms |
| 切换录制配置 | `Audio/switch_001.ogg` | `assets/event-profile.wav` | 615 ms |
| 回放写入完成 | `Audio/confirmation_001.ogg` | `assets/event-saved.wav` | 290 ms |
| 磁盘空间不足、会话记录失败 | `Audio/error_004.ogg` | `assets/event-warning.wav` | 104 ms |

一般状态（如结束会话）沿用 LiteReplay 自制的双音提示 `assets/gamebox-event.wav`。控制面板里的「播放游戏状态提示音」统一控制上述事件音。相同游戏连续重复的同一条提示会合并。

原始压缩包 `kenney_interfaceSounds.zip` 的 SHA-256 为 `f2193d072726d6758a5f7871b2dcc54dcce0d5c35c6f0a62f92549b327c81232`。[随包保存的作者许可证](../bin/windows-x64/assets/KENNEY-INTERFACE-SOUNDS-LICENSE.txt)
