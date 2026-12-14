# Crash Bandicoot — New 3DS Static Recompilation (`PSX2CTR`)

> **Status: Playable Split/OTA Beta (`N3DS`)** — A native static recompilation of the PlayStation 1 game *Crash Bandicoot* (**USA, `SCUS-94900`**) running on the **New Nintendo 3DS / New 2DS XL**, powered by the open-source [PSX2CTR](https://github.com/CheeserLPC/PSX2CTR) SDK. Built on PSX2CTR's **3-way split architecture**, you build your `game.p2c` payload **once** on PC from your own disc dump, and receive future runtime, graphics, audio, and Crash hook improvements **over the air (OTA)** directly on your New 3DS.

**No copyrighted game assets, prebuilt game binaries, or lifted game C sources are included** in this repository—you must build `game.p2c` from your own *legally obtained* MODE2/2352 `.bin` disc dump of *Crash Bandicoot* (`SCUS-94900`).

> **Looking for Old 3DS / 2DS?** This repository is the **New 3DS split/OTA edition** (requires New 3DS / New 2DS XL + Luma3DS). A separate monolithic build without OTA updates for Original 3DS / 2DS lives at [Crash-PSX2CTR-O3DS](https://github.com/CheeserLPC/Crash-PSX2CTR-O3DS).

> **New to this or confused by the setup?** Read the **[Step-by-Step Beginner's Install Guide](INSTALL.md)**! It explains everything in plain English (whether you need a PC, what to do after installing Docker Desktop, and how to copy files to your 3DS).

---

## Features (Verified on Real New 3DS Hardware)

- **Native New 3DS Static Recompilation (804 MHz + L2 Cache):**
  - Lifts MIPS R3000A + GTE machine code from `SCUS_949.00` directly to native ARM11 C11 with `PS1_FAST_R32` / `PS1_INLINE_MEM` fast-paths.
  - Runs at full New 3DS clock speed (`osSetSpeedupEnable(true)`) with 178 MB extended application memory (`runner.cia`) or 124 MB (`runner.3dsx`).
- **60 FPS Interpolated 2D Gameplay (Opt-In, 30 Hz Simulation + 60 Hz Render):**
  - Smooth 60 FPS rendering driven by Crash's `GfxSwapBuffers` (`0x80016E5C`) load-time function detour inside `hooks.p2c`, interpolating GOOL objects and camera state with zero permanent patching of lifted game code.
  - Disabled by default; enable **60FPS INTERP** in the bottom-screen **`OPTIONS`** tab (automatic 30 Hz cooldown fallback keeps heavy scenes and music at full speed).
- **Hardware Stereoscopic 3D (~30 FPS) & `800×240` Wide 2D Mode:**
  - Automatically renders at native `800×240` when the 3D slider is off (`enable_800px_2d`), and seamlessly switches to `400×240` hardware Stereoscopic 3D when the slider is raised.
  - Hor+ 5:3 widescreen (`widescreen_hor_plus` + `frustum_widen`).
- **3-Page Bottom-Screen HUD, Atlas & Options (`game_hooks.c`):**
  - Live level/progress tracker, quick-access atlas, and in-game options (60 FPS interpolation toggle, etc.) persisted to SD card.
- **Universal Runner & 3-Way Legal Split (`game.p2c` + `hooks.p2c`):**
  - **Universal Runner (`runner.cia` / `runner.3dsx`):** 100% open-source MIT runtime + 3DS PAL with built-in Game Picker and cryptographic OTA updater.
  - **User-Built Game Payload (`game.p2c`, ~1.5 MB):** Built once on PC from your disc.
  - **Open-Source Game Hooks (`hooks.p2c`, ~52 KB):** MIT-licensed Crash configuration, 60 FPS interpolation, and bottom-screen UI.
- **Audio & Memory Cards:**
  - 44.1 kHz `ndsp` SPU ADPCM with reverb, plus dual PS1 Memory Cards (`crash_mc1.mcr`, `crash_mc2.mcr`) verified for save/load.

---

## Quick Setup Overview (PC One-Time Build -> 3DS)

You **must build `game.p2c` once on a PC** (Windows, Mac, or Linux) from your own Crash Bandicoot disc—you cannot build it directly on the 3DS. Once it's on your SD card, you never need the PC again; future updates are downloaded directly on your New 3DS over Wi-Fi.

### Required Disc (`SCUS-94900`)

Your legally obtained **MODE2/2352** `.bin` dump of *Crash Bandicoot* (USA, `SCUS-94900`) should match these hashes:

| Field | Value |
| :--- | :--- |
| **Title / Serial** | *Crash Bandicoot* (USA) — `SCUS-94900` |
| **Size** | `632,083,536` bytes |
| **CRC-32** | `41b5f211` |
| **MD5** | `b4aeaf0c0bb2f2000f31d12e7b59f8f9` |
| **SHA-256** | `35d4b837108adc4c5313a45c0f203aa76bc0911873204e908512187379eb98ec` |

---

## Step 1: Build `game.p2c` on PC (One-Time Setup)

Choose whichever option is easiest for you (even if you downloaded GitHub's **Source code (zip)** without git, `build.py` automatically fetches the `PSX2CTR` SDK for you!).

### Option 1: Docker Build *(Easiest — Zero Toolchain Setup)*
No devkitPro, Python, or compiler installation required—only [Docker Desktop](https://www.docker.com/products/docker-desktop/) (or Docker Engine on Linux). *(See [INSTALL.md](INSTALL.md) for a full walkthrough.)*

1. **Open Docker Desktop** and wait until it says **Engine running**.
2. Put your Crash `.bin` inside the `discs/` folder in the project root (if `discs/` doesn't exist yet, `build-docker.bat` will create it for you).
3. Run the Docker wrapper:
   - **Windows:** Double-click `build-docker.bat` *(also offers to copy everything directly to your 3DS SD card when finished!)*
   - **Linux / macOS:** Run `./build-docker.sh`
4. Your finished `game.p2c`, `hooks.p2c`, `PSX2CTR_runner.cia`, and `PSX2CTR.3dsx` are staged in `build-3ds/sdmc/`.

### Option 2: One-Command Builder (`build.py`)
Requires [devkitPro](https://devkitpro.org/) (`dkp-pacman -S 3ds-dev`) and Python 3.10+.

1. Clone this repository (with submodules) or download the source archive:
   ```bash
   git clone --recursive https://github.com/CheeserLPC/Crash-PSX2CTR-N3DS.git
   cd Crash-PSX2CTR-N3DS
   ```
2. Drop your Crash `.bin` into `discs/` (or pass `--disc path/to/crash.bin`).
3. Run:
   - **Windows:** `build.bat` *(or `python build.py --fetch-runner --sd E:`)*
   - **Linux / macOS:** `./build.sh` *(or `python3 build.py --fetch-runner --sd /media/3ds`)*

### Option 3: Manual `make` (Advanced / Testing Workspace)
If you keep extracted assets and build outputs in a sibling `../Crash-PSX2CTR-Testing` folder (the `Makefile` default):
```powershell
# PowerShell (Windows devkitPro)
$env:PATH = "C:\devkitPro\msys2\usr\bin;C:\devkitPro\devkitARM\bin;C:\devkitPro\tools\bin;" + $env:PATH
make BUILD_MODE=payload DEBUG_LOG=0 -j8
make BUILD_MODE=hooks   DEBUG_LOG=0 -j8
```
Pass `TESTING_DIR=.` to build in-tree inside git-ignored `assets/`, `src/`, and `build-3ds/`.

---

## Step 2: Copy to Your 3DS SD Card & Install

If you didn't use the automatic SD card copy in `build-docker.bat` or `build.py --sd`, copy the contents of `build-3ds/sdmc/` to the root of your 3DS SD card and copy your Crash `.bin` as `disc1.bin`:

```text
sdmc:/cias/PSX2CTR_runner.cia    <- install via FBI on your New 3DS (178 MB mode + OTA self-update)
sdmc:/3ds/PSX2CTR.3dsx           <- optional, only if using Homebrew Launcher (124 MB mode)
sdmc:/psx2ctr/crash/game.p2c     <- built once on PC from your disc
sdmc:/psx2ctr/crash/hooks.p2c    <- open-source hooks (built locally or fetched via OTA)
sdmc:/psx2ctr/crash/disc1.bin    <- your legally dumped Crash Bandicoot (SCUS-94900) MODE2/2352 .bin
```

1. **Install `PSX2CTR_runner.cia`** via **FBI** on your New 3DS (`SD` -> `cias` -> `PSX2CTR_runner.cia` -> **Install and delete CIA**), or launch `PSX2CTR.3dsx` from the Homebrew Launcher.
2. Launch **PSX2CTR** from your HOME Menu!

Memory Card saves are created automatically at `sdmc:/psx2ctr/crash/crash_mc1.mcr` and `sdmc:/psx2ctr/crash/crash_mc2.mcr`.

---

## Over-the-Air (OTA) Updates

Once `game.p2c` is on your SD card, you **never need to rebuild `game.p2c`** when new Runner or Crash hook updates are released:

1. Launch **PSX2CTR** on your New 3DS and press **`Y`** (or tap the bottom screen) before auto-boot finishes.
2. Press **`A`** to update the **Universal Runner** (`CheeserLPC/PSX2CTR`), or **`X`** to update **Crash's `hooks.p2c`** (`CheeserLPC/Crash-PSX2CTR-N3DS`).
3. Every manifest is verified with the baked-in **Ed25519** public key and every downloaded binary is verified with **SHA-256** before installation. Previous `hooks.p2c` / `.3dsx` files are backed up to `.bak` automatically.
