# 桌面图标

「功能总览」使用 `9.ico`。图稿选自 OpenGameArt 的 **Win9x style web icons**。按上游要求署名 /usr/share，基于 Downdate 的 **Old Style Web Icons**。从原始图集取得文件柜图案，并转换为 32 和 16 像素 ICO。原始 PNG 和署名随便携包附在 `third-party-licenses/overview-icon/`。[上游素材](https://opengameart.org/content/win9x-style-web-icons) · [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)

## CDE 图标

本版采用 Common Desktop Environment（CDE）1995 年的像素图稿。桌面使用 32 像素画稿，标题栏和菜单可使用单独绘制的 16 像素画稿。CDE 是经典 UNIX 桌面。本版将这组同时代的素材适配为 LiteReplay 自己的界面图标。

| ICO | LiteReplay 用途 | CDE 原图 |
| --- | --- | --- |
| 0 | 主程序、托盘、回放控制台 | Dtterm |
| 1 | 即时回放 | Dtclock |
| 2 | 视频剪辑 | Dtmpeg |
| 3 | 媒体库 | DtdirY |
| 4 | 音频面板 | Dtaudio |
| 5 | 性能监视器 | Dtload |
| 6 | 控制面板 | Dtstyle |
| 7 | 关于、帮助 | Dthelp |
| 8 | 命令提示符 | Dtload |

上游图稿来自 [CDE 像素图标目录](https://github.com/cdesktopenv/cde/tree/d35c607e3a722201c6cd3213491a9483d40ef13e/cde/programs/icons)，每项对应 .t.pm 与 .m.pm 两种原始 XPM 文件。本版固定使用提交 d35c607e3a722201c6cd3213491a9483d40ef13e。图标署名 **The Open Group**。CDE 的媒体许可为 Creative Commons Attribution-ShareAlike 3.0 Unported（CC BY-SA 3.0）。版权声明保存在各原始图稿和上游清单中。[CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/) · [CDE 许可](https://github.com/cdesktopenv/cde/blob/d35c607e3a722201c6cd3213491a9483d40ef13e/cde/COPYING) · [上游版权清单](https://github.com/cdesktopenv/cde/blob/d35c607e3a722201c6cd3213491a9483d40ef13e/cde/debian/copyright)

LiteReplay 1.7 将原稿转换为带透明遮罩的 Windows ICO，对部分图标调色、为控制台添加播放标记、为时钟添加录制指示灯，并为命令提示符绘制终端符号。本版的衍生图标沿用 CC BY-SA 3.0。便携包在 third-party-licenses/cde-icons/ 内附有原始 XPM、上游完整许可、版权声明和可复现这些改动的 build_icons.py。使用安装了 Pillow 的 Python 3 运行该文件，即可从原稿生成 9 个图标。
