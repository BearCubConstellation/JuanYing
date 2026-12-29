# JuanYing

[English](README.md) · **简体中文**

一款轻量的 Windows 截图工具，支持区域截图、滚动长截图和窗口截图。区域截图和窗口截图可使用基础标注工具。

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

点击「长截图」或「截图」，单击开始框选，再次单击确认。滚动时，单击左键可提前保存，按 **Esc** 取消。

- **主界面** — 支持 PNG、JPEG、BMP 和 TIFF。设置目录即可自动保存，留空则弹出「另存为」。
  勾选「按日期创建子文件夹」后，可按月、按周、按日、按月/周、按月/日或按月/周/日保存。图片格式下方会合并预览今日保存目录和文件名格式。每周从周一开始，包含当月 1 日的那周记作本月第 1 周。
- **快捷键** — 点击键位框，按想要的顺序依次按住 2 至 4 个键，按下最后一键后可按任意顺序松开以保存。使用时须按界面显示的顺序依次按住。前台应用会照常收到按键。首次运行时，长截图预设为 **Alt + E**、普通截图为 **Alt + Q**、窗口截图为 **Alt + W**。两个「编辑模式」留空，「启用截图快捷键」默认关闭。两个窗口截图入口都自动截取当前活动窗口。
- **设置** — 区域截图和长截图可选「长按框选」或「点击框选」。首次运行时默认选择「点击框选」，并启用「自动复制到剪贴板」。这里也可以设置语言、外观、开机托盘启动和保存通知。外观默认为「跟随系统」，也可手动选择「亮色」或「暗色」。

使用任一编辑快捷键后，选区外会变暗。各绘图工具分别记住自己的线宽和颜色。工具栏下方可选择七种颜色，「形状」还可选矩形或圆形。「马赛克」提供三档像素块大小和独立的着色选项。再次点击已选中的马赛克色块，之后添加的马赛克将沿用画面原色。选择选项时，面板保持展开。画直线、箭头或画笔时按住 **Shift**，可将线条限制为 45° 的整数倍。按 **Ctrl + Z** 撤销上一步。点击「确认」按原有保存和剪贴板设置输出，点击「取消」放弃截图。按 **Esc** 会先关闭展开的工具栏选项。

仅支持垂直滚动。页面无法滚动时，直接保存首屏。

## 构建

安装 MSVC Build Tools 和 Windows SDK，运行 `build.cmd`，再运行 `JuanYing.exe --test`。

[MIT 许可证](LICENSE)
