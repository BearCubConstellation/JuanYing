# JuanYing

**English** · [简体中文](README.zh-CN.md)

A lean Windows tool for capturing region, scrolling, and window screenshots, with basic annotation tools for region and window captures.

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

Choose **Scrolling** or **Screenshot**, then click to start the selection and click again to confirm. During scrolling, left-click to save early or press **Esc** to cancel.

- **Home** — Choose PNG, JPEG, BMP, or TIFF. Set a save folder for automatic saving or leave it blank for **Save As**.
  Enable **Create date subfolders** to group screenshots by month, week, day, month/week, month/day, or month/week/day. The preview below the format shows today's destination and the filename pattern together. Weeks start on Monday, with the week containing the first day of the month counted as week 1.
- **Shortcut** — Click a shortcut field and press two to four keys in the desired order, keeping each key held until the last one is pressed. Release the keys in any order to save. To trigger the shortcut, press the keys in the displayed order. The foreground app still receives the keys. On first run, **Scrolling** is set to **Alt + E**, **Screenshot** to **Alt + Q**, and **Window capture** to **Alt + W**. The **Edit mode** rows have no assigned keys, and **Enable capture shortcuts** starts off. Both window capture modes automatically capture the active window.
- **Settings** — Choose **Drag to select** or **Click twice** for region and scrolling capture. **Click twice** and **Copy to clipboard** are enabled on first run. Settings also include language, appearance, tray startup, and save notifications. Appearance defaults to **Follow system** and also offers **Light** and **Dark**. To switch to English, choose **设置（Setting） → 语言（Language） → English**.

With either edit shortcut, the area outside the capture is dimmed. Each drawing tool remembers its own stroke width and color. Open a tool to choose from seven color swatches. **Shape** also offers a rectangle and a circle. **Mosaic** has its own block size and tint. Click the selected mosaic swatch again to restore the image’s original colors in future mosaics. The panel stays open while you choose options. Hold **Shift** to snap a line, arrow, or brush stroke to 45° increments. Press **Ctrl + Z** to undo the last edit. **Confirm** uses your regular save and clipboard settings. **Cancel** discards the capture. **Esc** first closes any open toolbar options.

Scrolling is vertical only. A page that cannot scroll is saved as a single screenshot.

## Build

With MSVC Build Tools and the Windows SDK, run `build.cmd` and then `JuanYing.exe --test`.

[MIT License](LICENSE)
