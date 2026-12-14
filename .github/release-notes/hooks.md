# Crash Bandicoot — New 3DS Port (`v__VERSION__`)

Initial beta release of the native New Nintendo 3DS static recompilation of *Crash Bandicoot* (**USA, `SCUS-94900`**), built on **PSX2CTR** (`v0.1.3-beta`, ABI v1.2).

> **Note:** No copyrighted game assets, disc images, or lifted `game.p2c` binaries are included. The `runner.cia`, `runner.3dsx`, and `hooks.p2c` below are 100% open-source MIT software. You build `game.p2c` once on PC from your own legally obtained MODE2/2352 `.bin` dump of *Crash Bandicoot* (`SCUS-94900`).

---

## Verified Hardware Status (New 3DS, Release Build)

- **Boot & Gameplay:** Boots cleanly to playable gameplay; dual Memory Card save/load (`crash_mc1.mcr`, `crash_mc2.mcr`) verified.
- **800px Wide 2D Mode (`enable_800px_2d`):** Automatically renders at native `800×240` high-resolution 2D mode when the 3D slider is off (on 3DS / New 3DS / New 2DS XL; guarded against Old 2DS) for extra-crisp text, HUD, and polygon edges, seamlessly switching to `400×240` Stereoscopic 3D when the slider is raised.
- **60 FPS 2D Interpolation (Opt-In):** Disabled by default; enable **60FPS INTERP** in the bottom-screen **`OPTIONS`** tab for smooth 60 FPS interpolated rendering in 2D mode with automatic 30 Hz fallback on heavy scenes.
- **Hardware Stereoscopic 3D (~30 FPS):** Full stereo 3D rendering driven by the physical 3D slider (`pal_get_3d_slider`), with Hor+ 5:3 widescreen (`widescreen_hor_plus` + `frustum_widen`).
- **3-Page Bottom-Screen HUD, Atlas & Options:** Live tracker, quick-access atlas, and persistent options tab.
- **Upstream Fixes Included (`PSX2CTR v0.1.3-beta`):** PS1 STP/CLUT alpha transparency, SPU SFX truncation (`KOFF` race), 3D splash vertical lines / cmdbuf replay perf + shadow-state resync, transition stale polygons & beach texture eviction, and the level-exit hang (CD sector pacing `<= 2`/VBlank + `INT2` delivery + single-threaded unbuffered chunk reader).

### Known Issues / Notes
- **216p Vertical Black Bars:** Crop/fill for 216p vertical black bars is intentionally opted out for Crash.
- **Old 3DS / 2DS:** This release targets **New Nintendo 3DS / New 2DS XL + Luma3DS**. An experimental monolithic O3DS repo is at [Crash-PSX2CTR-O3DS](https://github.com/CheeserLPC/Crash-PSX2CTR-O3DS).

---

## What's Included in This Release

- **`hooks.p2c` *(~52 KB, MIT)*:** Open-source Crash Bandicoot hooks (60 FPS interpolation, 3-page bottom-screen UI, widescreen/stereo config). Copy to `sdmc:/psx2ctr/crash/hooks.p2c`.
- **`runner.cia` *(Recommended — 178 MB Mode + In-App OTA Self-Update, PSX2CTR v0.1.3-beta)*:** Install via FBI.
- **`runner.3dsx` *(Homebrew Launcher — 124 MB Mode, PSX2CTR v0.1.3-beta)*:** Copy to `sdmc:/3ds/PSX2CTR.3dsx`.
- **`runner_cia_qr.png`:** QR code for one-shot FBI remote install over Wi-Fi.

---

## How to Build `game.p2c` (First-Time Setup)

> **New to this?** Follow the **[Step-by-Step Beginner's Install Guide (INSTALL.md)](https://github.com/CheeserLPC/Crash-PSX2CTR-N3DS/blob/master/INSTALL.md)** — it walks through everything in plain English (including what to do after installing Docker Desktop and how to copy files to your New 3DS SD card).

If this is your first time installing, you must build `game.p2c` **once** on a PC from your own disc (you cannot build it directly on the 3DS). First, download and extract the **Source code (zip)** below *(no `git` needed—`build.py` automatically fetches the `PSX2CTR` SDK if `external/PSX2CTR` is empty)*, and have your legally obtained *Crash Bandicoot* (`SCUS-94900`) MODE2/2352 `.bin` disc dump ready.

### Option 1: Docker Build *(Easiest — Zero Toolchain Setup)*
Best if you don't want to install compilers or devkitPro—only [Docker Desktop](https://www.docker.com/products/docker-desktop/) (or Docker Engine on Linux) is needed.

1. **Open Docker Desktop** and wait until it says **Engine running**.
2. Put your Crash `.bin` inside the `discs/` folder in the extracted project folder (`build-docker.bat` will also create `discs/` for you if it doesn't exist).
3. Run the Docker builder:
   - **Windows:** Double-click `build-docker.bat` *(also offers to copy everything directly to your 3DS SD card when finished!)*
   - **Linux / macOS:** Run `./build-docker.sh`
4. Your finished `game.p2c`, `hooks.p2c`, `PSX2CTR_runner.cia`, and `PSX2CTR.3dsx` will be staged in `build-3ds/sdmc/`.

### Option 2: One-Command CLI (`build.py`)
Best if you already have [devkitPro](https://devkitpro.org/) (`dkp-pacman -S 3ds-dev`) and Python 3.10+ installed:

1. Drop your Crash `.bin` into `discs/` and run `build.bat` (Windows) or `./build.sh` (Linux/macOS), or `python build.py --fetch-runner --sd <SD_ROOT>`.

---

## Install `runner.cia` via FBI (QR Code)

Open **FBI** on your New 3DS -> **Remote Install** -> **Scan QR Code** and scan below to install `runner.cia` directly:

![FBI QR Code for runner.cia](__BASE_URL__/runner_cia_qr.png)

---

## 3DS SD Card Setup

```text
sdmc:/psx2ctr/crash/game.p2c    <- your user-built payload (once, on PC)
sdmc:/psx2ctr/crash/hooks.p2c   <- download below
sdmc:/psx2ctr/crash/disc1.bin   <- your legally dumped Crash Bandicoot (SCUS-94900) MODE2/2352 .bin
```
