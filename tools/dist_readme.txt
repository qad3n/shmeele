meelemod

Works on Windows, macOS and Linux. You need:
- Dolphin: https://dolphin-emu.org/download
- Python 3.9 or newer: https://www.python.org/downloads
- your own NTSC 1.02 Melee disc (GALE01, revision 2) as iso, gcm, ciso, gcz,
  rvz or wia
Offline Dolphin only, no Slippi, no Gecko codes.

Install and play:
1. Unzip this folder anywhere.
2. Windows: double click setup.bat
   macOS and Linux: in a terminal inside the folder, run   sh setup.sh
   It finds Dolphin and your disc, extracts the game once, adds the mod and
   starts it.
3. Next time, start "Melee Mod" from the Start menu (Windows), your
   Applications folder in your home folder (macOS) or the app menu (Linux).

If setup does not find your disc or Dolphin, it asks. Drag the file into the
window and press Enter. Setup also looks inside this folder, so you can put the
disc here. If it cannot unpack an rvz or wia, right click the game in Dolphin,
pick Convert File, choose ISO, and use that file.

Updating: unzip the new version and run setup again.

Phones and other devices: write a modded iso on a computer, then open it in
Dolphin on the device. The iso is about 1.6 GB.
   setup.bat --iso MeleeMod.iso        sh setup.sh --iso MeleeMod.iso

Other options, the same for setup.bat and setup.sh:
   setup.sh DISC              use this disc
   setup.sh --dolphin PATH    use this Dolphin
   setup.sh --no-launch       install without starting Dolphin
   setup.sh --uninstall       remove the installed copy and menu entry

Your disc is never changed. Settings use spare save bits, so memory card saves
stay vanilla compatible. Savestates from other builds do not work, so reboot
the game after updating.
