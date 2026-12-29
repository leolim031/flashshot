<p align="center"><img src="docs/images/icon.png" width="96" alt=""></p>
<h1 align="center">Flashshot</h1>
<p align="center">
  A Windows screenshot tool built around one number: how long you wait after pressing the key.<br>
  <b>English</b> · <a href="README.zh-CN.md">简体中文</a>
</p>

<table>
  <tr>
    <td align="center"><b>4.8 ms</b><br>hotkey → overlay on screen</td>
    <td align="center"><b>31.9 ms</b><br>hotkey → frozen frame</td>
    <td align="center"><b>1.1 MB</b><br>single exe, no installer</td>
    <td align="center"><b>0</b><br>third-party dependencies</td>
  </tr>
</table>

![Rectangle capture annotated in place](docs/images/annotate.jpg)

## How fast

![4.8 ms from hotkey to overlay: 20 times faster than a blink](docs/images/speed.svg)

On a 60 Hz display one frame lasts 16.7 ms. The overlay is up **inside the frame in which you pressed the key**, and the frozen picture replaces it two frames later. You cannot react to it, let alone wait for it.

Median of 20 runs on an idle dual-monitor desktop, 4480 × 1440 pixels in total.

| Stage | Median |
|---|---|
| Hotkey → dimmed overlay visible | **4.8 ms** |
| Desktop grab (DXGI Desktop Duplication) | 24.1 ms |
| Hotkey → frozen frame on screen | **31.9 ms** |
| Same, with the GDI fallback | 71.1 ms |
| First capture after launch, overlay visible | 3.6 – 6.8 ms |

What makes it that fast:

- **Show first, capture after.** The overlay appears at once, marked as excluded from screen capture, so the grab that follows does not contain it. You see a response before the desktop has even been copied.
- **Everything is warm.** The app lives in the tray. The overlay window, Direct3D / Direct2D devices, full-size swap chain, shaders and glyph caches are created at startup, so the first capture costs the same as the hundredth.
- **GPU path end to end.** DXGI Desktop Duplication grabs the frame, Direct2D draws it; GDI is only a fallback.
- **No work on the hot path that can wait.** The window list is read once per capture and hover is a memory lookup. The clipboard gets a bitmap immediately; PNG encoding, saving and OCR run on background threads.
- **Native code.** C++20 on plain Win32, static CRT, no runtime and no framework to load.

Measure it on your own machine while the app is running:

```powershell
build\flashshot.exe --cmd "bench 20 bench.txt"
```

Numbers rise when the machine is busy; the grab in particular waits for the next presented frame.

## Features

<table>
  <tr>
    <td width="55%"><img src="docs/images/freeform.jpg" alt="Free-form capture"></td>
    <td>
      <h3>Four capture modes</h3>
      <p>Rectangle, window, full screen and free-form. The mode bar stays up for the whole capture, so you can change your mind after selecting. It is drawn by the overlay and never ends up in the picture.</p>
      <p>Delayed capture: 3, 5 or 10 seconds.</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>Annotate in place</h3>
      <p>The selection stays where it is and a toolbar appears next to it. Pen, highlighter, rectangle, ellipse, arrow, line, text, mosaic / blur, numbered badges, crosses and check marks, eraser, ruler and protractor.</p>
      <p>Every shape can be selected, moved, resized and deleted afterwards. Undo and redo. The clipboard follows every change by itself, so you can simply close and paste. <kbd>Ctrl</kbd>+<kbd>S</kbd> saves.</p>
    </td>
    <td width="55%"><img src="docs/images/annotate.jpg" alt="Annotations on a capture"></td>
  </tr>
  <tr>
    <td width="55%"><img src="docs/images/editor.jpg" alt="Editor window with a pasted image"></td>
    <td>
      <h3>Paste and mark up</h3>
      <p>Copy any image, press <kbd>Shift</kbd>+<kbd>PrtSc</kbd>, and it opens in the editor with the same tools. <kbd>Ctrl</kbd>+<kbd>V</kbd> adds more images as movable layers. Drag files in, crop, zoom and pan.</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>Collect, then copy them all</h3>
      <p>Click <b>Add to list</b> on the captures you want to keep. Open the list from the tray, the mode bar or the editor and copy every picture at once, clear the list, or remove single ones. It survives a restart.</p>
      <p>The pictures are pasted as PNG files, so the target has to accept files.</p>
    </td>
    <td width="55%"><img src="docs/images/list.jpg" alt="Capture list with thumbnails, Copy all and Clear all"></td>
  </tr>
  <tr>
    <td width="55%"><img src="docs/images/ocr.jpg" alt="Recognized text lines highlighted"></td>
    <td>
      <h3>Extract text</h3>
      <p>Offline OCR through the recognizers that ship with Windows. Click a line to copy it, or copy everything. Cells on one row are separated by tabs. Works for Chinese and English.</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>Colour picker</h3>
      <p>Off by default. Turn on the loupe in the mode bar for a 17 × 17 pixel magnifier with coordinates. <kbd>C</kbd> copies the colour, <kbd>Shift</kbd> switches between <code>#RRGGBB</code> and <code>RGB(r, g, b)</code>.</p>
    </td>
    <td width="55%"><img src="docs/images/picker.jpg" alt="Magnifier with colour readout"></td>
  </tr>
</table>

## Shortcuts

| Key | Action |
|---|---|
| <kbd>PrtSc</kbd> | Capture (changeable in settings) |
| <kbd>Shift</kbd>+<kbd>PrtSc</kbd> | Open the editor with the clipboard image |
| <kbd>Enter</kbd> / <kbd>Ctrl</kbd>+<kbd>C</kbd> / double-click | Copy and close |
| <kbd>Ctrl</kbd>+<kbd>S</kbd> | Save as |
| <kbd>Ctrl</kbd>+<kbd>Z</kbd> / <kbd>Ctrl</kbd>+<kbd>Y</kbd> | Undo / redo |
| Arrow keys | Move the selection by 1 px, 10 px with <kbd>Shift</kbd> |
| Right-click | Step back: finish text → drop tool → deselect → reselect region |
| <kbd>Esc</kbd> | Close; a selected region stays on the clipboard |

## Build and run

Requires Visual Studio 2022 with the MSVC toolset and a Windows 10/11 SDK. There is no CMake and nothing to download.

```powershell
.\build.ps1          # Release -> build\flashshot.exe
.\build.ps1 -Test    # logic tests
.\build.ps1 -Dbg     # debug build
```

Run `build\flashshot.exe`; it sits in the tray. Windows 11 assigns <kbd>PrtSc</kbd> to its own Snipping Tool, so on first run the app asks before switching that system setting off. Hotkeys, the auto-save folder (`Pictures\Screenshots` by default), PNG / JPG and start-with-Windows are in the tray menu under settings.

## Notes

- The interface is available in English and Simplified Chinese; the app asks on first start and you can switch in settings.
- Developed and tested on Windows 11.
- Source layout and rules are in [AGENTS.md](AGENTS.md); behaviour details and the IPC test commands are in [docs/behavior.md](docs/behavior.md) and [docs/testing.md](docs/testing.md) (Chinese).
