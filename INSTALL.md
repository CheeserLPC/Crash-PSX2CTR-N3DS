# Beginner's Install Guide — Crash Bandicoot for New 3DS

Welcome! If you're not familiar with GitHub, Docker, or coding tools, **follow this guide step-by-step**. You do **not** need to know how to code or use a terminal.

---

## Quick Answers Before You Start

- **Can I do everything on my 3DS, or do I need a PC?**  
  You need a **PC (Windows, Mac, or Linux) one time** to build your `game.p2c` file from your Crash Bandicoot disc. After that one-time setup, you don't need the PC anymore—you can even download future updates directly on your 3DS over Wi-Fi!
- **Which 3DS models work?**  
  Only **New Nintendo 3DS**, **New Nintendo 3DS XL**, or **New Nintendo 2DS XL** with **Luma3DS** custom firmware (and **FBI** installed).  
  *(If you have an older "Original" 3DS or 2DS, you need the separate [Crash-PSX2CTR-O3DS](https://github.com/CheeserLPC/Crash-PSX2CTR-O3DS) project instead.)*
- **What do I need?**
  1. Your **New 3DS / New 2DS XL** + a way to put files on its SD card (an SD card reader for your PC, or an FTP app like FTPD).
  2. Your own **Crash Bandicoot (USA, `SCUS-94900`)** `.bin` disc file.
  3. **Docker Desktop** on your PC ([download here](https://www.docker.com/products/docker-desktop/)).

---

## Step 1: Download & Extract This Project

1. Scroll to the top of the GitHub page, click the green **`<> Code`** button, and click **Download ZIP**.
2. Find the downloaded `Crash-PSX2CTR-N3DS-master.zip` (or similar) in your **Downloads** folder.
3. **Right-click the `.zip` file -> Extract All...** and extract it to a normal folder (for example, on your Desktop or `C:\Crash-PSX2CTR`).  
   > **Important:** Do **not** try to run anything from inside the `.zip` file—make sure you extract it first!

---

## Step 2: Open Docker Desktop

1. If you haven't installed **Docker Desktop** yet, download and install it from [docker.com/products/docker-desktop](https://www.docker.com/products/docker-desktop/). *(Restart your PC if the installer asks.)*
2. **Open Docker Desktop** from your Start Menu / Applications.
3. Wait until the bottom-left corner of Docker Desktop says **`Engine running`** (green). Leave Docker Desktop open in the background.

---

## Step 3: Put Your Crash Bandicoot Disc File in the `discs` Folder

1. Open the extracted project folder from Step 1.
2. Create a new folder inside it named **`discs`** (all lowercase). *(If you already ran `build-docker.bat`, this folder was created for you automatically.)*
3. Put your **Crash Bandicoot (USA, `SCUS-94900`)** `.bin` file inside the **`discs`** folder.
   - **What if my game is a `.zip`, `.7z`, or `.rar`?** Extract it first! Only the `.bin` file goes into `discs`.
   - **What if I have both a `.bin` and a `.cue` file?** You only need the `.bin` file (it's the big ~603 MB file).

---

## Step 4: Run the One-Click Builder

- **On Windows:** Double-click **`build-docker.bat`**.
- **On Mac / Linux:** Open Terminal in the project folder and run `./build-docker.sh`.

A black window will pop up and start working:
- **The first time you run it, it will take a few minutes** while it downloads the 3DS builder tools. That is completely normal!
- When it finishes, you will see **`BUILD SUCCEEDED!`**

---

## Step 5: Copy the Files to Your New 3DS SD Card

### Easy Way (Windows Automatic Copy)
At the end of `build-docker.bat`, it will ask:
> `SD card drive letter (e.g. E), or press Enter to skip:`

1. Plug your New 3DS SD card into your PC.
2. Check **File Explorer** to see what drive letter your SD card got (for example, `E:` or `F:`).
3. Type just that letter (like `E`) into the window and press **Enter**.
4. It will automatically copy `game.p2c`, `hooks.p2c`, `disc1.bin`, `PSX2CTR_runner.cia`, and `PSX2CTR.3dsx` into the exact right folders on your SD card!

### Manual Way (or Mac / Linux / FTP)
Open the **`build-3ds\sdmc\`** folder inside the project folder. Copy everything inside `sdmc` to the **root** (main top folder) of your 3DS SD card, and copy your Crash `.bin` file as `disc1.bin`.

When you're done, your SD card should have these files:
```text
SD Card Root/
├── cias/
│   └── PSX2CTR_runner.cia        <-- Installer for the 3DS app
├── 3ds/
│   └── PSX2CTR.3dsx              <-- (Optional, only if using Homebrew Launcher)
└── psx2ctr/
    └── crash/
        ├── game.p2c              <-- Your built Crash Bandicoot game payload
        ├── hooks.p2c             <-- Crash 800px 2D / 60 FPS / overlay hooks
        └── disc1.bin             <-- Your Crash .bin file, renamed to disc1.bin
```

---

## Step 6: Install & Play on Your New 3DS

1. Put the SD card back into your New 3DS / New 2DS XL and turn it on.
2. Open **FBI** on your 3DS.
3. Go to **SD** -> **`cias`** -> **`PSX2CTR_runner.cia`**.
4. Select **Install and delete CIA**. *(Recommended over `.3dsx` because it unlocks full 178 MB New 3DS memory and supports automatic updates!)*
5. Go back to your 3DS **HOME Menu**, open **PSX2CTR**, and enjoy Crash Bandicoot!

---

## Troubleshooting

- **"Docker Desktop is installed, but it is NOT running!"**  
  Open Docker Desktop from the Start Menu and wait until the bottom-left says **Engine running**, then double-click `build-docker.bat` again.
- **"No Crash Bandicoot (.bin) disc file found!"**  
  Make sure your `.bin` file is inside the `discs` folder (and not still trapped inside a `.zip` or `.7z` archive).
- **The build says my disc isn't `SCUS-94900` / crashes on launch**  
  Only the **USA** release of *Crash Bandicoot* (`SCUS-94900`, 632,083,536 bytes) is supported. PAL (European) or Japanese discs will not work.
- **How do I update Crash later?**  
  You don't need your PC anymore! Open **PSX2CTR** on your New 3DS, press **`Y`** (or tap the bottom screen) in the Game Picker, and you can download Runner and `hooks.p2c` updates over Wi-Fi. Your saves (`crash_mc1.mcr` / `crash_mc2.mcr`) are never touched.
