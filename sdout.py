##################################################################################
# File: sdout.py — SDOut Package Builder
#
# Description:
#   This script automates the creation of `sdout.zip`, a complete deployment
#   package for Ultrahand Overlay. It downloads, organizes, and assembles
#   Ultrahand Overlay components, nx-ovlloader, and any additional files into
#   a proper SD card structure ready for use.
#
#   The script automatically creates the required folder structure, downloads
#   and extracts dependencies, organizes their contents, and packages everything
#   into `sdout.zip` — which can be extracted directly to the root of an SD card.
#
#   `python3 sdout.py ounce` makes `sdout-ounce.zip` for Switch 2 instead, from what
#   `make ounce` left in `out/` and nx-ovlloader's Switch 2 zip. To use a zip of your
#   own in place of its latest release: `python3 sdout.py ounce nx-ovlloader-ounce.zip`
#
# Related Projects:
#   - Ultrahand Overlay: https://github.com/ppkantorski/Ultrahand-Overlay
#   - nx-ovlloader: https://github.com/ppkantorski/nx-ovlloader
#
#   For the latest updates or to contribute, visit the GitHub repository:
#   https://github.com/ppkantorski/Ultrahand-Overlay
#
# Note:
#   This notice is part of the official project documentation and must not
#   be altered or removed.
#
# Requirements:
#   - Python 3.6+
#   - requests library (`pip install requests`)
#   - `ovlmenu.ovl` file in the script directory
#
# Licensed under GPLv2
# Copyright (c) 2025-2026 ppkantorski
##################################################################################

import os
import shutil
import sys
import zipfile
import requests
from pathlib import Path
import tempfile

def download_file(url, destination):
    """Download a file from URL to destination"""
    print(f"Downloading {url}...")
    response = requests.get(url, stream=True)
    response.raise_for_status()
    
    with open(destination, 'wb') as f:
        for chunk in response.iter_content(chunk_size=8192):
            f.write(chunk)
    print(f"Downloaded to {destination}")

def extract_zip(zip_path, extract_to, exclude_metadata=True):
    """Extract zip file, optionally excluding metadata files"""
    print(f"Extracting {zip_path}...")
    with zipfile.ZipFile(zip_path, 'r') as zip_ref:
        for member in zip_ref.namelist():
            # Skip metadata files like ._ files and __MACOSX
            if exclude_metadata:
                if member.startswith('__MACOSX') or '._' in member:
                    continue
            zip_ref.extract(member, extract_to)
    print(f"Extracted to {extract_to}")

def create_zip_without_metadata(source_dir, output_zip):
    """Create a zip file excluding metadata files, preserving empty directories"""
    print(f"Creating {output_zip}...")
    with zipfile.ZipFile(output_zip, 'w', zipfile.ZIP_DEFLATED) as zipf:
        for root, dirs, files in os.walk(source_dir):
            # Write an explicit entry for empty directories
            if not files and not dirs:
                dir_arcname = os.path.relpath(root, source_dir) + '/'
                zipf.writestr(dir_arcname, '')
                continue

            for file in files:
                # Skip metadata files
                if file.startswith('._') or file == '.DS_Store':
                    continue

                file_path = os.path.join(root, file)
                arcname = os.path.relpath(file_path, source_dir)
                zipf.write(file_path, arcname)
    print(f"Created {output_zip}")

def check_console(ovl, switch2):
    """Stops when an overlay is missing, or was built for the other console (its signature)"""
    if not ovl.exists():
        raise SystemExit(f"{ovl} is missing: run `make {'ounce' if switch2 else 'nx'}` first")
    if (ovl.read_bytes()[-5:] == b"ULTR2") != switch2:
        raise SystemExit(f"{ovl} was built for the other console: run `make {'ounce' if switch2 else 'nx'}` first")

# Folders on the SD card (Switch 1 adds its own)
FOLDERS = [
    "config/ultrahand",
    "config/ultrahand/downloads",
    "config/ultrahand/flags",
    "config/ultrahand/flags/notifications",
    "config/ultrahand/lang",
    "config/ultrahand/notifications",
    "config/ultrahand/sounds",
    "config/ultrahand/themes",
    "config/ultrahand/wallpapers",
    "switch/.overlays",
    "switch/.packages",
    "config/ultrahand/.sounds",
    "config/ultrahand/assets",
    "config/ultrahand/assets/notifications",
]

def main_ounce(loader=None):
    """sdout-ounce.zip: out/ of `make ounce` and nx-ovlloader's kaiHEN plugin"""
    script_dir = Path.cwd()
    out_dir = script_dir / "out"
    output_zip = script_dir / "sdout-ounce.zip"
    check_console(out_dir / "switch/.overlays/ovlmenu.ovl", True)

    with tempfile.TemporaryDirectory() as temp_dir:
        sdout_dir = Path(temp_dir) / "sdout"
        for folder in FOLDERS:
            (sdout_dir / folder).mkdir(parents=True, exist_ok=True)
        (sdout_dir / "config/ultrahand/flags/NTP_SYNC_PENDING.flag").touch()

        if loader is None:
            loader = Path(temp_dir) / "nx-ovlloader-ounce.zip"
            download_file(
                "https://github.com/ppkantorski/nx-ovlloader/releases/latest/download/nx-ovlloader-ounce.zip",
                loader
            )
        extract_zip(loader, sdout_dir)
        if not (sdout_dir / "kaihen/plugins/nx-ovlloader/nx-ovlloader.nso").exists():
            raise SystemExit(f"{loader} has no nx-ovlloader plugin")

        shutil.copytree(out_dir, sdout_dir, dirs_exist_ok=True)
        if (sdout_dir / "atmosphere").exists():
            raise SystemExit("out/ has Switch 1 files in it: run `make clean` and `make ounce`")
        if output_zip.exists():
            output_zip.unlink()
        create_zip_without_metadata(sdout_dir, output_zip)
    print(f"\n✓ Successfully created sdout-ounce.zip!\nLocation: {output_zip}")

def main():
    script_dir = Path.cwd()
    check_console(script_dir / "ovlmenu.ovl", False)
    sdout_dir = script_dir / "sdout"
    sdout_zip = script_dir / "sdout.zip"
    temp_dir = tempfile.mkdtemp()
    
    try:
        # Clean up any existing sdout folder and zip file
        print("Cleaning up previous builds...")
        if sdout_dir.exists():
            shutil.rmtree(sdout_dir)
            print("Deleted existing sdout folder")
        if sdout_zip.exists():
            sdout_zip.unlink()
            print("Deleted existing sdout.zip")
        
        # Step 1: Create sdout folder structure
        print("Creating folder structure...")
        folders = FOLDERS + [
            "config/ultrahand/payloads",
            "atmosphere/exefs_patches/audio_mastervolume"
        ]
        
        for folder in folders:
            folder_path = sdout_dir / folder
            folder_path.mkdir(parents=True, exist_ok=True)
            print(f"Created {folder_path}")
        
        # Create NTP_SYNC_PENDING.flag in flags folder
        flag_file = sdout_dir / "config/ultrahand/flags/NTP_SYNC_PENDING.flag"
        flag_file.touch()
        print(f"Created {flag_file}")

        # Step 2: Download and extract nx-ovlloader.zip
        ovlloader_zip = Path(temp_dir) / "nx-ovlloader.zip"
        download_file(
            "https://github.com/ppkantorski/nx-ovlloader/releases/latest/download/nx-ovlloader.zip",
            ovlloader_zip
        )
        extract_zip(ovlloader_zip, sdout_dir)
        
        # Step 3: Download and process Ultrahand-Overlay
        ultrahand_zip = Path(temp_dir) / "ultrahand-main.zip"
        ultrahand_temp = Path(temp_dir) / "ultrahand_temp"
        
        download_file(
            "https://github.com/ppkantorski/Ultrahand-Overlay/archive/refs/heads/main.zip",
            ultrahand_zip
        )
        extract_zip(ultrahand_zip, ultrahand_temp)
        
        # Find the extracted folder (it will be Ultrahand-Overlay-main)
        extracted_folders = [f for f in ultrahand_temp.iterdir() if f.is_dir()]
        if not extracted_folders:
            raise Exception("Could not find extracted Ultrahand folder")
        
        ultrahand_root = extracted_folders[0]
        
        # Step 4: Copy lang files
        lang_source = ultrahand_root / "lang"
        lang_dest = sdout_dir / "config/ultrahand/lang"
        
        if lang_source.exists():
            print("Copying language files...")
            for json_file in lang_source.glob("*.json"):
                shutil.copy2(json_file, lang_dest)
                print(f"Copied {json_file.name}")
        
        # Step 5: Copy ultrahand_updater.bin
        payload_source = ultrahand_root / "payloads/ultrahand_updater.bin"
        payload_dest = sdout_dir / "config/ultrahand/payloads"
        
        if payload_source.exists():
            print("Copying payload file...")
            shutil.copy2(payload_source, payload_dest)
            print(f"Copied ultrahand_updater.bin")
        
        # Step 6: Copy theme files from the downloaded repository
        print("Copying theme files...")
        theme_source = ultrahand_root / "themes"
        theme_dest = sdout_dir / "config/ultrahand/themes"
        theme_files = ["classic.ini", "ultra.ini"]
        
        if theme_source.exists():
            for theme_file in theme_files:
                theme_file_path = theme_source / theme_file
                if theme_file_path.exists():
                    shutil.copy2(theme_file_path, theme_dest)
                    print(f"Copied {theme_file}")
                else:
                    print(f"Warning: {theme_file} not found in themes folder")
        else:
            print("Warning: themes folder not found in Ultrahand repository")
        
        # Step 7: Copy sound files
        print("Copying sound files...")
        sounds_source = ultrahand_root / "sounds"
        sounds_dest = sdout_dir / "config/ultrahand/sounds"
        
        if sounds_source.exists():
            for wav_file in sounds_source.glob("*.wav"):
                shutil.copy2(wav_file, sounds_dest)
                print(f"Copied {wav_file.name}")
        else:
            print("Warning: sounds folder not found in Ultrahand repository")
        
        # Step 8: Copy .sounds folder from repo root to config/ultrahand/.sounds
        print("Copying .sounds folder...")
        dot_sounds_source = ultrahand_root / ".sounds"
        dot_sounds_dest = sdout_dir / "config/ultrahand/.sounds"

        if dot_sounds_source.exists():
            for f in dot_sounds_source.iterdir():
                if f.is_file():
                    shutil.copy2(f, dot_sounds_dest)
                    print(f"Copied {f.name}")
        else:
            print("Warning: .sounds folder not found in Ultrahand repository")

        # Step 8b: Copy assets folder from repo root to config/ultrahand/assets
        print("Copying assets folder...")
        assets_source = ultrahand_root / "assets"
        assets_dest = sdout_dir / "config/ultrahand/assets"

        if assets_source.exists():
            for f in assets_source.iterdir():
                # (the -2x pictures are Switch 2's, see the Makefile)
                if f.is_file() and not f.stem.endswith("-2x"):
                    shutil.copy2(f, assets_dest)
                    print(f"Copied {f.name}")
        else:
            print("Warning: assets folder not found in Ultrahand repository")

        # Step 8c: Copy wallpapers from repo to config/ultrahand/wallpapers
        print("Copying wallpapers...")
        wallpapers_source = ultrahand_root / "wallpapers"
        wallpapers_dest = sdout_dir / "config/ultrahand/wallpapers"

        if wallpapers_source.exists():
            for f in wallpapers_source.iterdir():
                # (the _s2 ones are Switch 2's, see the Makefile)
                if f.is_file() and not f.stem.endswith("_s2"):
                    shutil.copy2(f, wallpapers_dest)
                    print(f"Copied {f.name}")
        else:
            print("Warning: wallpapers folder not found in Ultrahand repository")

        # Step 8d: Copy common/audio_mastervolume (local repo) to atmosphere/exefs_patches/audio_mastervolume
        print("Copying audio_mastervolume patches...")
        audio_mv_source = ultrahand_root / "common/audio_mastervolume"
        audio_mv_dest = sdout_dir / "atmosphere/exefs_patches/audio_mastervolume"

        if audio_mv_source.exists():
            for f in audio_mv_source.rglob("*"):
                if f.is_file():
                    rel = f.relative_to(audio_mv_source)
                    dest_file = audio_mv_dest / rel
                    dest_file.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(f, dest_file)
                    print(f"Copied {rel}")
        else:
            print("Warning: common/audio_mastervolume folder not found in local repository")

        # Step 9: Copy ovlmenu.ovl
        print("Copying ovlmenu.ovl...")
        ovlmenu_source = script_dir / "ovlmenu.ovl"
        ovlmenu_dest = sdout_dir / "switch/.overlays"
        
        if ovlmenu_source.exists():
            shutil.copy2(ovlmenu_source, ovlmenu_dest)
            print(f"Copied ovlmenu.ovl")
        else:
            print("Warning: ovlmenu.ovl not found in script directory")
        
        # Step 10: Clean up temporary files
        print("Cleaning up temporary files...")
        shutil.rmtree(temp_dir)
        print("Temporary files deleted")
        
        # Step 11: Create final zip
        output_zip = script_dir / "sdout.zip"
        create_zip_without_metadata(sdout_dir, output_zip)
        
        print("\n✓ Successfully created sdout.zip!")
        print(f"Location: {output_zip}")
        
    except Exception as e:
        print(f"\n✗ Error: {e}")
        # Clean up on error
        if Path(temp_dir).exists():
            shutil.rmtree(temp_dir)
        raise
    
if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "ounce":
        main_ounce(Path(sys.argv[2]) if len(sys.argv) > 2 else None)
    else:
        main()
