#!/usr/bin/env python3
"""
One-command builder for Crash Bandicoot (USA, SCUS-94900) -> New Nintendo 3DS (PSX2CTR).

Builds your one-time game.p2c payload (plus hooks.p2c) from your legally dumped
MODE2/2352 Crash Bandicoot .bin disc image, and optionally downloads the latest
open-source PSX2CTR Universal Runner (.cia / .3dsx) and copies everything to your
3DS SD card.
"""

import argparse
import io
import os
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path
from typing import Optional

ROOT = Path(__file__).resolve().parent
SDK_DIR = ROOT / "external" / "PSX2CTR"
PSX2CTR_ZIP_URL = "https://github.com/CheeserLPC/PSX2CTR/archive/refs/heads/main.zip"
RUNNER_RELEASE_BASE = "https://github.com/CheeserLPC/PSX2CTR/releases/latest/download"


def log(msg: str) -> None:
    print(msg, flush=True)


def run_step(cmd: list[str], env: Optional[dict] = None, cwd: Optional[Path] = None) -> None:
    log(f"  > {' '.join(cmd)}")
    proc = subprocess.run(cmd, env=env, cwd=str(cwd or ROOT))
    if proc.returncode != 0:
        raise RuntimeError(f"Step failed with exit code {proc.returncode}: {' '.join(cmd)}")


def is_crash_bin(path: Path) -> bool:
    """Quick header scan for SCUS_949.00 inside a MODE2/2352 or 2048 disc image."""
    if not path.is_file() or path.stat().st_size < 1024 * 1024:
        return False
    try:
        with path.open("rb") as f:
            head = f.read(512 * 1024)
        return b"SCUS_949.00" in head
    except OSError:
        return False


def find_crash_disc(explicit: Optional[Path]) -> Path:
    if explicit:
        p = explicit.expanduser().resolve()
        if not p.exists():
            raise FileNotFoundError(f"Disc image not found: {p}")
        return p

    search_dirs = [ROOT / "discs", ROOT]
    candidates: list[Path] = []
    for d in search_dirs:
        if d.is_dir():
            for ext in ("*.bin", "*.BIN", "*.iso", "*.ISO"):
                candidates.extend(sorted(d.glob(ext)))

    for c in candidates:
        if is_crash_bin(c):
            return c

    if candidates:
        return candidates[0]

    # Check for common compressed/alternative formats in discs/ to give a helpful hint
    discs_dir = ROOT / "discs"
    hint = ""
    if discs_dir.is_dir():
        other_files = [p.name for p in sorted(discs_dir.iterdir()) if p.is_file()]
        if other_files:
            hint = (
                f"\n\nFound these files in 'discs/': {', '.join(other_files[:5])}\n"
                "If your game is inside a .zip, .7z, or .rar archive, extract it first so the .bin file is directly inside 'discs/'."
            )

    raise FileNotFoundError(
        "No Crash Bandicoot (.bin) disc image found!\n"
        "Drop your legally dumped SCUS-94900 .bin file into the 'discs/' folder\n"
        "or pass --disc path/to/crash.bin" + hint
    )


def ensure_psx2ctr_sdk() -> None:
    if (SDK_DIR / "platform" / "3ds" / "core.mk").exists():
        return

    log("[0/5] PSX2CTR submodule is empty — fetching PSX2CTR SDK...")
    if (ROOT / ".git").exists() and shutil.which("git"):
        res = subprocess.run(["git", "submodule", "update", "--init", "--recursive"], cwd=str(ROOT))
        if res.returncode == 0 and (SDK_DIR / "platform" / "3ds" / "core.mk").exists():
            return

    log(f"  Downloading {PSX2CTR_ZIP_URL} ...")
    req = urllib.request.Request(PSX2CTR_ZIP_URL, headers={"User-Agent": "Crash-PSX2CTR-Builder"})
    with urllib.request.urlopen(req, timeout=60) as resp:
        zip_bytes = resp.read()

    SDK_DIR.parent.mkdir(parents=True, exist_ok=True)
    if SDK_DIR.exists():
        shutil.rmtree(SDK_DIR)

    with zipfile.ZipFile(io.BytesIO(zip_bytes)) as zf:
        top_dir = zf.namelist()[0].split("/")[0]
        zf.extractall(SDK_DIR.parent)
    extracted = SDK_DIR.parent / top_dir
    extracted.rename(SDK_DIR)

    if not (SDK_DIR / "platform" / "3ds" / "core.mk").exists():
        raise RuntimeError("Failed to populate external/PSX2CTR SDK.")
    log("  PSX2CTR SDK ready.")


def make_build_env() -> dict:
    env = os.environ.copy()
    if os.name == "nt":
        devkit_bins = [
            r"C:\devkitPro\msys2\usr\bin",
            r"C:\devkitPro\devkitARM\bin",
            r"C:\devkitPro\tools\bin",
        ]
        existing = [p for p in devkit_bins if Path(p).is_dir()]
        if existing:
            env["PATH"] = os.pathsep.join(existing) + os.pathsep + env.get("PATH", "")
    return env


def fetch_latest_runner(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    for name in ("runner.cia", "runner.3dsx"):
        dst = out_dir / name
        url = f"{RUNNER_RELEASE_BASE}/{name}"
        log(f"  Downloading {url} -> {dst}")
        req = urllib.request.Request(url, headers={"User-Agent": "Crash-PSX2CTR-Builder"})
        with urllib.request.urlopen(req, timeout=60) as resp:
            dst.write_bytes(resp.read())


def copy_to_sd(sd_root: Path, build_dir: Path, disc_path: Path) -> None:
    sd_root = sd_root.expanduser().resolve()
    if not sd_root.exists():
        raise FileNotFoundError(f"SD card path not found: {sd_root}")

    crash_dir = sd_root / "psx2ctr" / "crash"
    crash_dir.mkdir(parents=True, exist_ok=True)

    sdmc_crash = build_dir / "sdmc" / "psx2ctr" / "crash"
    for fname in ("game.p2c", "hooks.p2c"):
        src = sdmc_crash / fname
        if src.exists():
            log(f"  Copying {fname} -> {crash_dir / fname}")
            shutil.copy2(src, crash_dir / fname)

    dst_disc = crash_dir / "disc1.bin"
    if not dst_disc.exists():
        log(f"  Copying disc image -> {dst_disc}")
        shutil.copy2(disc_path, dst_disc)
    else:
        log(f"  Skipping disc1.bin (already present at {dst_disc})")

    runner_3dsx = build_dir / "runner.3dsx"
    if runner_3dsx.exists():
        hb_dir = sd_root / "3ds"
        hb_dir.mkdir(parents=True, exist_ok=True)
        log(f"  Copying runner.3dsx -> {hb_dir / 'PSX2CTR.3dsx'}")
        shutil.copy2(runner_3dsx, hb_dir / "PSX2CTR.3dsx")

    runner_cia = build_dir / "runner.cia"
    if runner_cia.exists():
        cias_dir = sd_root / "cias"
        cias_dir.mkdir(parents=True, exist_ok=True)
        log(f"  Copying runner.cia -> {cias_dir / 'PSX2CTR_runner.cia'}")
        shutil.copy2(runner_cia, cias_dir / "PSX2CTR_runner.cia")


def main() -> int:
    ap = argparse.ArgumentParser(description="Build Crash Bandicoot (USA) -> New 3DS (PSX2CTR)")
    ap.add_argument("--disc", type=Path, help="Path to Crash Bandicoot (USA, SCUS-94900) .bin")
    ap.add_argument("--sd", type=Path, help="3DS SD card root to copy game.p2c, hooks.p2c, disc1.bin, and runner")
    ap.add_argument("--fetch-runner", action="store_true", help="Download latest runner.cia & runner.3dsx from PSX2CTR")
    ap.add_argument("--testing-dir", type=Path, default=ROOT, help="Workspace dir for assets/src/build (default: .)")
    ap.add_argument("--debug-log", action="store_true", help="Enable DEBUG_LOG=1")
    ap.add_argument("--clean", action="store_true", help="Clean build-3ds before building")
    ap.add_argument("--jobs", "-j", type=int, default=os.cpu_count() or 4, help="Parallel make jobs")
    args = ap.parse_args()

    testing_dir = args.testing_dir.expanduser().resolve()
    assets_dir = testing_dir / "assets" / "disc1"
    exe_path = assets_dir / "SCUS_949.00"
    recomp_dir = testing_dir / "src" / "recomp"
    build_dir = testing_dir / "build-3ds"

    ensure_psx2ctr_sdk()
    disc_path = find_crash_disc(args.disc)
    log(f"Using disc: {disc_path}")

    env = make_build_env()
    py = sys.executable

    if args.clean and build_dir.exists():
        log("Cleaning build directory...")
        shutil.rmtree(build_dir)

    if not exe_path.exists():
        log("[1/5] Extracting SCUS_949.00 from disc...")
        assets_dir.mkdir(parents=True, exist_ok=True)
        run_step([
            py,
            str(SDK_DIR / "tools" / "extract_ps1_iso.py"),
            str(disc_path),
            str(assets_dir),
            "--files", "SCUS_949.00",
        ], env=env)
    else:
        log("[1/5] SCUS_949.00 already extracted.")

    if not (recomp_dir / "recomp_00.c").exists():
        log("[2/5] Lifting MIPS R3000A + GTE code to ARM11 C...")
        recomp_dir.mkdir(parents=True, exist_ok=True)
        run_step([
            py,
            str(SDK_DIR / "tools" / "lift_ps1.py"),
            str(exe_path),
            str(recomp_dir),
            "--config", str(ROOT / "game_config.json"),
        ], env=env)
    else:
        log("[2/5] Lifted C sources already present.")

    dbg = "1" if args.debug_log else "0"
    make_common = [
        "make",
        f"TESTING_DIR={testing_dir.as_posix()}",
        f"DEBUG_LOG={dbg}",
        f"-j{args.jobs}",
    ]

    log("[3/5] Building game.p2c payload...")
    run_step(make_common + ["BUILD_MODE=payload"], env=env)

    log("[4/5] Building open-source hooks.p2c...")
    run_step(make_common + ["BUILD_MODE=hooks"], env=env)

    if args.fetch_runner:
        log("[5/5] Fetching latest PSX2CTR Universal Runner...")
        fetch_latest_runner(build_dir)
        runner_cia = build_dir / "runner.cia"
        runner_3dsx = build_dir / "runner.3dsx"
        if runner_cia.exists():
            (build_dir / "sdmc" / "cias").mkdir(parents=True, exist_ok=True)
            shutil.copy2(runner_cia, build_dir / "sdmc" / "cias" / "PSX2CTR_runner.cia")
        if runner_3dsx.exists():
            (build_dir / "sdmc" / "3ds").mkdir(parents=True, exist_ok=True)
            shutil.copy2(runner_3dsx, build_dir / "sdmc" / "3ds" / "PSX2CTR.3dsx")
    else:
        log("[5/5] Skipping runner download (pass --fetch-runner to download runner.cia / runner.3dsx).")

    if args.sd:
        log(f"Copying files to SD card ({args.sd})...")
        copy_to_sd(args.sd, build_dir, disc_path)

    log("\nDone! Outputs in: " + str(build_dir / "sdmc" / "psx2ctr" / "crash"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
