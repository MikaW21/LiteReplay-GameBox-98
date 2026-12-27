## 2.3.26 预览音画同步与闪烁修复

- 主播放器、独立预览、素材库和剪辑页共用修正后的视频输出。播放带音轨的录像时，按视频帧时间戳对齐 Windows 播放时钟。无音轨视频沿用系统计时。
- 播放时保留上一帧直到新画面就绪，重绘只填充画面外的边框。负载高时可跳过已过期的预览帧，避免画面越播越慢。
- 连续拖动剪辑进度条时，以最后一次定位为准。暂停后继续播放时会重新对齐位置。
- 本次修复仅作用于预览。原始录像、录制参数、剪辑工程格式和导出方式保持不变。

## 2.3.25 剪辑页直接选素材

- 在剪辑工具栏点「素材库」，右侧会列出已入库的 MP4、MKV 和 MOV 视频，最新的排在前面。可按文件名、目录或日期搜索，点「刷新」可读取刚加入素材库的录像。缩略图在后台加载。
- 双击一条视频即可加入工程。按住 Ctrl 或 Shift 多选，再点「加入工程」，所选视频会按列表顺序追加到时间轴末尾。可以重复加入同一段，点「撤销」可撤回本次添加。
- 搜索后按 Enter 可直接加入首条结果，也可以按 ↓ 进入列表再选择。按 Esc 或点「返回」收起素材库。遇到丢失的文件时会保留选择并提示，不会改动工程。
- 「导入视频」依然可以从文件夹选择库外文件。

## 2.3.24 悬停看帧与复古播放器外观

- 视频载入后，将鼠标移到主进度条或剪辑预览进度条，上方会显示对应的画面与时间码。移出或按下鼠标即收起。悬停不会改变播放进度、音量或剪辑内容。
- 悬停剪辑时间轴可跨片段预览。浮窗下方标明片段序号和工程时间，画面按原视频的裁剪入点换算。剪辑预览进度条使用原视频时间。按住 Ctrl 滚动滚轮可放大时间轴，便于更精确地选取位置。
- 独立的后台解码器按时间戳取帧，缓存最近 16 帧，空闲后释放文件。该功能不受时间轴整条缩略图的 10 分钟限制。读取速度和格式支持取决于磁盘及 Windows 解码器，读取失败时仍可查看目标时间。
- 标题栏采用黄铜嵌条和金属窗口键，侧栏更新双色像素图标，数码时钟和音量控件增加立体细节。空闲预览区仍保持空白。

## 2.3.23 播放、剪辑与回放偏好

- 播放器保留空白预览。将本地视频拖入主窗口或按 Ctrl + O 打开，拖入多个文件时打开第一个。播放时标题栏显示视频尺寸和状态。
- 播放键旁可点选、拖动或滚轮调节主预览音量。扬声器按钮静音或取消静音，音量滑块为 0 时取消静音恢复至 50%。音量独立于录制、独立预览、剪辑和导出。
- 主播放器获得焦点时，J 后退 5 秒，L 前进 5 秒，K 播放或暂停，M 切换静音。编辑输入框和剪辑工作区保留各自的键盘操作。
- 「快捷操作」增加单片循环、窗口置顶和面板动画。音量、静音、循环和动画自动记忆。置顶仅在本次运行有效。
- 剪辑宽窗口合并工具行和裁剪行。时间轴支持悬停读数，Ctrl 加滚轮按光标位置缩放，点击左上角倍率复原，滚轮可横向移动。暂停或重开剪辑时按需读取预览帧。
- 回放页可单独保存基础设置，也可用详细页底部的固定按钮一起保存基础和详细设置。详细页可浏览保存目录，支持 Tab 跟随滚动。视频缓存估算按目标码率和时长计算，未计音频、封装和码率波动。
- 旧版目录独立保留，各版本默认沿用同一用户配置。

## 2.3.22 空白预览

移除预览中央的品牌字样、播放图标和装饰条，仅保留四角刻线。点击文件名栏的「选择文件」或空白预览区即可打开视频。

## 2.3.21 字体与文件选择

播放器和剪辑控件使用微软雅黑 UI。空白预览区保留播放图标，移除文字提示。点击时间左侧的文件名栏可选择或更换视频，窄窗口中以文件夹图标表示。原有打开按钮和空白预览区仍可使用。

## 2.3.20 播放器与剪辑时间轴

- 播放器使用琥珀色数码时间显示，蓝灰色显示总时长。右侧翻盖增加铰链阴影和缓动，底部 EQ 保留独立展开。
- 点击「剪辑」进入原位工作区，拖动选中视频轨两端的金色手柄调整入点和出点，松开即生效。可用「撤销」恢复，不修改源文件。手柄过近时请先放大时间轴。
- 时间轴按实际时长自动选取刻度，滚轮横移。优先在后台读取选中的本地素材，最多缓存 6 份。10 分钟以内的视频可显示采样缩略图和音频峰值，实际支持取决于 Windows 解码器。分析超时或格式不支持时仍可用刻度与时间输入框剪辑。

## 2.3.19 原位剪辑

点击剪辑后，主窗口切换至单画面剪辑工作区。点击顶部「返回播放」可恢复原布局。剪辑同一素材时，播放器会定位到剪辑预览的时间。

## 2.3.18 播放器界面优化

点击空白预览区即可打开视频。右侧六个面板使用图标导航，播放控件增加悬停反馈。鼠标悬停在进度条上可预读时间。底部 EQ 显示实时增益曲线，金色表示提升，青绿色表示衰减。剪辑区调整微调、时间轴和帮助控件的排版。

## 2.3.17 快捷键和快捷操作

右侧「快捷键」可统一设置保存回放、录屏、打点及两种截图组合键。恢复默认后点击保存生效。右侧「快捷操作」可直接录屏、打点、截图、打开录像目录和游戏记录。两个面板均可再次点击收起。

## 2.3.16 EQ A/B 试听与剪辑工作区

底部 EQ 的 A、B 各保存一套曲线。已配置 APO 时点击即可应用至所选设备，否则播放同一段两秒参考音。剪辑从播放器右侧展开，再按剪辑收起。

## 2.3.15 均衡器动画

底部 EQ 可平滑展开、收回，中途再次点击即可反向。双击滑杆可将该频段归零。「功能」总览和从中打开的独立工具窗口由左向右展开。播放器动效默认开启，在 settings.ini 的 [PlayerLayout] 中设置 Animate=0 并重启即可关闭。

## 2.3.14 播放与 EQ 控件

折叠按钮增加方向指示。进度条加入分段刻度。EQ 滑杆用金色显示提升、青绿色显示衰减。

## 2.3.13 底部 EQ 折叠

「展开 EQ」与「开启回放」「保存回放」同排。点击后向下展开十段滑杆和「应用 EQ」，再次点击收起。启动时默认收起，展开和收起时视频及播放进度条的位置保持固定。

## 2.3.12 主播放器 EQ 调节栏

十段 EQ 滑杆和「应用 EQ」位于主播放器底部，在回放按钮下方常驻。预设、增益曲线、旁路和设备选项在右侧 EQ 页。

## 2.3.11 主播放器底栏

EQ 预设选择常驻主播放器底部，与「开启回放」和「保存回放」同一排。打开或收起 EQ 页都可选择预设。

## 2.3.10 复古样式调整

- 回放详细页采用深色背景、输入框、下拉选择和滚动条。保存按钮固定在底部。
- EQ 预设选择移至底栏，和「展开设备与音量」并排。

## 2.3.9 回放设置排版

- 常用回放参数改成两行。展开详情后，折页内按「编码与采集」「录制音频」「保存与快捷键」排列，仅需纵向滚动。
- 「保存详细设置」固定在折页底部。详细页继续使用同一套录制配置。

## 2.3.8 页面调整

- 「性能」页显示实时读数和电脑配置。
- 在「回放设置」点「展开回放详细设置」，即可向下查看和调整编码、音频来源、存储路径等录制选项。

## 2.3.7 翻盖布局实验版

- 功能页围绕固定的侧边铰链翻开和收起。切换页面时，当前页先收起，再翻开下一页。
- 素材页采用窄长布局。EQ 和回放设置先显示常用控件，可向下展开设备音量和高级录制设置。
- 性能页在读数下方内嵌监视器高级设置，可滚动操作覆盖层、布局预设和帧率采集等选项。

## 2.3.6 翻盖布局实验版

- 左侧保留视频、播放进度、即时回放状态和保存回放。右侧的「素材」「EQ」「性能」「回放设置」各展开为一页。再次点同一个入口即可收起，切换和收起可以在播放时进行。
- 性能页可继续查看电脑配置，剪辑从左侧进入独立窗口。动画跟随 Windows 的动画设置。

## 2.3.5 滑条操作

- 主播放器、媒体库预览、独立预览和剪辑预览的进度条支持点选定位。按住可拖动，松开后跳到所选位置。
- 音频控制里的应用音量和耳机总音量可直接点击轨道，左端为 0%，右端为 100%。方向键仍可微调。

## 2.3.4 UI 改进

- 视频在左侧按原始显示比例播放。右侧切换「性能监视器」和「电脑配置」。性能页实时显示 CPU、GPU 和内存占用。配置页显示处理器型号、逻辑线程、总内存、显卡和检测到的专用显存容量。
- EQ 推子按低、中、高频分在三个内凹边框内，增益曲线与现有 EQ 操作继续放在上方。

## 2.3.3 UI 改进

- 播放器、功能总览和工具窗口使用 LiteReplay 自绘标题栏。主播放器支持最小化、最大化、还原、拖动标题栏和拖拽边缘缩放。关闭主窗口后，程序仍可从托盘打开。
- 播放控制使用带按压反馈的按键。素材列表显示序号和选中状态，录制设置继续放在底部。
- 十段 EQ 保留金色推子，新增随推子变化的增益曲线。设备与 APO 接入从同一面板进入。

## 2.3.2 UI 改进

- 主播放器按视频与播放、十段 EQ、选择素材、即时回放设置的顺序纵向排列。
- 顶部视频直接播放。底部可修改时长、分辨率、帧率和封装格式。

## 2.3.1 UI 改进

- 新增紧凑播放器界面，提供可贴合的 EQ、回放列表和独立功能窗口。
- 可与 Win98 伪桌面双向切换，复用 2.3 的录制、预览和视频剪辑。

## Win98 Edition 2.3

DXGI 桌面复制返回 `0x887A0004` 时自动改用 GDI 采集，回放和直接录屏共用此修复。

## Win98 Edition 2.2

- 修复媒体库内嵌播放和剪辑预览在部分 Windows 主机上的 D3D9 渲染闪退。所有播放入口共用软件视频绘制。
- 编辑器可用已读取的素材时长预览 Windows 媒体组件未返回时长的分片 MP4。

## Win98 Edition 2.1

- 媒体库素材新增独立复古播放器，支持标准和紧凑窗口、视频播放与标记跳转、PNG 查看。
- 直接录屏和即时回放新增 360p、480p、540p 录制配置。导出规格也提供这三档高度，并遵循源素材规格上限。

## Win98 Edition 2.0

- 桌面新增「功能总览」，统一提供回放启停、保存回放、直接录屏、全屏截图、区域截图、录像文件夹、磁盘空间、会话记录和游戏悬浮窗与提示音。
- 功能总览采用 OpenGameArt 的 Win9x 风格文件柜图标。

## Win98 Edition 1.9

- 控制面板新增开始／停止录屏和录屏打点的全局快捷键。按住按键只执行一次，冲突或注册失败时保留原绑定。
- 录屏可添加多个时间标记。保存后重新打开媒体库，选择标记即可跳转。
- 启动时查找异常中断的 MP4 和 MKV。可恢复的内容封装为新文件，经解码验证后入库。占用中的文件会跳过，恢复过程保留原文件并防止重复入库。

### English

- Set global start/stop and marker shortcuts in Control Panel. Holding a shortcut triggers it once. Conflicting or unavailable shortcuts leave the previous bindings in place.
- Add multiple timestamped markers while recording. Select a saved marker in Media Library to jump to that position.
- Recover interrupted MP4 or MKV recordings from the tray or Control Panel. Recovery verifies decoded media before indexing, keeps the source, skips files open for writing, and avoids duplicate entries.

## Win98 Edition 1.8

- 从控制台、开始菜单或系统托盘直接录屏。可以同时开启即时回放，录屏文件按开始时的游戏会话归档。
- 识别到已登记的游戏后自动开启回放，控制面板可关闭。同一会话内尊重手动停止，游戏退出时结束自动开启的回放。
- 录制期间支持预览、裁剪、快速导出及重新编码，后台导出会降低优先级。
- 保存回放或录屏时显示一个 3 秒提示。

### English

- Start and stop continuous MP4 or MKV screen recordings from the console, Start menu or system tray. Screen recordings can run alongside instant replay and are filed under the game session in which they started.
- Instant replay starts when a registered game is detected. Turn this off in Control Panel. Stopping replay manually takes effect for the rest of the session. Closing the game ends an automatically started replay buffer.
- Preview, trim and export saved videos during capture. Background exports use a lower process priority while recording.
- Replay and screen-recording saves show a single three-second notification.

## Win98 Edition 1.7

- 新增录影带桌面壁纸、CDE 像素图标和可记忆的 CRT 显示效果。
- 游戏资料库加入分类地址栏、图标工具栏和筛选计数。
- 更换开机和状态声音，可在控制面板分别控制。

## Win98 Edition 1.6

- 新增游戏会话历史、手动识别和素材归档。
- 新增游戏状态通知、可关闭的合成提示音及磁盘空间面板。

# 2026-11-17 · Retro Edition 1.0

新增应用内经典桌面、开始菜单、任务栏、托盘状态和多窗口管理。迁移回放、媒体、剪辑、性能、音频和设置页面，新增关于、使用统计和 DOS 彩蛋。详见 docs/RETRO_EDITION.md。

# 2026-11-17 · Editor Preview 7

性能覆盖层支持单独拖动指标卡片，位置随预设保存。经典 98 加入渐变标题条和状态栏，新增磷光终端与霓虹街机主题。详见 docs/EDITOR_PREVIEW_7.md。

# 2026-11-17 · Editor Preview 6

设置新增界面主题，支持即时切换及保存。提供石墨深色、经典 98、雾白浅色和碳黑。主题应用于主界面、剪辑、音频和桌面性能覆盖层。详见 docs/EDITOR_PREVIEW_6.md。

# 2026-11-17 · Editor Preview 5

新增可定制桌面性能覆盖层、所选进程的 FPS 采集与 CPU 调度设置。更新主界面导航、首页和性能页。详见 docs/EDITOR_PREVIEW_5.md。

# 2026-11-13 · UI Preview 1

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

原生深色导航、页面标题、状态与负载首页、设置卡片分组、剪辑区布局和空预览提示。保留 HF2 预览逻辑。Windows UI/DPI 实机待测。详见 docs/UI_PREVIEW_1.md。

# 2026-11-10 · Phase3a Hotfix 2

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

用户确认 HF1 仍在 SetStartStopPosition 失败。本版移除此调用，完整文件预览使用绝对 seek，100ms 活跃定时器检测片段出点（非逐帧精确）；导出不变。窗口标识 HF2。Windows 实机待复测。

# 2026-11-10 · Phase3a Hotfix 1

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

修正 MFPlay 预览范围、相对 seek 和播放头坐标；新增异步加载保护、具体错误日志和范围回归测试。用户视频及 Windows 实机验证待完成。

# 2.0 Phase3a — 2026-11-09

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

- 将原 LiteCut 核心复用并嵌入同一 LiteReplay 的视频剪辑页。
- 实现导入、所选片段预览、裁剪、分割、排序、复制/删除及片段音量。
- 时间轴支持定位、缩放/横向滚动、视频和关联音频状态显示。
- 增加有界撤销/重做、工程读写、自动保存与恢复。
- MP4 重编码导出提供 NVENC H.264/HEVC 和明确标注的 CPU MPEG-4；选中片段可 stream copy 快速裁剪，提示关键帧限制。
- 媒体库进入剪辑，导出成功自动入库；回放启动会取消编辑任务，回放运行时禁止预览/导出。
- P3a 实机验收待完成；BGM、字幕、变速、代理和完整多轨仍待后续实现。

# 2.0 Phase2c — 2026-11-09

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

- 整屏和区域截图同时复制图片到剪贴板，支持 Ctrl+V 粘贴。
- 剪贴板占用时用短定时器有限重试；复制和 PNG 保存分别报告结果。
- PNG 截图保存成功后自动入库；支持 PNG 导入、筛选和文件管理。
- PNG 由默认图片查看器打开，不将视频播放器错误用于图片。
- 退出时等待 PNG 写入并登记保存结果。
- 用户反馈 Phase2b 截图功能可用；本版新增功能仅完成构建/逻辑测试，尚无实机结果。

# 2.0 Phase2b — 2026-11-09

软件由 Yuzi_Lj 制作 / Software by Yuzi_Lj

- 新增快速整屏 PNG 截图和拖选区域 PNG 截图。
- 设置页提供两组可保存的快捷键，检查重复和已有热键占用。
- 区域截图支持 Esc / 右键 / 焦点切换取消；保存不覆盖已有同名文件。
- 媒体库新增受管理的按需缩略图提取、超时取消、有界 LRU 缓存和失败提示。
- 首页、设置、主窗口标题及后续发布流程加入 Yuzi_Lj 署名。
- 保留 AMD / Intel / CPU 兼容路径。未作 Windows 实机、性能或长期稳定性验证。

## 历史记录

# 2.0 compatibility preview — 2026-11-09

- Enumerate attached outputs across AMD, Intel and NVIDIA adapters.
- Add vendor-aware NVENC/AMF choice and Windows MF H.264 hardware/software paths.
- Keep CPU fallback opt-in; reject unsupported MF codec combinations without silently changing format.
- Add bounded CPU NV12 frame transfer pool for MF and report the actual selected backend.
- Publish replay codec parameters only after stream headers are available.
- Add a 720p30 old-laptop preset and capture diagnostics with display/backend selection.
- Rebuild bundled FFmpeg with AMF and Media Foundation encoders and preserve matching source/notices.
- Add encoder policy regression tests. Real hardware, synchronization and performance acceptance remain pending.
