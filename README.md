# JuanYing

**English** · [简体中文](README.zh-CN.md)

A lean Windows tool for region, scrolling, and window screenshots. The interface keeps only the controls you need for capturing and saving.

**[Download JuanYing](https://github.com/BearCubConstellation/JuanYing/releases/latest)** · Windows 10 (1703+) or Windows 11, x64 · No installation

<p>
  <a href="image/home-en.png"><img src="image/home-en.png" alt="JuanYing Home tab showing autosave and the destination preview" width="32%"></a>
  <a href="image/shortcuts-en.png"><img src="image/shortcuts-en.png" alt="JuanYing Shortcut tab showing shortcuts for scrolling, region, and window capture" width="32%"></a>
  <a href="image/settings-en.png"><img src="image/settings-en.png" alt="JuanYing Settings tab showing language and appearance options" width="32%"></a>
</p>

<p align="center">
  <a href="image/scrolling-capture.gif"><img src="image/scrolling-capture.gif" alt="Scrolling capture demo" width="65%"></a>
</p>

## Capture

Choose **Scrolling** or **Screenshot**, then click the suggested region or drag to select your own. During scrolling, left-click to save early or press **Esc** to cancel.

- **Home** — Choose PNG, JPEG, BMP, or TIFF. Set a save folder for automatic saving or leave it blank for **Save As**.
  Enable **Create date subfolders** to group screenshots by month, week, day, month/week, month/day, or month/week/day. The preview below the format shows today's destination and the filename pattern together. Weeks start on Monday, with the week containing the first day of the month counted as week 1.
- **Shortcut** — Assign global keys for each capture mode. **Window capture** captures the active window and briefly outlines it on screen without a selection.
- **Settings** — Configure language, appearance, tray startup, clipboard copying, and save notifications. Appearance defaults to **Follow system** and also offers **Light** and **Dark**. To switch to English, choose **设置（Setting） → 语言（Language） → English**.

Scrolling is vertical only. A page that cannot scroll is saved as a single screenshot.

## Build

With MSVC Build Tools and the Windows SDK, run `build.cmd` and then `JuanYing.exe --test`.

[MIT License](LICENSE)
