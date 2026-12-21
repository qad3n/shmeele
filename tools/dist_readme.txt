meelemod

Needs: Linux, Python 3, Dolphin (package or flatpak) and your own
NTSC 1.02 Melee disc (GALE01, revision 2) in any Dolphin format:
iso, gcm, ciso, rvz, gcz or wia. Offline Dolphin only, no Slippi, no Gecko codes.

Install and play:
1. Unzip this folder anywhere.
2. In a terminal inside it, run:   sh setup.sh
   It finds your Melee disc (Dolphin's game folders, ~/Games, ~/Downloads and
   similar), checks it is NTSC 1.02, extracts it to ~/.local/share/meelemod,
   applies the mod, adds "Melee Mod" to your app menu and starts Dolphin.
   If it cannot find the disc, point it there:   sh setup.sh /path/to/melee.iso
3. Next time, start "Melee Mod" from the app menu, or run:
   sh ~/.local/share/meelemod/play.sh

Updating: unzip the new version and run sh setup.sh again. The game is not
extracted again, only the mod is re-applied.

Other options:
   sh setup.sh --no-launch     install without starting Dolphin
   sh setup.sh --uninstall     remove the installed copy and menu entry

Your disc is never changed. Settings use spare save bits, so memory card saves
stay vanilla compatible. Savestates from other builds do not work, so reboot
the game after updating.

Manual patching without the script:
   python3 install.py install YourMelee.iso MeleeMod.iso
   python3 install.py install --dol main.dol main.mod.dol
