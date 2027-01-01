<div align="center">

# LumoDock (灵坞)
English | [简体中文](README.md)

[![GitHub release](https://img.shields.io/github/v/release/2058763315/qt_PicRope?label=release)](https://github.com/2058763315/qt_PicRope/releases)
[![License](https://img.shields.io/github/license/2058763315/qt_PicRope)](https://github.com/2058763315/qt_PicRope/blob/main/LICENSE.md)

</div>

**LumoDock (灵坞)** is a Windows desktop productivity dock: it gathers screenshots, screen recording, GIF recording, color picking, collage and OCR tools into edge-docked Quick and Launch menus and a top rope, ready when you need them and out of the way when you leave. Click an image to copy it, then drag it into chat windows, documents or any other target app; double-click to open it in the built-in viewer (with animated GIF playback). It also includes region capture with annotations, long screenshots, OCR and translation, overlay screenshot translation, Live Translate, Convert to PDF, built-in screen recording (with delayed and replay recording) and the recording roll, GIF recording, collage, desktop color picker and color history, image basket, text notes, clipboard capture, plus the edge-docked quick menu and launch menu — handy for writing docs, making tutorials, organizing reference images and everyday desktop work.

<div align="center">
<img src="docs/promo-rope.png" alt="LumoDock rope and hover preview" width="100%">
</div>

|  |  |
| :---: | :---: |
| <img src="docs/promo-dock.png" alt="Quick menu and launch menu"><br>Quick menu and launch menu | <img src="docs/promo-capture.png" alt="Region capture and annotations"><br>Region capture and annotations |
| <img src="docs/promo-panels.png" alt="Image basket, text notes and color history"><br>Image basket, text notes and color history | <img src="docs/promo-collage.png" alt="Collage"><br>Collage |
| <img src="docs/promo-record.png" alt="Screen recording, GIF recording and recording roll"><br>Screen recording, GIF recording and recording roll | <img src="docs/promo-settings.png" alt="Settings and rope styles"><br>Settings and rope styles |

---

## 1. Positioning

- **Positioning**: **LumoDock (灵坞)** is a Windows desktop productivity dock built with C++17 and Qt 6. It brings screenshot collection, rope staging, image basket, text notes, built-in viewer, tray, multi-monitor support, UI languages and themes together, and extends them with region capture and annotations, long screenshots, OCR and translation, Live Translate, Convert to PDF, built-in screen recording, the recording roll, GIF recording, collage, color picker and color history, the quick menu and launch menu.
- The in-app update check is based on this repository's GitHub Releases (`2058763315/LumoDock`).
- **License**: GNU General Public License v3.0; the full text is in `LICENSE.md`.

---

## 2. Features

- **Screenshot collection**
  - Automatically scans the Windows Screenshots folder and collects new images
  - Also collects clipboard images, clipboard text and manual imports

- **Rope staging**
  - New images go onto the rope (up to 50 most recent) or into the image basket according to the "auto-hang" switch
  - When there are many cards they overlap automatically, so the row never exceeds the visible width
  - Show delay: Immediate / 0.2 / 0.3 (default) / 0.5 / 0.8 s
  - Hide delay: Immediate / 0.3 / 0.8 / 1.2 / 1.5 s / Never
  - Symmetric pins on both ends of the rope; it can be woken from the top edge and stays visible even while a full-screen app is running, matching the Quick menu and Launch menu logic

- **Copy & drag**
  - Click an image to copy it; drag it into a chat box, document or other target app (drag copies only)
  - Right-click to "take off the rope" or batch take-off

- **Built-in viewer**
  - Double-click an image to open it; switch among images in the same folder with ← / →, with file name, zoom and index on the bottom bar
  - Wheel to zoom, `0` to reset zoom, drag to pan when zoomed, Esc to close
  - Round buttons on the image rotate it ±90°, minimize or close the window
  - The pencil button opens built-in annotation editing (rectangle / ellipse / arrow / line / dashed arrow / pen / text / sticker / mosaic); the result overwrites the original file and refreshes the card on the rope

- **Image basket**
  - Fixed 6 per row; search by file name, with return-to-top or keep-selection behavior when the search is cleared
  - Favorite / unfavorite (batch on selection) and a favorites-only mode, with yellow star markers
  - Double-click for the built-in preview; rubber-band or Ctrl / Shift multi-select
  - Right-click: rename, show in folder, copy to clipboard, open with the system editor, hang on / take off the rope, delete

- **Text notes**
  - Collects clipboard text
  - Supports search, full-text view, copy and multi-delete
  - Favorite / unfavorite (batch on selection) and a favorites-only mode, with yellow star markers
  - Keeps original line breaks and indentation; collecting identical text again removes the old entry and adds a new one at the top

- **Recording roll**
  - Reachable from both the quick menu and the tray menu, with a count badge on the quick-menu entry
  - Fixed 6 first-frame thumbnails per row, always reserving room for the scroll bar
  - Each video's first frame is decoded as its cover (center-cropped to a rounded square with a play badge)
  - Supports file-name search, drag box-selection, Ctrl / Shift multi-select and double-click to play
  - Right-click: favorite / unfavorite (batch on selection) / play / show in folder / delete (move to Recycle Bin)
  - Favorited items show a yellow star and can be filtered with a favorites-only mode; the bottom bar shows total count, disk usage and selection count

- **Collage**
  - Entry: tray "Tools → Collage" or the quick menu
  - The left panel lists imported images: file picker and drag-and-drop, plus drag reordering
  - Equal-width Import / Remove selected / Reorder buttons at the bottom of the list
  - Regular layouts: vertical (default) / horizontal / 3×3 / 2×2
  - Artistic layouts: large-left / large-top / dual waterfall / circular / framed / diagonal / montage / ring
  - In the preview, drag individual images to adjust their position and wheel to zoom; adjustments apply to both copy and save
  - The image gap uses a manual-input minus / plus stepper
  - Copying to the clipboard renders in the background (showing "Copying…"), and the result can be saved as PNG

- **Quick menu**
  - Slides out when the pointer reaches the left or right screen edge
  - Thirteen entries: Image basket, Text notes, Recording roll, Color history, Collage, Region capture, Screen recording, GIF recording, Replay, Color picker, Live Translate, Convert to PDF and Settings
  - Clicking Replay pops up a 10 s / 30 s / 1 min duration picker beside the button and saves the matching recent clip
  - Files dropped directly onto the Quick menu's Convert to PDF entry are converted in the background (no window opened and no system notification); tray Tools also provides Live Translate and Convert to PDF entries (Convert to PDF only opens the window and does not accept drops)
  - Visible items can be toggled under Settings → Features → Quick menu, with Default / Custom / Hide all modes
  - Position: Left / Right / Both / Off, with separate show and hide delays

- **Launch menu**
  - Slides out when the pointer reaches the left or right screen edge, listing programs and shortcuts from `data/LaunchShortcuts` in a grid; click an icon to launch
  - Each shortcut takes one fixed cell with no scrollbar; when a column is full, new columns are added to the right
  - The bottom "+" button lets you pick shortcuts or drag shortcut files onto the menu; new items are placed below existing ones
  - Right-click to remove; press and hold for about 0.4 seconds, then drag to reorder, saved automatically
  - Icon size: Small / Medium (default) / Large / Extra Large
  - Icons load asynchronously with placeholders: placeholder icons appear immediately while real system icons load over successive frames and replace them; slide snapshots are cached while hidden or during prewarm, so it opens as fast as the Quick menu
  - Its own show delay (default 0.3 s) and hide delay (default 0.8 s); position also offers Left / Right / Both / Off
  - Mutually exclusive with the quick menu: a position conflict asks for confirmation and then turns the other menu off

- **Settings**
  - Clicking the tray icon opens / closes Settings; the tray "Settings…" item always opens it; centered on screen, in a two-column layout
  - Nine independent pages in the left navigation: Features / Recording / Translation / File conversion / Shortcuts / Appearance / Data / Other / About, each scrolling separately
  - The Features page is grouped into General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card
  - The General group contains launch at login, UI language, text rendering, after clearing search, and a Usage mode dropdown (All on / All off / Rope only / Quick menu only / Launch menu only / Rope + Quick menu / Rope + Launch menu / Quick menu + Launch menu)
  - The Quick menu group contains visible items, position, show delay and hide delay
  - The Launch menu group contains position, show delay, hide delay, icon size and a one-click Remove all shortcuts action
  - Recording page: fps, quality, mouse cursor, system audio, microphone device, Delay (0–10 s, default 3 s) and save folder; Replay has its own card containing the switch (off by default), frame rate (12 / 15 / 24 / 30 FPS, default 12) and quality (Standard / HD / Ultra HD, default HD)
  - Translation page: recognition language, translation provider and Translation result (Result window / Overlay on image)
  - File conversion page: CSS style uses a two-row secondary layout with a top-left usage hint (Reset / Choose CSS / Open in Folder); CSS is unset by default (path shows Not selected) and the built-in Typora style is used when empty; Reset returns to Not selected and Open in Folder opens the current CSS file's folder (prompting with a dialog when unset); configures layout when converting text / HTML / Markdown to PDF
  - Shortcuts page: lists all shortcuts, and the rope / region capture / recording / color picker / GIF recording hotkeys can be edited or cleared; built-in screenshot-tool and viewer shortcuts are read-only
  - About page: auto check for updates switch, current version with Check for updates, and the project link

- **UI language**: follow system (default) / Simplified Chinese / English; follow system picks Chinese for Chinese locales and English otherwise, applied by an automatic restart; English strings are loaded from Qt translation files (`translations/LumoDock_en.qm`).

- **Custom hotkeys**: show/hide rope (`Ctrl+Alt+T`), region capture (`Ctrl+Alt+S`), recording (`Ctrl+Alt+R`), color picker (`Ctrl+Alt+1`) and GIF recording (`Ctrl+Alt+2`) can be edited or cleared; failed registration is reported and rolled back automatically.

- **Appearance tuning**
  - Theme: follow system / light / dark, applied immediately; every window and tray menu adapts to dark
  - Accent color: 6 presets, or expand "Custom" to adjust hue / saturation / brightness — applied and saved live, syncing buttons, selected items, the settings sidebar and the tray menu
  - Rope style: five themes — Classic Silver / Linen / Porcelain / Soft Color / Graphite — picked from a dropdown with hover previews
  - Text rendering: smooth / sharp
  - Card size small / medium / large and rope opacity 20%–100% — segmented choices, applied immediately

- **Auto cleanup**: separate limits for images (200), text notes (500), recording roll (100) and color history (500 unique colors); over-limit cleanup removes the oldest non-favorites first; picking an existing color only updates its last-used time and moves it to the top.

- **Color history**: every confirmed pick is saved; identical HEX values merge and move to the top. A three-column card panel supports search, Copy HEX/RGB, favorites, multi-delete and on-demand scrolling; clearing is under Settings → Data; accessible from the quick menu and tray context menu.

- **Data management**
  - State is split into config, texts, image paths, recording paths and color history JSON files
  - The storage scan reports actual image files, the text-notes JSON (count and size), recording files, and Config & other metadata (config, image/recording paths, color history and logs)
  - Backup, import, open data folder, clear unrelated images/videos
  - Clear the image basket / text notes / recording roll / color history separately

- **Launch at startup**: a switch in Settings that writes the current user's registry Run key; the auto-start option ticked in the installer wizard is reflected here as well.

- **In-app update**: silently checks the latest GitHub release after startup; when a new version is found it asks, then automatically downloads the installer and launches it (auto check can be disabled in Settings).

- **Region capture**
  - Default `Ctrl + Alt + S`, customizable in Settings
  - Hovering detects and highlights a window; click confirms the whole window, press and drag for a custom region
  - Annotation tools: rectangle (R) / ellipse (E) / arrow (A) / dashed arrow (D) / line (L) / freehand pen (F) / text (T) / sticker / mosaic (M); the select & move tool is (V)
  - Annotations support moving, rotating, wheel scaling and eight resize handles (corners change both axes, edge midpoints change one axis, text has independent X/Y stretch)
  - Stickers: 12 built-in stickers plus "My stickers" for your own images, with automatic placement
  - Mosaic: rectangle / circle / smudge shapes with seven effects — small grid / large grid / blur / dots / crystal / brick / solid black
  - Toolbar: long screenshot, auto-scroll, OCR / translation, save and pin as a sticker window

- **Long screenshots**
  - The long-screenshot button opens a single-row menu: Vertical / Horizontal / Omnidirectional
  - Horizontal auto-scroll tries the native horizontal wheel, Windows UI Automation, the legacy scrollbar and Shift + wheel in turn
  - Omnidirectional mode completes the fixed bounding box of the manual path, stops at exactly 100% target coverage and crops to the target range
  - Received frames tolerate fixed bars, hover overlays and large shifts through robust registration
  - The frame ring is isolated from the selection so the accent-color border is never captured; the editor repaints with no zoom ghosting

- **OCR & translation**
  - Recognizes text in the selection and translates it; Translation result under Settings → Translation offers two modes: Result window (original / translation side-by-side window) and Overlay on image (draws the translation directly over the original text in the screenshot, sampling the background color and scaling / wrapping to fit)
  - The Result window mode shows a Retry button when translation fails, so the window no longer needs to be closed and reopened
  - Recognition uses the engine built into Windows and is fully offline, with Auto / Chinese / English modes and automatic English engine selection for pure-English content; OCR also returns per-line pixel rectangles for overlay positioning
  - Translation uses the built-in Baidu Translate API with bundled credentials by default
  - Under Settings → Translation you can switch to DeepL with your own API Key; both providers support Test translation

- **Live Translate**
  - Opened from the Quick menu or tray Tools → Live Translate, showing beside the Quick menu with content margins matching the Image basket / Recording roll; supports Auto Detect / Chinese / English source and Chinese / English target, and translates automatically after typing pauses
  - A small input box on top and a large result box directly below with only a small gap; the bottom bar switches source (Auto Detect / Chinese / English) and target (Chinese / English) on the left, and after a successful translation a Copy button appears on the right while the bar keeps its space so the layout does not jump

- **Convert to PDF**
  - The Quick menu and tray Tools → Convert to PDF open a window containing only the drop zone, log and bottom completion count (the tray entry only opens the window and does not accept drops), with content margins matching the Image basket / Recording roll; clicking the drop zone picks files with the app folder as the default directory and no file-type restriction
  - Drop files onto the window or directly onto the Quick menu entry to create a same-name PDF beside the source file; duplicate names get a numeric suffix, conversion runs on a background thread, and dropping onto the Quick menu neither opens the window nor raises a notification
  - Supports images, plain text / logs / code, HTML and Markdown; Markdown supports multi-level nested lists, nested blockquotes, definition lists, aligned tables with automatic column widths, task lists, footnotes renumbered and collected at the end, reference / auto links, image alt placeholders, strikethrough, escapes and hard / soft line breaks, with common formulas converted to readable math; code blocks support C/C++ / Python / Shell / JSON syntax highlighting; under the built-in default style there is no language bar and long blocks split naturally, while custom CSS keeps the language label and moves code blocks that fit on one page together with their heading
  - When no CSS is specified the built-in Typora (GitHub theme) style is used: Open Sans + Microsoft YaHei body, Lucida Console code, light gray h1/h2 bottom rules, unbordered quote bars, light-gray table headers and zebra rows, bullet-less task checkboxes, gray superscript footnote markers and small gray footnotes with ↩; table columns size to content, failed images show no placeholder, and definition lists render as plain paragraphs like Typora; internal Markdown links `[title](#anchor)` in the table of contents and body text jump to the matching heading
  - PDF uses A4 and 96 DPI; the built-in default style uses Typora page margins (about 18.4 mm left/right, 6 mm top, 10 mm bottom) and no page numbers; custom CSS defaults to 12 mm margins (overridable by `@page margin`) with Page / Total at bottom right; Markdown / HTML / plain text and the built-in DOCX fallback generate PDF outline bookmarks from heading levels and write document title and creator metadata
  - Office documents try LibreOffice headless first and Microsoft Office COM next: Word export includes heading outline bookmarks, document properties, structure tags and bitmap fallback for missing fonts; DOCX preprocessing removes unrecognized `\*` format switches and locks valid cached REF / NOTEREF / PAGEREF fields to preserve WPS cross-reference superscripts; when neither is available, a built-in parser fallback is used; unconvertible files write a failure reason to the log
  - CSS style is configured under Settings → File conversion: CSS is unset by default (shown as Not selected) and the built-in Typora style is used, with Reset / Choose CSS / Open in Folder actions (Reset returns to Not selected; Open in Folder opens the current CSS file folder and prompts with a dialog when unset); conversion reads the chosen CSS → pdf.css beside the source file → the built-in Typora default style in order; the app no longer ships documents/pdf.css and packaging and the installer no longer distribute a documents folder

- **Built-in recording**
  - Default `Ctrl + Alt + R`, customizable in Settings; press again while recording to stop
  - Supports a window, custom region or the full screen, with dragging and eight-direction resizing
  - Frames come from DXGI Desktop Duplication and are encoded as H.264 through Media Foundation, preferring GPU hardware encoding and only encoding changed frames, into an MP4
  - Records system audio (WASAPI speaker loopback, following the default playback device) and microphone, mixed into one AAC track
  - The floating bar offers elapsed time, pause / resume, cancel (discards and deletes the recording) and stop; neither the bar nor the frame is captured
  - Cancelling, success and failure raise no system notifications or tray balloons, while failures still show an error dialog
  - **Delayed recording**: both the selection toolbar and Settings → Recording set a 0–10 s delay (default 3 s; the stepper accepts manual input and minus / plus, out-of-range values show a warning); a large countdown appears in the center of the screen without blocking the mouse or stealing focus, and Esc or the record hotkey cancels it
  - **Replay recording**: off by default; enable it in its own Replay card under Settings → Recording, where frame rate (12 / 15 / 24 / 30 FPS, default 12) and quality (Standard / HD / Ultra HD, default HD) can be selected and changes rebuild the background buffer immediately while enabled; it keeps the last minute of screen and audio in memory (max side 1920, nothing written to disk); choose 10 s / 30 s / 1 min from the Quick menu popup or tray Tools → Replay to save an MP4 of that recent duration (`Replay_yyyyMMdd_HHmmss.mp4`), saving whatever is available if the buffer is shorter; no system notifications, errors go to `data/error.log`; clicking the entry while off shows a dialog asking to enable it under Settings → Recording → Replay
  - **GIF recording**: default hotkey `Ctrl+Alt+2` (also in the Quick menu and tray Tools → GIF recording); pick a window / region / full screen, with delay countdown, pause / resume, cancel and stop; encoded as GIF89a with inter-frame transparency delta and local palettes, scaled down when the longest side exceeds 1280, then saved to `data/Captures` and collected into the Image basket, with animated playback in the built-in viewer

- **Tray control**: Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, auto pop-up rope, clipboard image/text collection, auto-hang, Usage mode (All on / All off / Rope only / Quick menu only / Launch menu only / Rope + Quick menu / Rope + Launch menu / Quick menu + Launch menu, synced with Settings in real time), Settings…, More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Tools (Collage / Color picker / GIF recording / Replay submenu: 10 s / 30 s / 1 min / Live Translate / Convert to PDF), Exit LumoDock.

- **Multi-monitor**: monitor selection (follow mouse or fixed), panels shown on the monitor under the cursor, auto-collapse at the top, click-through.

---

## 3. Project Structure

### 3.1 Directory layout

```
LumoDock/
├── main.cpp              Entry: font (system size +2px), single-instance lock, state loading,
│                         UI translation by setting, light/dark mode init, start controller
├── app.h / app.cpp       Desktop controller (AppController): assembles modules, handles
│                         actions, listens to clipboard, binds tray/settings/hotkeys, update scheduling
├── system/               Windows platform capability wrappers
│   ├── win32.h/.cpp      Global hotkey (RegisterHotKey, custom combinations), monitor info,
│   │                     topmost/click-through window, native window dragging, cursor position,
│   │                     foreground-window detection, high-DPI coordinate conversion,
│   │                     long-screenshot WheelBridge and UI Automation
│   ├── clipboard.h/.cpp  Clipboard read/write: image, text, file references, own-format marker
│   ├── ocr.h/.cpp        OCR: calls the OCR engine built into Windows (fully offline)
│   ├── screencapture.h/.cpp Screen capture: DXGI Desktop Duplication
│   ├── audiocapture.h/.cpp  Audio capture: WASAPI system loopback and microphone enumeration / per-device capture
│   └── comptr.h          COM smart pointer wrapper
├── core/                 Core business logic
│   ├── state.h/.cpp      State persistence: settings, UI language, light/dark mode, accent color,
│   │                     text rendering, card size, opacity, show/hide delays, search-clearing behavior,
│   │                     global hotkeys (rope / capture / record / picker / GIF recording), recording options (fps / quality /
│   │                     cursor / system audio / microphone / save folder / delay), Replay options (switch / fps / quality), quick-menu visibility and position /
│   │                     delays, launch-menu position / delays / icon size / shortcut order, auto-cleanup switch
│   │                     and image/text/recording/color-history limits, OCR/translation settings, paths,
│   │                     favorites and color history in split JSON files under data/
│   ├── scrollstitcher.h/.cpp Expandable long-screenshot canvas, robust pixel registration,
│   │                     movement priors, precision refinement and content-coordinate coverage
│   ├── image.h/.cpp      Image read/validation, thumbnail generation, pixel fingerprint (dedup)
│   ├── gallery.h/.cpp    Collection management: rope items + collected list and image favorites,
│   │                     shared items managed with QSharedPointer
│   ├── texts.h/.cpp      Text notes data source and favorite states
│   ├── capture.h/.cpp    Capture pipeline: folder scan, clipboard collection, dedup,
│   │                     manual import, inbox copy management
│   ├── recorder.h/.cpp   Screen recording: DXGI Desktop Duplication capture + Media Foundation H.264 / AAC MP4 output;
│   │                     GifRecorder GIF capture, ReplayBuffer keeps the last minute in memory at the chosen fps / quality and encodes an MP4 on save
│   ├── gifencoder.h/.cpp GIF89a encoder: inter-frame transparency delta, median-cut local palettes and LZW compression
│   ├── translate.h/.cpp  Online translation: built-in Baidu Translate and DeepL API (per-provider credentials, chunked requests)
│   └── updater.h/.cpp    Update check: request latest GitHub release, version compare,
│                         download installer (Qt Network)
├── ui/                   UI layer
│   ├── themes.h/.cpp     Five themes (Classic Silver / Linen / Porcelain / Soft Color / Graphite),
│   │                     plus UiMode light/dark (follow system / light / dark) and Accent colors
│   ├── shelf.h/.cpp      Rope main window: topmost transparent strip, auto expand/collapse at
│   │                     the edge, click-through areas, card overlap layout, size/opacity/show/hide delays
│   ├── card.h/.cpp       Single image card: click to copy, double-click to open, long-press to edit,
│   │                     context menu, drag
│   ├── viewer.h/.cpp     Built-in viewer: ←/→ browsing, wheel zoom, 0 to reset, drag pan
│   ├── panels.h/.cpp     Image basket + text notes + recording roll + color history + collage (rounded panels, favorites modes, thumbnails, three-column color cards, regular and artistic collages)
│   ├── record.h/.cpp     Recording UI: selection toolbar (window / region / full screen, audio toggles, delay),
│   │                     center-screen countdown (RecordCountdown), floating bar, recording frame
│   ├── texttools.h/.cpp  OCR and translation result window (original / translation side by side, retry on failure)
│   ├── livetranslate.h/.cpp Live Translate window (source / target language, translate while typing, copy result)
│   ├── pdfconvert.h/.cpp Convert to PDF window and background conversion thread (images, text, HTML, Markdown, Office / DOCX)
│   ├── pdfdocument.h/.cpp PDF document rendering (Markdown / HTML / plain text → HTML → PDF, bookmarks, metadata, pagination optimization, clickable TOC links and built-in Typora-style default style)
│   ├── settings.h/.cpp   Settings: Features / Recording / Translation / File conversion / Shortcuts / Appearance / Data / Other / About
│   │                     as nine independent pages (left navigation, separate scrolling per page; Features page grouped into cards)
│   ├── screenshot.h/.cpp Multi-monitor capture and annotations: window detection, custom selection, selection adjustment,
│   │                     eight-handle free resizing / rotation / dragging, three-axis long screenshots, editor canvas, OCR/translation, pinning
│   ├── colorpicker.h/.cpp Desktop color picker and draggable result card
│   ├── dialog.h/.cpp     Unified themed dialogs (information / warning / confirmation / text input / file selection)
│   ├── sidedock.h/.cpp   Quick menu sliding out from the left/right screen edge (with Replay 10 s / 30 s / 1 min popup)
│   ├── launchdock.h/.cpp Launch menu sliding out from the left/right screen edge (grid, drag-and-drop add, right-click remove, long-press reorder, icon size)
│   └── tray.h/.cpp       System tray menu and switches
├── tests/                Long-screenshot stitching and state-split tests (standalone .pro and test sources)
├── docs/                 Project website (static, can be hosted on GitHub Pages)
│   ├── index.html        Home page: feature overview and download entry
│   ├── guide.html        User guide: installer/portable, operations
│   ├── style.css         Site styles
│   ├── site.js           Page interactions
│   ├── i18n.js           Chinese/English copy and language switch
│   ├── app.png           Site icon and header logo
│   ├── promo-rope.png    Promo image: rope and hover preview (top of README)
│   ├── promo-dock.png    Promo image: quick menu and launch menu
│   ├── promo-capture.png Promo image: region capture and annotations
│   ├── promo-panels.png  Promo image: image basket, text notes and color history
│   ├── promo-collage.png Promo image: collage
│   ├── promo-record.png  Promo image: screen recording, GIF recording and recording roll
│   └── promo-settings.png Promo image: settings and rope styles
├── update-log/           Release notes per version (v1.0.0 – v2.0.1, Chinese and English)
├── build.bat             Release build script (lrelease + qmake + mingw32-make)
├── installer.bat         One-click packaging with installer (runs package.ps1 -Installer)
├── package.ps1           Packaging script (installer and portable build)
├── installer/            Installer build script (Inno Setup 6)
│   ├── LumoDock.iss      Installer script: wizard, desktop icon, auto-start, install path selection
│   └── languages/Chinese.isl Chinese wizard language file
├── LICENSE.md            License (GNU GPL v3.0)
├── resources.qrc         Resource manifest (app.ico)
├── app.ico               Application icon (multi-size ICO: 16 / 20 / 24 / 32 / 40 / 48 / 64 / 128 / 256)
├── app.png               Icon source (256×256 PNG, used to generate the multi-size app.ico)
├── translations/         UI translations (Qt Linguist project)
│   ├── LumoDock_en.ts    English translation source
│   └── LumoDock_en.qm    Compiled translation loaded at runtime
└── LumoDock.pro          qmake project file (core/gui/widgets/network, RC_ICONS, TRANSLATIONS, .qm copy)
```

### 3.2 Three-layer architecture

- **System layer `system/`**: interacts with Windows capabilities — hotkeys, monitors, clipboard, window effects and window detection, native window dragging, OCR, screen and audio capture. Typical types: `Win32`, `Clip`, `SystemEvents`, `Ocr`, `ScreenCapture`, `AudioCapture`.
- **Core layer `core/`**: UI-independent business logic and data — state, collections, capture, dedup, recording encoder, translation, updates. Typical types: `StateStore`, `Gallery`, `TextCollection`, `CapturePipeline`, `ImageContent`, `Recorder`, `Translator`, `UpdateChecker`.
- **UI layer `ui/`**: all visible windows and widgets, interactions and appearance. Typical types: `ShelfWindow`, `ShotCard`, `ImageViewer`, `PanelWindow`, `BasketWindow`, `TextsWindow`, `RecordingsWindow`, `ColorHistoryWindow`, `CollageWindow`, `PdfConvertWindow`, `LiveTranslateWindow`, `RecordOverlay`, `RecordBar`, `ScreenshotOverlay`, `TextToolsWindow`, `SettingsDialog`, `ColorPickerOverlay`, `ColorPickerResult`, `AppDialog`, `SideDock`, `LaunchDock`, `TrayController`.
- **Dependency direction**：`ui → core → system`; `core` does not depend on the UI, which keeps it reusable and testable.
- **Assembly hub**：`AppController` (`app.cpp`) glues the three layers together — it owns the module instances, wires "UI action → business handling" through signals/slots, and listens to the system clipboard, global hotkeys and update results.

### 3.3 Key design points

- **Shared item model**：`Gallery` uses `QSharedPointer<CaptureItem>` so the "rope" and "collected" lists share the same objects; cards and the built-in viewer can safely extend an item's lifetime, avoiding dangling pointers.
- **Clipboard echo prevention**：images written back to the clipboard carry a "LumoDock own format" marker, so the collector skips its own writes; a pixel fingerprint (sampled SHA-256) is used for image deduplication.
- **Atomic persistence**: settings, text notes, image paths, recording paths and color history are stored separately in `config.json`, `texts.json`, `image_paths.json`, `recording_paths.json` and `color_history.json` with atomic `QSaveFile` writes; legacy `state.json` migrates automatically on first launch.
- **Card overlap layout**：the rope lays cards out with overlap as needed within the container width (each card advances by a bounded distance), so the whole row fits the visible width without horizontal scrolling; changing card size recomputes the rope height.
- **Built-in viewer**：`ImageViewer` is a fixed-size window that browses images in the same folder in order, zooms with the wheel, resets with `0`, pans when zoomed, and shows the file name, zoom and index in its bottom bar.
- **Panel pre-creation & multi-monitor placement**: basket, text notes, recording roll and color history are pre-created; only one panel is shown at a time and is positioned on the monitor under the cursor.
- **Region capture, long screenshots & OCR/translation**: annotations cover rectangle / ellipse / arrow / dashed arrow / line / pen / text / sticker / mosaic and support dragging, rotation, wheel scaling and eight-handle free resizing (rotated-frame aware; text stores independent X/Y stretch). Mosaic offers rectangle / circle / smudge ranges with seven effects, and stickers come from 12 built-ins or "My stickers". Long screenshots offer Vertical / Horizontal / Omnidirectional, target-box completion, UI Automation fallback and a ghost-free zooming editor. The same canvas is reused by `ImageViewer` as an image edit mode that overwrites the original file. `Ocr` returns each line with a pixel rectangle; `Translator` results are shown in `TextToolsWindow` (with retry on failure) or, in Overlay on image mode, drawn over the matching original text boxes; `LiveTranslateWindow` reuses `Translator` for Live Translate; `PdfConvertWindow` converts images / text / Office / DOCX to PDF on a worker thread.
- **Built-in recording**：`RecordOverlay` picks a window / custom region / full screen with toolbar toggles for system audio and microphone; `Recorder` captures frames on a worker thread through DXGI Desktop Duplication and encodes H.264 / AAC into MP4 via Media Foundation, encoding only changed frames, with WASAPI loopback system audio (following the default playback device) mixed with the microphone into one track; `RecordBar` offers elapsed time, pause/resume, cancel and stop, where cancel silently deletes the recording; the bar and recording frame are excluded via `SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`; cancelling, success and failure raise no system notifications or tray balloons.
- **Delayed & replay recording**: the `RecordOverlay` toolbar and Settings → Recording share `RecordDelaySec` (0–10 s, default 3 s); after clicking start, `RecordCountdown` shows a large translucent countdown in the center of the screen (transparent to mouse input, no focus stealing; Esc or the record hotkey cancels), and encoding starts when it ends. With Replay enabled under Settings → Recording, `ReplayBuffer` keeps the last minute of frames (JPEG, 12 fps, max side 1920) and mixed PCM in memory without writing to disk; choosing 10 s / 30 s / 1 min from the Quick menu popup or tray Tools → Replay crops the buffer to that duration and encodes `Replay_yyyyMMdd_HHmmss.mp4` on a worker thread, saving whatever is available if the buffer is shorter; Replay raises no system notifications, logs errors to `data/error.log`, refreshes the Recording roll and rope badge and participates in auto-clean.
- **Usage modes**: the Usage mode dropdown under Settings → Features → General (styled like the Collage layout picker) and the tray Usage mode submenu both offer eight presets — All on / All off / Rope only / Quick menu only / Launch menu only / Rope + Quick menu / Rope + Launch menu / Quick menu + Launch menu — syncing the rope auto-popup, Quick menu and Launch menu position switches in one click and resolving same-side conflicts when both side menus are opened; check states stay in sync in real time, and tray submenus center vertically relative to the parent menu and stay inside the screen's available area.
- **Recording roll**: `RecordingsWindow` scans the recording folder and decodes/caches first-frame thumbnails; favorite paths are stored separately in `recording_paths.json` and removed with the recording.
- **Collage**: `CollageWindow` manages imported images on the left (file picker, drag-and-drop and drag reordering) and offers Regular (vertical / horizontal / 3×3 / 2×2) and Artistic (large-left / large-top / dual waterfall / circular / framed / diagonal / montage / ring) layouts on the right, opened from a popup picker with vertical as the default; the preview supports dragging individual images and wheel zoom, applied to both copy and save; the image gap uses a manual-input minus/plus stepper; copying to the clipboard renders and encodes on a worker thread, and results can be saved as PNG.
- **Hover image preview**：pause the pointer over a rope image to show a larger preview below it; the preview is transparent to mouse input, so copying, opening and dragging still work normally. It can be toggled immediately under Settings → Features → Preview images on hover and is stored as `HoverPreview`.
- **Quick menu and Launch menu**: `SideDock` slides out from the left / right screen edge with thirteen entries — Image basket / Text notes / Recording roll / Color history / Collage / Region capture / Screen recording / GIF recording / Replay / Color picker / Live Translate / Convert to PDF / Settings — and visible items are configurable (Replay opens a 10 s / 30 s / 1 min picker beside the button) and files dropped onto it are converted to PDF; `LaunchDock` arranges shortcuts from `data/LaunchShortcuts` in a grid with no scrollbar and expands columns to the right when one column is full, supporting the bottom + button for picking or dropping shortcuts, right-click removal, long-press drag reordering (persisted in `LaunchDockOrder`), four icon sizes and independent show / hide delays; both menus offer Left / Right / Both / Off positions, defaulting to Launch menu on the left and Quick menu on the right, and a position conflict asks for confirmation and turns the other menu off.
- **Color picker and history**: each confirmed pick stores a unique HEX value in `color_history.json`, merges duplicates at the top, records first/last UTC timestamps and favorites, and defaults to a 500-color auto-clean limit. The three-column panel uses gold bottom-right stars, on-demand scrolling with reserved width, and puts Clear color history under Settings → Data.
- **Desktop color picker**: open from the quick menu or tray "Tools → Color picker" to capture the desktop at full brightness with a pixel magnifier and complete HEX / RGB values; left-clicking shows a draggable result card at the bottom-right of the current screen with separate Copy HEX and Copy RGB actions, and Esc or right-click cancels. Copied values carry the app's own marker so Text notes does not collect them twice.
- **Tray Tools menu**: the tray context menu provides a Tools submenu with Collage, Color picker, GIF recording, a Replay submenu (10 s / 30 s / 1 min), Live Translate and Convert to PDF (opens the window only); the More submenu contains Region capture, Start recording, Open collection folder and Clear the rope keeping files.
- **Custom hotkeys with rollback**: show/hide, capture, recording, color picker and GIF recording shortcuts can be edited or cleared; failed registration rolls back.
- **UI language**: the UI language is stored as `Language` in `config.json` (default `system`, following the OS locale); switching it in Settings restarts the app.
- **Translation APIs**：the API bundled with LumoDock is Baidu Translate, with a default appid and secret key (`builtinTranslateAppId` / `builtinTranslateKey` in `state.h`) used automatically when the saved config is empty. Settings → Translation can switch between Baidu Translate and DeepL and configures Translation result (`TranslateOverlay`) and CSS style (`PdfCssPath`, under Settings → File conversion); Baidu shows appid and secret key, while DeepL shows an API Key and automatically selects the Free or Pro endpoint from the `:fx` suffix. The note below clearly states that the bundled account is only for Baidu Translate.
- **Light/dark mode, accent color & text rendering**：`UiMode` offers follow system / light / dark (follow system reads the Windows app mode); windows, self-drawn cards, menus and all information / warning / confirmation / input / file-selection dialogs use the unified themed UI and pick colors per mode. `Accent` supplies the theme color plus strong / soft-selection / selected-text variants used by buttons, list selection and hover, the settings sidebar, tray menu and dialog buttons, deriving contrast colors for light and dark modes automatically. Both refresh the whole UI immediately when changed in Settings, no restart; text rendering has two levels — "smooth" (default, no hinting + grayscale antialiasing) and "sharp" (full hinting, strokes snapped to pixels) — applied instantly.
- **Auto cleanup & limits**: image (200), text notes (500), recordings (100) and color history (500) limits; oldest non-favorites are removed first.
- **Settings layout**：a fixed-size window split into two columns — left navigation switches directly among nine independent Settings pages (Features / Recording / Translation / File conversion / Shortcuts / Appearance / Data / Other / About), while the right-side `QStackedWidget` shows one page at a time and each page has its own scroll area; the Features page is grouped into General / Rope / Quick menu / Launch menu / Clipboard / Auto cleanup, each with its own title and card; content-area buttons are self-drawn rounded buttons with unified accent hover / pressed highlights; changing light/dark mode preserves the current page, window position and scroll position.
- **Data backup & restore**: export / import use asynchronous PowerShell zip packing and extraction with inline progress; import overwrites settings and data and offers a restart; restore-default preserves images, image favorites, text notes, recording favorites and color history.
- **Storage usage & data maintenance**: scan separates actual images, `texts.json` size, recording files, and Config & other (`config.json`, path indexes, `color_history.json`, logs); Settings → Data includes Clear color history.
- **Launch at startup**：the Settings switch reads/writes the current user's registry key `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`; installer and portable builds share the same state.
- **In-app update**：`UpdateChecker` requests this repository's latest release JSON, compares versions segment by segment, prefers an exe whose asset name contains `Setup`, downloads it to a temp folder and then launches the installer; it checks silently about 4 seconds after startup (controlled by `autoCheckUpdate`, enabled by default).
- **Single instance & fault tolerance**：`QLockFile` guarantees a single instance and stale locks left by a crash can be cleaned up; startup failures are written to `data/error.log`.

---

## 4. Build & Run

**Requirements**

- Qt 6 (**Widgets + Network** modules), a C++17 compiler (MSVC or MinGW; MSVC is built with `/utf-8`)
- Windows 10 / 11 64-bit
- Building the English UI needs Qt Linguist tools (`lrelease`) to generate `.qm` (a ready-made `LumoDock_en.qm` is already included)

**Build steps**

```bash
# Open LumoDock.pro in Qt Creator, pick a kit and build/run; or build from the command line:
qmake LumoDock.pro
make          # MinGW: mingw32-make; MSVC: nmake / jom
```

**Translations**

- The English UI is compiled from `translations/LumoDock_en.ts` into `LumoDock_en.qm` (`lrelease LumoDock_en.ts`).
- The project configures `TRANSLATIONS` and a post-build copy step: the `.qm` is copied to `translations/` next to the build output and loaded at runtime according to the `Language` setting; without the `.qm` the UI falls back to the default Chinese UI.
- Qt's base-module `qtbase_zh_CN.qm` is also copied to `translations/` next to the build output, so standard dialog buttons (QMessageBox etc.) show Chinese text.

**Runtime directory layout**

- State and data: `data/config.json` (settings), `data/texts.json` (text notes), `data/image_paths.json`, `data/recording_paths.json`, and `data/color_history.json`
- Image inbox：`data/Captures/` next to the program (copies of collected and manually imported images)
- Recording folder：default `data/Recordings/` (changeable under Settings → Recording)
- Launch menu shortcuts：`data/LaunchShortcuts/` next to the program (added or removed in the app by dragging / picking)
- UI translation：`translations/LumoDock_en.qm` and `translations/qtbase_zh_CN.qm` next to the program
- PDF layout style: CSS is unset by default and uses the built-in Typora style; choose a custom CSS under Settings → File conversion or place `pdf.css` beside the file to convert so it applies automatically
- Error log：`data/error.log` (hotkey registration failures, update errors, etc.)

**Release, website & update**

- Windows installers (`LumoDock-<version>-x64-setup.exe`) and portable archives (`LumoDock-<version>-win64.zip`) are published via GitHub Releases; the in-app updater reads that release, downloads the installer and launches it.
- `docs/` is the accompanying project website (home page + user guide, Chinese/English switch); it is fully static and can be hosted directly, e.g. on GitHub Pages.

**Shortcuts & operations**

- **Show / hide the rope**: default `Ctrl+Alt+T` (changeable in Settings → Shortcuts), or the tray context-menu Show/hide item.
- **Tray icon**: single-click opens / closes Settings (it no longer toggles the rope); right-click opens the full tray menu.
- **Region capture**: `Ctrl + Alt + S` (default, customizable in the app; also available from tray "More → Region capture…"); hovering detects a window, clicking confirms the whole window, and pressing and dragging creates a custom region; includes selection adjustment, annotations (draggable after drawing), undo/redo, long screenshots, OCR and translation, saving, and screen pinning; completed captures go to the clipboard and are collected according to settings.
- **Recording**: `Ctrl + Alt + R` (default, customizable in the app; also available from tray "More → Start recording…"); pick a window / custom region / full screen to start, and press the hotkey again while recording to stop; the selection toolbar sets a 0–10 s delay with a large countdown in the center of the screen before recording starts; the floating bar supports pause/resume, cancel (discards and deletes the recording) and stop, and can be dragged anywhere; the tray item switches to Stop recording while recording.
- **Replay recording**: enable Replay first in its own card under Settings → Recording (off by default; frame rate 12 / 15 / 24 / 30 FPS and quality Standard / HD / Ultra HD can be selected and apply immediately; keeps the last minute in memory); click Replay in the Quick menu and pick 10 s / 30 s / 1 min from the popup, or use tray Tools → Replay with the same durations, to save the recent clip and audio to the recordings folder (`Replay_yyyyMMdd_HHmmss.mp4`); if less footage is buffered, whatever is available is saved.
- **Open an image**: double-click a card to use the built-in viewer (← / → in the same folder, wheel zoom, `0` to reset, Esc to close, round buttons to rotate ±90°).
- **Copy / edit**: click to copy; long-press or right-click → "Edit" opens the system default image editor; the pencil button inside the viewer uses the built-in annotation editor and overwrites the original image.
- **Image basket**: fixed 6 per row; search by name (return to top or keep selection when cleared), favorite/batch-favorite and enter favorites-only mode, right-click rename, open folder, copy to clipboard, open with the system editor, hang/take off the rope, double-click preview, rubber-band or Ctrl/Shift multi-select, delete.
- **Text notes**: search (return to top or keep selection when cleared), full-text view, copy, rubber-band multi-select, favorite/batch-favorite and enter favorites-only mode, "delete selected".
- **Recording roll**: open from the rope or tray; six first-frame thumbnails per row, search, multi-select, playback, favorites and deletion.
- **Collage**: open from tray "Tools → Collage" or the quick menu; import images, choose a layout, drag images in the preview to adjust their position, zoom with the wheel, copy to the clipboard or save as PNG.
- **Color picker and color history**: default `Ctrl + Alt + 1`, also available from the quick menu or tray "Tools → Color picker"; the result card copies HEX / RGB, and the Color history panel shows three-column cards with search, favorites and deletion.
- **Live Translate**: open from the Quick menu or tray "Tools → Live Translate"; a small input box on top and a large result box directly below with only a small gap; the bottom bar switches source (Auto Detect / Chinese / English) and target (Chinese / English) on the left, translation runs automatically after typing pauses, and the Copy button appears on the right of the bottom bar after a successful translation.
- **Convert to PDF**: click the Quick menu's Convert to PDF entry or tray "Tools → Convert to PDF" (opens the window only) to open a window, then click the drop zone or drop files into it; files can also be dropped directly onto the Quick menu entry for background conversion, producing a same-name PDF beside the source file; CSS style is unset by default and uses the built-in Typora-style layout, and can be chosen or opened in its folder under Settings → File conversion.
- **Quick menu and Launch menu**: slide out when the pointer reaches the left / right screen edge; configure the Quick menu's visible items, position and delays under Settings → Features → Quick menu; configure the Launch menu's position, show / hide delays, icon size and Remove all shortcuts under Settings → Features → Launch menu; use the bottom + button to pick or drop shortcuts, right-click to remove and press-and-hold to reorder.
- **Settings / theme / language**: click the tray icon, or use tray "Settings…" or the gear button on the rope to open nine independent pages (Features / Recording / Translation / File conversion / Shortcuts / Appearance / Data / Other / About):
  - Appearance: light/dark theme (follow system / light / dark), accent color, rope style, card size / rope opacity
  - Features: General (launch at login, UI language, text rendering, after clearing search, Usage mode), rope, quick menu, launch menu, clipboard, auto cleanup and the image / text / recording / color-history limits
  - Recording, Translation and File conversion: recording options (including Delay) and an independent Replay card (switch, frame rate and quality), recognition language, translation provider / Translation result, and the PDF CSS style (two-row secondary layout with a usage hint; unset by default with the built-in Typora style, supporting Reset, Choose CSS and Open in Folder)
  - Shortcuts: the rope / region capture / recording / color picker / GIF recording hotkeys can be edited or cleared
  - Other: restore default settings
- **Data management**: Storage scan, async backup/import, data-folder access, clear unrelated images/videos, clear image basket / text notes / recording roll / color history; restore defaults under Other.
- **Tray management**: single-click opens / closes Settings; the context menu contains Show/hide, Image basket…, Text notes…, Recording roll…, Color history…, collection switches, auto pop-up, auto-hang, Usage mode (eight presets synced with Settings), Settings… (always opens it), More (Region capture… / Start recording… / Open collection folder / Clear the rope keeping files), Tools (Collage / Color picker / GIF recording / Replay with 10 s / 30 s / 1 min submenu / Live Translate / Convert to PDF), Exit LumoDock.
