# JuanYing

[English](README.md) · **简体中文**

一款轻量的 Windows 截图工具，支持区域截图、滚动长截图和窗口截图。界面只保留截图与保存所需的选项。

**[下载 JuanYing](https://github.com/BearCubConstellation/JuanYing/releases/latest)** · Windows 10（1703 及以上）或 Windows 11，x64 · 免安装

<p>
  <a href="image/home-zh.png"><img src="image/home-zh.png" alt="卷影主界面，显示自动保存设置和保存路径预览" width="32%"></a>
  <a href="image/shortcuts-zh.png"><img src="image/shortcuts-zh.png" alt="卷影快捷键页面，显示长截图、普通截屏和窗口截图的快捷键设置" width="32%"></a>
  <a href="image/settings-zh.png"><img src="image/settings-zh.png" alt="卷影设置页面，显示语言和外观选项" width="32%"></a>
</p>

<p align="center">
  <a href="image/scrolling-capture.gif"><img src="image/scrolling-capture.gif" alt="滚动长截图演示" width="65%"></a>
</p>

## 截图

点击「长截图」或「截图」，单击确认推荐选区，或拖动手动框选。滚动时，单击左键可提前保存，按 **Esc** 取消。

- **主界面** — 支持 PNG、JPEG、BMP 和 TIFF。设置目录即可自动保存，留空则弹出「另存为」。
  勾选「按日期创建子文件夹」后，可按月、按周、按日、按月/周、按月/日或按月/周/日保存。图片格式下方会合并预览今日保存目录和文件名格式。每周从周一开始，包含当月 1 日的那周记作本月第 1 周。
- **快捷键** — 为三种截图方式分别设置全局快捷键。「窗口截图」直接截取当前活动窗口，并短暂显示高亮边框，无需框选。
- **设置** — 切换语言和外观，设置开机托盘启动、自动复制和保存通知。外观默认为「跟随系统」，也可手动选择「亮色」或「暗色」。

仅支持垂直滚动。页面无法滚动时，直接保存首屏。

## 构建

安装 MSVC Build Tools 和 Windows SDK，运行 `build.cmd`，再运行 `JuanYing.exe --test`。

[MIT 许可证](LICENSE)
