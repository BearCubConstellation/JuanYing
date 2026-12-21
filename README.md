# JuanYing

**English** · [简体中文](README.zh-CN.md)

A lean Windows screenshot tool focused on two tasks: capturing a region and stitching a scrolling page into one image. The interface keeps only the controls you need for capturing and saving.

**[Download JuanYing](https://github.com/BearCubConstellation/JuanYing/releases/latest)** · Windows 10 (1703+) or Windows 11, x64 · No installation

![Scrolling capture demo](image/scrolling-capture.gif)

## Capture

Click **Start capture**, then click the suggested region or drag to select your own. During scrolling, left-click to save early or press **Esc** to cancel.

- [Home](image/preview-en.png) — Choose PNG, JPEG, BMP, or TIFF. Set a save folder for automatic saving or leave it blank for **Save As**.
- [Shortcuts](image/keys-en.png) — Assign separate global shortcuts for single and scrolling screenshots.
- [Settings](image/options-en.png) — Configure language, tray startup, clipboard copying, and save notifications. To switch to English, choose **设置（Setting） → 语言（Language） → English**.

Scrolling is vertical only. A page that cannot scroll is saved as a single screenshot.

## Build

With MSVC Build Tools and the Windows SDK, run `build.cmd` and then `JuanYing.exe --test`.

[About](image/about-en.png) · [MIT License](LICENSE)
