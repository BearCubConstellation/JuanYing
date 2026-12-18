# JuanYing

**English** · [简体中文](README.zh-CN.md)

JuanYing (卷影) captures a selected region or scrolls and stitches it into one image. It runs on Windows 10 version 1703 or later (x64) without installation.

**[Download the latest release](https://github.com/BearCubConstellation/JuanYing/releases/latest)** · [Build from source](#build-and-test)

![Selecting a region in Windows Settings, capturing it as it scrolls, and viewing the stitched screenshot](image/scrolling-capture.gif)

## What's new in the source build

Version 1.0.0 adds separate shortcuts for scrolling and single screenshots, automatic saving, and English menus. JuanYing now releases window controls after five idle seconds in the tray to reduce memory use. Both shortcuts stay active.

## Quick start

The interface defaults to Simplified Chinese. To switch, choose **设置（Setting） → 语言（Language） → English**.

1. Open the page where you want to start and click **Start capture**.
2. Hover over the content and use the wheel to adjust the suggested region. Click to accept or drag to select manually.
3. Keep the window in front. JuanYing saves at the bottom, or saves the first frame if the page cannot scroll.

During scrolling, JuanYing temporarily restricts mouse input. **Left-click**, **F8**, or **Enter** saves early. **Esc** cancels. If mouse protection is unavailable, left-click the tray icon to save or right-click it to cancel.

## Preferences

- **[Home](image/preview-en.png)** — Choose PNG, JPEG, BMP, or TIFF. Set an existing folder for automatic saving or leave it blank for **Save As**. Duplicate names such as `sshot_261217_1723.png` get a numeric suffix.
- **[Shortcut](image/keys-en.png)** — Assign a function key or combine Ctrl or Alt with a letter or digit. **Screenshot** saves the selection immediately.
- **[Settings](image/options-en.png)** — Start in the tray at sign-in, copy images to the clipboard, or show a notification after saving.
- **Tray** — Click the icon to reopen the window. Right-click for capture options or **Exit**. Shift-click Close to change your remembered choice.

## Capture limits

Vertical scrolling only. Exclude fixed panels and animated content for cleaner results. Output is limited to 60,000 pixels in height or 64 million pixels total, whichever comes first.

## Build and test

Install MSVC Build Tools and the Windows SDK. Run `build.cmd`, then `JuanYing.exe --test`. Exit code 0 means the self-tests passed.

[About JuanYing](image/about-en.png) · [MIT License](LICENSE)
