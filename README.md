# ☆ Ultrahand Overlay (HOS 16.0.0+)

[![platform](https://img.shields.io/badge/platform-Switch%201%20%7C%202-898c8c?logo=C++.svg)](https://gbatemp.net/forums/nintendo-switch.283/?prefix_id=44)
[![language](https://img.shields.io/badge/language-C++-ba1632?logo=C++.svg)](https://github.com/topics/cpp)
[![GPLv2 License](https://img.shields.io/badge/license-GPLv2-189c11.svg)](https://www.gnu.org/licenses/old-licenses/gpl-2.0.en.html)
[![Latest Version](https://img.shields.io/github/v/release/ppkantorski/Ultrahand-Overlay?label=latest&color=blue)](https://github.com/ppkantorski/Ultrahand-Overlay/releases/latest)
[![GitHub Downloads](https://img.shields.io/github/downloads/ppkantorski/Ultrahand-Overlay/total?color=6f42c1)](https://somsubhra.github.io/github-release-stats/?username=ppkantorski&repository=Ultrahand-Overlay&page=1&per_page=300)
[![HB App Store](https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/ppkantorski/Ultrahand-Overlay/main/.github/hbappstore.json&label=hb%20store&color=6f42c1)](https://hb-app.store/switch/UltrahandOverlay)
[![GitHub issues](https://img.shields.io/github/issues/ppkantorski/Ultrahand-Overlay?color=222222)](https://github.com/ppkantorski/Ultrahand-Overlay/issues)
[![GitHub stars](https://img.shields.io/github/stars/ppkantorski/Ultrahand-Overlay)](https://github.com/ppkantorski/Ultrahand-Overlay/stargazers)

**Ultrahand Overlay** is a scriptable overlay menu for the Nintendo Switch and Nintendo Switch 2. It opens with a hotkey from any game or application and comes with its own command language for managing files, configs and system settings.

[![Ultrahand Logo](.pics/banner.gif)](https://gbatemp.net/threads/ultrahand-overlay-the-fully-craft-able-overlay-executor.633560/)

It is built on [libultrahand](https://github.com/ppkantorski/libultrahand), a fork of [libtesla](https://github.com/WerWolv/libtesla), and replaces Tesla Menu directly. On Switch 1, Tesla overlays (`.ovl`) work too; on Atmosphère 1.10.0 and newer they have to be built with a recent libnx. Switch 2 has no Tesla overlays: only ones built with libultrahand run there.

---

## Screenshots

![Slideshow](.pics/slideshow.gif)

---

## Features

### For Users
- Opens from any game with a hotkey or a swipe, without suspending the game
- Launch and manage overlays and packages, each with its own key combo if you like
- Install and run community packages from [Ultrahand Packages](https://github.com/ppkantorski/Ultrahand-Packages)
- Change the volume, backlight, Airplane Mode and other system settings on the fly, with a master volume that can apply in handheld only, docked only or both (up to 150% on Switch 1, with the included audio patch)
- Live progress for downloads, copies and installs
- Touch works everywhere: scrolling, tapping, long-tap and swipes
- Home Shortcut: press `PLUS` (or tap the logo) in Settings to close Ultrahand and go HOME, or hold it for quick settings
- Tools for restoring defaults, restoring the root package, cleaning the system INIs, dot cleaning the SD card and syncing the time over NTP
- Layout options: packages listed under the overlays (Inline Packages), a single page, the root package first, or the pages swapped
- Translate overlay and package names with a `lang` folder next to them
- Themes and sound packs, with theme settings for the logo, text border, lines, selection highlight, versions and label colors
- Wallpapers: still `.rgba` and `.png` or animated `.uaw`, each with its own exposure, brightness, highlights, shadows, contrast, black point, saturation, vibrance, warmth, tint and transparency
    - [Wallpaper Designer](https://ppkantorski.github.io/Ultrahand-Wallpaper/) in the browser: crop, adjust and export `.rgba`, `.png` or animated `.uaw` wallpapers ready to copy over (448×720; click **Frame 448 × 720** under the preview for 672×1080 on Switch 2)
- Frosted Glass: a blurred live view of the game behind the menu instead of a flat background, with blur, darkness and color settings (on Switch 1, with a 6 MB or larger heap)
- Full color wallpapers and glass (on Switch 1, with a 10 MB heap; 4-bit color below that)
- Notifications: packages and other sysmodules or apps can send messages to the overlay with JSON `.notify` files, with an optional Switch 2 style
- Live notifications that change in place while they are shown, such as the progress of a transfer

There are more and more overlays built on [libultrahand](https://github.com/ppkantorski/libultrahand), and all of them can be launched and managed from Ultrahand:

| Overlay | Description | Creator(s) |
|---|---|---|
| [UltraGB](https://github.com/ppkantorski/UltraGB-Overlay) | Game Boy / GBC emulator running on top of any game | [ppkantorski](https://github.com/ppkantorski) |
| [Tetris](https://github.com/ppkantorski/Tetris-Overlay) | Tetris as an overlay | [ppkantorski](https://github.com/ppkantorski) |
| [sys-tune](https://github.com/ppkantorski/sys-tune) | Background music player | [HookedBehemoth](https://github.com/HookedBehemoth) |
| [Status Monitor](https://github.com/ppkantorski/Status-Monitor-Overlay) | Live CPU/GPU/RAM, temperature, battery and clock stats | [masagrator](https://github.com/masagrator) |
| [FPSLocker](https://github.com/ppkantorski/FPSLocker) | Custom FPS targets and display refresh rates for retail games | [masagrator](https://github.com/masagrator) |
| [sys-clk](https://github.com/ppkantorski/sys-clk) | Per-game CPU/GPU/memory overclocking and underclocking | [retronx-team](https://github.com/retronx-team) |
| [ovl-sysmodules](https://github.com/ppkantorski/ovl-sysmodules) | Turn system modules on and off and check memory use | [WerWolv](https://github.com/WerWolv) |
| [QuickNTP](https://github.com/ppkantorski/QuickNTP) | One-tap NTP time sync | [WerWolv](https://github.com/WerWolv) & [nedex](https://github.com/nedex) |
| [Fizeau](https://github.com/ppkantorski/Fizeau) | Color temperature, saturation, gamma and contrast | [averne](https://github.com/averne) |
| [NX-FanControl](https://github.com/ppkantorski/NX-FanControl) | Custom fan curve | [Zathawo](https://github.com/Zathawo) |

For more, see [Ultrahand Overlays](https://github.com/ppkantorski#ultrahand-overlays). To run on Switch 2, an overlay has to be built for it with libultrahand.

### For Package Devs
Packages are INI files that build their own menus. They can use:
- **Launch integration:** a key combo per package, hide/star state, and boot/exit hooks (`boot_package.ini` / `exit_package.ini`)
- **Overlay control:** launch overlays, run package sections, go back, exit to the menu
- **Dynamic UI:** toggles, sliders (with an icon, and a live start value such as the current volume or brightness), dropdowns, tables (written inline or loaded from a text file, with colored words such as `{#green}On{/}`), bold and italic (`{$bold}`, `{$italic}`) and colored words in headers and items, notifications (title, duration, alignment, icon), `set-footer`, and `refresh` for the page, theme or wallpaper
- **Status bar widget:** optional clock, temperature and battery
- **Translations:** a package's `lang/<language>.json` translates its text in Ultrahand's language. `/switch/.packages/lang/` does the same for the root package and the package names, and `/switch/.overlays/lang/` for the overlay names
- **Notifications:** `notify` / `notify-now` show a message from a script. Words can have a color, such as `{#green}Done{/}`, `{#FFAA00}Done{/}` or `{#FA0}Done{/}`, and be `{$bold}bold{/}` or `{$italic}italic{/}`. A `.notify` JSON file in `/config/ultrahand/notifications/` queues one. A file that waited more than 3 s before an overlay could show it (e.g. while a plain Tesla overlay was open on Switch 1) is dropped, unless it sets `"live": false`. With `"update": true` it can change while it is shown (see [NOTIFICATIONS.md](https://github.com/ppkantorski/libultrahand/blob/main/NOTIFICATIONS.md))
- **Placeholders:** values from INI, JSON, hex, list, file and time sources, hardware info (`{ams_version}`, `{hen_version}`, `{hos_version}`, `{title_id}`, `{build_id}`, `{ram_vendor}`, `{local_ip}`, `{airplane_state}`, `{hdr_docked_state}`, `{hdr_handheld_state}`, `{volume}`, `{master_volume}`, `{backlight}`, fuse data and more), plus math and string operations
- **Conditions:** `try:` blocks, checks such as `path_exists` and `matching_val`, `erista:` / `mariko:` / `nx:` / `ounce:` blocks (`nx` is Switch 1, `ounce` is Switch 2), version checks, and conditions for showing an item or a toggle's state
- **File operations:** copy, move, delete, rename, mkdir, touch, mirror, compare, flag, dot-clean
- **Download and extraction:** download with retry and unzip. The first download does a one-time NTP sync with `pool.ntp.org`, so SSL handshakes don't fail on a wrong clock
- **INI editing:** get/set values and keys, add/rename/remove sections and keys, bulk edits by pattern
- **JSON editing:** get/set values and keys
- **Hex editing:** by offset, swap, string, decimal, reversed decimal, custom pattern offset, and hex pattern replacement
- **Mod conversion:** `.pchtxt` to `.ips` or Atmosphere cheat format
- **One package for both consoles:** `;system=nx` or `;system=ounce` on an item or in the package's header shows it only where it works
- **Protected files:** deletes, moves, copies, downloads and unzips can't touch the console's own files, such as its installed games, saves, emuMMC and boot files
- **System modules:** start, stop and restart them, and check whether one is installed or running. On Switch 2 these are kaiHEN plugins, by name (`module restart sys-tune`)
- **System control:** reboot (on Switch 1 also to a Hekate boot entry, ini, UMS or payload), shutdown, sleep, Airplane Mode, HDR of the TV and of the console's screen (Switch 2), volume, master volume, backlight, region

The [Wiki](https://github.com/ppkantorski/Ultrahand-Overlay/wiki) has the full documentation.

### For Overlay Devs
Overlays built on [libultrahand](https://github.com/ppkantorski/libultrahand) get all of `libultra` and work closely with Ultrahand:

- **Same API as libtesla:** it takes libtesla's place in your project, and your `tsl::` code stays. libtesla itself has no Switch 2 version, so an overlay that uses it has to move to libultrahand to run there
- **Both consoles from one source:** `make` builds for Switch 1, `make ounce` for Switch 2
- **Faster rendering:** quicker drawing than libtesla, with more shape primitives
- **Bug fixes:** the title ID change foreground bug, the underscan bug and the screenshot transparency bug from stock libtesla are fixed
- **Touch:** proper scrolling, tap, long-tap and swipe handling (libtesla's touch support is limited)
- **Launch integration:** key combos, hide/star state, and boot/exit package hooks
- **Per-overlay themes:** a theme override for your overlay only
- **Per-overlay wallpapers:** your own wallpaper (still or animated `.uaw`), left out automatically when the heap is too small
- **Frosted glass:** the same blurred game background as Ultrahand, with the user's glass settings or your own
- **Status bar widget:** optional clock, temperature and battery
- **Translations:** text is translated when drawn, based on Ultrahand's language
- **Notifications:** `tsl::notification->show()` or `tsl::notification->showNow()` from overlay code, with text, font size, priority, duration, alignment and icon. `.notify` files left from while no libultrahand overlay ran are dropped instead of piling up
- **File and path utilities:** copy, move, delete, mkdir, wildcard matching and directory walking
- **Download and extraction:** curl downloads and zip extraction, with the same one-time NTP sync with `pool.ntp.org` on the first download
- **INI, JSON and hex utilities:** read and write INI files, JSON files and binary data
- **Mod conversion:** `.pchtxt` to `.ips` or Atmosphere cheat format
- **String utilities:** trim, split, format, version parsing, placeholders
- **Audio and haptics:** WAV playback with volume control, and rumble

See [libultrahand](https://github.com/ppkantorski/libultrahand) for the full documentation.

---

## Installation

> Pick the download for your console. The Switch 1 and Switch 2 files don't work on the other one.

### Switch 1

**Quick install (recommended):** download the latest [`sdout.zip`](https://github.com/ppkantorski/Ultrahand-Overlay/releases/latest/download/sdout.zip) and extract it to the root of your SD card. It has everything: nx-ovlloader, `ovlmenu.ovl`, language files, themes, sound packs and the folders they go in. Reboot, then open Ultrahand with the default hotkey (`ZL+ZR+DDOWN`) or any Tesla combo.

**Manual install:**

1. Download and install the latest [nx-ovlloader](https://github.com/ppkantorski/nx-ovlloader).
2. Put [`ovlmenu.ovl`](https://github.com/ppkantorski/Ultrahand-Overlay/releases/latest/download/ovlmenu.ovl) at `/switch/.overlays/ovlmenu.ovl`.
   > **Warning:** This replaces Tesla Menu if you have it installed.
3. Reboot, then open Ultrahand with the default hotkey (`ZL+ZR+DDOWN`) or any Tesla combo.

> If a package doesn't show up in the menu, try *Fix Bit Archive* in Hekate.

### Switch 2

1. Set up [kaiHEN](https://github.com/ouncebrew/kaihen) on your console. **(v1.0.0 or greater is required)**
2. Download the latest [`sdout-ounce.zip`](https://github.com/ppkantorski/Ultrahand-Overlay/releases/latest/download/sdout-ounce.zip) and extract it to the root of your SD card. It has the nx-ovlloader plugin, `ovlmenu.ovl`, language files, themes, sound packs and the folders they go in.
3. Boot into kaiHEN, then open Ultrahand with `ZL+ZR+DDOWN`, or by holding the `C` button for half a second.

Get Switch 2 builds only from the [Releases](https://github.com/ppkantorski/Ultrahand-Overlay/releases) page. Early test builds have been shared elsewhere; they are out of date and aren't supported.

On the first launch, Ultrahand creates `/config/ultrahand/` and a starter `package.ini` in `/switch/.packages/`. For community packages, see [Ultrahand Packages](https://github.com/ppkantorski/Ultrahand-Packages).

---

## Switch 2

Menus, packages, themes, wallpapers and settings work as on Switch 1. What is different:

- **HiDPI:** the overlay is drawn at 672×1080, 1.5 times Switch 1's 448×720, so text and icons are sharp on the 1080p screen. It is on by default (`hidpi` in `config.ini`), and turns itself off when there isn't enough memory for it
- **Wallpapers** can be 448×720 or 672×1080, still or animated. `extra/make_uaw.py --size 672x1080` makes an animated one
- **Hold C to Open:** hold the `C` button for half a second to open or close the overlay. A shorter press still does what it does on the system. Turn it off in Settings > Miscellaneous
- **Overlay Memory:** 32 to 64 MB, 48 MB by default. It is shared by nx-ovlloader, the open overlay and the picture on the screen, and changes without a restart
- **Overlays** have to be built for Switch 2 with libultrahand. Switch 1 overlays, Tesla ones included, are listed as unsupported and can't be opened
- **System modules** are kaiHEN plugins in `/kaihen/plugins/`, and packages address them by name instead of a title ID

Not available on Switch 2:

- Rebooting to Hekate or a payload; Reboot is a plain reboot
- The audio patch for a master volume above 100%
- Speedo and IDDQ readings in System Information

---

## Navigation

| Input | Action |
|---|---|
| `A` | Run the selected command |
| `MINUS` | Show and run single command lines (Script Overlay); tap to dismiss the front notification |
| Hold `MINUS` (~4s) | Turn API notifications on/off (when API Toggle Hotkey is on in Notification Settings) |
| Long-tap (touch) | Open the command line view, or overlay/package settings |
| `X` | Star an overlay or package |
| `Y` | Open overlay/package settings |
| `PLUS` | Open Ultrahand Settings from the main menu |
| `PLUS` or tap the logo in Settings | Close Ultrahand and go HOME; hold for quick settings (Home Shortcut) |
| `L` / `R` | Jump to the top / bottom of the list |
| `ZL` / `ZR` | Page up / down (hold to scroll fast) |
| `R` during a command | Stop the running command |
| `X` during a command | Hide the overlay and let the command finish |
| Swipe in from the edge | Open Ultrahand (instead of the key combo) |
| Hold `C` (Switch 2) | Open or close Ultrahand (Hold C to Open) |
| Tap a notification (touch) | Dismiss it |

---

## Settings Overview

Press `PLUS` on the main screen to open Settings.

- **Key Combo:** the hotkey that opens Ultrahand
- **Language:** the UI language (from `/config/ultrahand/lang/`)
- **Notifications:** how notifications behave, and API notification settings
  - Silence them, set the maximum number shown, turn the startup notification on or off, Switch 2 style
  - **Compact Size:** with Switch 2 style, notifications at about the size of the Switch 2's own (on by default on Switch 2)
  - Other sysmodules and apps can send notifications with `.notify` JSON files in `/config/ultrahand/notifications/`, filtered per app, with square RGBA icons (8 to 128 px)
  - **API Toggle Hotkey:** hold `MINUS` for about 4s to turn API notifications on or off
- **System:** device info, and Overlay Memory (4 / 6 / 8 / 10 MB, or more if set elsewhere; 32 to 64 MB on Switch 2)
  - **Tools** (next page): restore defaults, restore the root package, clean system INIs, dot clean the SD card, NTP time sync. Hold `A` to run one
- **Software Update:** check for and install updates from the overlay
- **Theme:** pick a theme from `/config/ultrahand/themes/`
  - **Theme Settings** (next page): uniform logo, dynamic logo, dynamic tables, text border, bottom line, divider lines, edge line, selection background / text / value, Switch 2 style
  - Version settings (Ultrahand version, overlay and package versions, clean version labels) and label colors
- **Sounds:** pick a sound pack from `/config/ultrahand/.sounds/`
- **Wallpaper:** set a background wallpaper (`.rgba`, `.png` or animated `.uaw`; 448×720 px, also 672×1080 on Switch 2; needs a 6 MB+ heap on Switch 1). Press `Y` to filter by all, videos or images
  - **Wallpaper Settings** (next page): light and color adjustments and transparency for the current wallpaper. Press `Y` on a slider to reset it
- **Frosted Glass** (6 MB+ heap on Switch 1): turn it on or off, blur, darkness, and either the theme's background color or your own RGB
- **Widget:** turn status bar items on or off:
  - Clock, SOC temperature, PCB temperature, battery
  - Backdrop, extended backdrop, border
- **Miscellaneous:**
  - **Input:** launch combos, swipe to open, Hold C to Open (Switch 2), Home Shortcut, stick navigation, button and touch haptics, hold duration
  - **Menu:** user guide, Inline Packages, Root Package First, Page Swap, Single Page, show hidden, show delete, show unsupported overlays, right side mode
  - **Features:** opaque screenshots, NTP sync for downloads, Master Volume (both, handheld or docked)

Overlays and packages can each get their own launch combo in their settings menu (`Y`).

---

## Writing Packages

A package is a folder in `/switch/.packages/<YOUR_PACKAGE_NAME>/` with a `package.ini` in it. A minimal example:

```ini
;title='My Package'
;version=1.0.0
;creator=YourName

[Copy Config]
copy /switch/.packages/package.ini /config/mypackage/

[Reboot to Hekate]
;hold=true
reboot hekate
```

The [Wiki](https://github.com/ppkantorski/Ultrahand-Overlay/wiki) documents the package format, every command, the placeholders and the command modes:

- **[Package Reference](https://github.com/ppkantorski/Ultrahand-Overlay/wiki/Package-Reference):** package layout, headers, pages, boot/exit hooks and options
- **[Command Reference](https://github.com/ppkantorski/Ultrahand-Overlay/wiki/Command-Reference):** all commands, modes, source functions and placeholders

For real packages to learn from, see the [`examples/`](https://github.com/ppkantorski/Ultrahand-Overlay/tree/main/examples) folder.

---

## File Layout

`atmosphere/` is for Switch 1 and `kaihen/` for Switch 2. The rest is the same on both.

```
sdmc:/
├── atmosphere/                         ← Switch 1
│   ├── contents/
│   │   ├── 420000000007E51A/           ← nx-ovlloader sysmodule
│   │   │   ├── exefs.nsp
│   │   │   ├── toolbox.json
│   │   │   └── flags/
│   │   │       └── boot2.flag
│   │   └── 420000000007E51B/           ← nx-ovlreloader sysmodule (reloads on demand)
│   │       └── exefs.nsp
│   └── exefs_patches/
│       └── audio_mastervolume/         ← audio master volume patches (optional)
├── kaihen/                             ← Switch 2
│   └── plugins/
│       └── nx-ovlloader/
│           └── nx-ovlloader.nso        ← nx-ovlloader plugin
├── switch/
│   ├── .overlays/
│   │   ├── ovlmenu.ovl                 ← Ultrahand Overlay
│   │   └── lang/                       ← optional: <language>.json for the overlay names
│   ├── .packages/
│   │   ├── package.ini                 ← starter package (made on the first launch)
│   │   ├── config.ini                  ← starter package state
│   │   ├── boot_package.ini            ← optional: [on-boot] runs once per console boot, [boot] when Ultrahand opens
│   │   ├── exit_package.ini            ← optional: [exit] runs when you leave Ultrahand, [on-reboot] / [on-shutdown] before a reboot / shutdown command
│   │   ├── lang/                       ← optional: <language>.json for the root package and package names
│   │   └── <YOUR_PACKAGE>/             ← installed packages (one folder each)
│   │       ├── package.ini
│   │       ├── boot_package.ini        ← optional
│   │       └── exit_package.ini        ← optional
│   ├── Ultrahand-Reload/
│   │   └── Ultrahand-Reload.nro        ← restarts nx-ovlloader from the hbmenu
│   └── appstore/
│       └── .get/packages/
│           └── UltrahandOverlay/
│               └── info.json           ← HB App Store info (if installed from the store)
└── config/
    ├── nx-ovlloader/
    │   ├── heap_size.bin               ← overlay memory (Switch 1: 4 / 6 / 8 / 10 MB; Switch 2: 32 to 64 MB)
    │   └── exit_flag.bin               ← exit request (deleted after use)
    ├── tesla/
    │   └── config.ini                  ← key combo copy for Tesla
    └── ultrahand/
        ├── config.ini                  ← settings (key combo, language, widget, etc.)
        ├── overlays.ini                ← overlay list (managed for you: combos, hide state, priority)
        ├── packages.ini                ← package list (managed for you: combos, hide state)
        ├── theme.ini                   ← current theme (copied from themes/ when picked)
        ├── wallpaper.rgba              ← current still wallpaper (copied from wallpapers/ when picked)
        ├── wallpaper.ini               ← animated wallpaper in use, and the adjustments of each wallpaper
        ├── fuse.ini                    ← saved fuse data (deleted on reload)
        ├── RELEASE.ini                 ← latest release info (fetched when checking for updates)
        ├── cache/
        │   ├── animated.cache          ← where an animated wallpaper left off (picks up from there next time)
        │   └── overlays.cache          ← overlay names and versions, so the list opens quickly
        ├── assets/
        │   ├── ppkantorski-1.rgba      ← UI artwork
        │   ├── ppkantorski-2.rgba
        │   └── notifications/          ← notification icons
        ├── downloads/                  ← downloads in progress
        ├── flags/
        │   ├── NOTIFICATIONS.flag      ← notifications on
        │   ├── RELOADING.flag          ← set while the overlay reloads on purpose
        │   ├── NTP_SYNC_PENDING.flag   ← NTP sync on the next download that needs it
        │   └── notifications/          ← which notifications were dismissed
        ├── lang/
        │   ├── en.json                 ← English (and the other included languages)
        │   └── *.json                  ← your own language files
        ├── notifications/
        │   └── *.notify                ← notifications waiting to be shown
        ├── payloads/
        │   └── ultrahand_updater.bin   ← payload used for AMS updates (Switch 1)
        ├── sounds/                     ← current sound pack (WAV files used at runtime)
        │   └── *.wav
        ├── .sounds/                    ← sound packs to pick from
        │   ├── default.zip             ← default sound pack
        │   └── *.zip                   ← your own sound packs
        ├── themes/
        │   ├── ultra.ini               ← Ultra theme
        │   ├── classic.ini             ← Classic theme
        │   └── *.ini                   ← your own themes
        └── wallpapers/
            ├── *.rgba / *.png          ← your own still wallpapers
            └── *.uaw                   ← your own animated wallpapers
```

---

## Building from Source

### Prerequisites

- [devkitPro](https://devkitpro.org) with `devkitA64` and `libnx`
- `switch-curl`, `switch-zlib`, `switch-minizip`, `switch-mbedtls`
- For Switch 2, also libounce from [ounce-devkit](https://github.com/ouncebrew/ounce-devkit), installed in devkitPro
- Python 3.6+ with `requests` (`pip install requests`), to build `sdout.zip`

### 1. Clone

`libultrahand` is a submodule, so clone with `--recurse-submodules`:

```sh
git clone --recurse-submodules https://github.com/ppkantorski/Ultrahand-Overlay
cd Ultrahand-Overlay
```

### 2. Build

```sh
export DEVKITPRO=/opt/devkitpro
make            # or make nx: Switch 1
make ounce      # Switch 2
```

The output is `ovlmenu.ovl`, and `out/` has it laid out as on the SD card. Both consoles write the same file names, so build one at a time. `make clean` cleans both.

The Makefile uses all available CPU cores on its own, so there's no need to pass `-j`.

### 3. Package (optional)

To build a zip ready for the SD card, with nx-ovlloader, themes, sounds, language files and all the folders:

```sh
python3 sdout.py          # after make: sdout.zip
python3 sdout.py ounce    # after make ounce: sdout-ounce.zip
```

Either one can be extracted straight to the root of your SD card.

---

## Contributing

Contributions are welcome. Open an [issue](https://github.com/ppkantorski/Ultrahand-Overlay/issues/new/choose) or send a [pull request](https://github.com/ppkantorski/Ultrahand-Overlay/compare). You can also reach me on [GBATemp](https://gbatemp.net/threads/ultrahand-overlay-the-fully-craft-able-overlay-executor.633560/).

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/X8X3VR194) [![sponsor](https://github.com/ppkantorski/ppkantorski/raw/refs/heads/main/.pics/sponsor-icon.png)](https://github.com/sponsors/ppkantorski)

---

## License

Licensed under [GPLv2](LICENSE), with a [custom library](https://github.com/ppkantorski/libultrahand/tree/main/libultra) under [CC-BY-4.0](SUB_LICENSE).

Copyright © 2023-2027 ppkantorski
