# JuanYing

[English](README.md) · **简体中文**

一款轻量的 Windows 截图工具，专注于区域截图和自动滚动长截图。界面只保留截图、保存所需的选项，没有冗余功能。

**[下载 JuanYing](https://github.com/BearCubConstellation/JuanYing/releases/latest)** · Windows 10（1703 及以上）或 Windows 11，x64 · 免安装

![滚动长截图演示](image/scrolling-capture.gif)

## 截图

点击「开始长截图」，单击确认推荐选区，或拖动手动框选。滚动时，单击左键可提前保存，按 **Esc** 取消。

- [主界面](image/preview.png) — 支持 PNG、JPEG、BMP 和 TIFF。设置目录即可自动保存，留空则弹出「另存为」。
- [快捷键](image/keys-zh.png) — 分别设置普通截图和长截图的全局快捷键。
- [设置](image/options-zh.png) — 切换语言，设置开机托盘启动、自动复制和保存通知。

仅支持垂直滚动。页面无法滚动时，直接保存首屏。

## 构建

安装 MSVC Build Tools 和 Windows SDK，运行 `build.cmd`，再运行 `JuanYing.exe --test`。

[关于](image/about-zh.png) · [MIT 许可证](LICENSE)
