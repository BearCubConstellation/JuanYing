# JuanYing

**English** · [简体中文](README.zh-CN.md)

JuanYing (卷影) is a lightweight, native Windows tool for scrolling screenshots. Select a region and JuanYing scrolls down, stitches the content together, and prompts you to save a single PNG.

**[Download JuanYing.exe](https://github.com/BearCubConstellation/JuanYing/releases/latest/download/JuanYing.exe)** · Windows 10 version 1703 or later (x64) · No installation required

![JuanYing main window with the Start scrolling capture button](preview.png)

## Capture a scrolling screenshot

The interface is currently in Simplified Chinese. The button labeled **开始长截图** starts a capture.

1. Scroll to where you want the screenshot to begin. Run JuanYing.exe and click **开始长截图**.
2. Hover to preview a region. Scroll up to expand the selection or down to narrow it. Click inside the scrollable area to start, or drag a custom rectangle and release.
3. Keep the pointer still and the window in front. When scrolling ends, choose where to save the PNG.

| Action | Shortcut | System tray |
| --- | --- | --- |
| Finish early and save | F8 or Enter | Left-click |
| Cancel and discard | Esc | Right-click |

Right-click also cancels region selection. If another app uses a shortcut, use the tray icon during capture.

## Tips and limits

- Select only the scrolling content. Fixed sidebars, floating controls, and scrollbars can repeat in the output. For lists, include distinctive details such as icons and text.
- JuanYing scrolls vertically. It starts with one wheel notch and adjusts toward 65% of the selection height per step, up to 30 notches. If alignment fails, it can scroll back and halve the step twice before offering to save the partial image.
- Two consecutive scroll attempts without visible movement end the capture. Slow loading, animation, blank areas, and repeating patterns can cause gaps or an early stop.
- The maximum detectable step is 75% of the selection height. Output is limited to 60,000 pixels in height or 64 million pixels total, whichever comes first.

## Build and test

Install MSVC Build Tools with the Windows SDK. Run `build.cmd` from the project directory, then run `JuanYing.exe --test`. Exit code 0 means the region detection and stitching self-tests passed.

## License

[MIT](LICENSE)
