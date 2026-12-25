#!/bin/sh
# installs meelemod from your own melee disc and starts it in dolphin
# usage: sh setup.sh [path/to/melee disc] [--no-launch] [--uninstall]
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
DEST="$DATA/meelemod"
GAME="$DEST/game"
DESKTOP="$DATA/applications/meelemod.desktop"
FLATPAK_ID=org.DolphinEmu.dolphin-emu
VANILLA_SHA1=08e0bf20134dfcb260699671004527b2d6bb1a45
DISC=""
LAUNCH=1

say() { printf 'meelemod: %s\n' "$*"; }
die() { printf 'meelemod: %s\n' "$*" >&2; exit 1; }

for arg in "$@"; do
    case "$arg" in
    --no-launch) LAUNCH=0 ;;
    --uninstall)
        rm -rf "$DEST" "$DESKTOP"
        say "removed $DEST and the menu entry, your disc and saves are untouched"
        exit 0
        ;;
    -h | --help)
        sed -n '2,3p' "$0"
        exit 0
        ;;
    *) DISC="$arg" ;;
    esac
done

command -v python3 >/dev/null || die "python3 is required (sudo pacman -S python)"
chmod +x "$HERE/nodtool"

if command -v dolphin-emu >/dev/null; then
    DOLPHIN="dolphin-emu"
elif command -v flatpak >/dev/null && flatpak info "$FLATPAK_ID" >/dev/null 2>&1; then
    DOLPHIN="flatpak run $FLATPAK_ID"
else
    die "dolphin not found, install dolphin-emu or the $FLATPAK_ID flatpak"
fi

# ntsc 1.02 is game id GALE01 revision 2, the only version the patch fits
is_melee() {
    info=$("$HERE/nodtool" --no-color info "$1" 2>/dev/null) || return 1
    printf '%s\n' "$info" | grep -q "Game ID: GALE01" &&
        printf '%s\n' "$info" | grep -q "Revision 2"
}

# dolphin's own game folders first, then the usual places
search_dirs() {
    for ini in "$HOME/.config/dolphin-emu/Dolphin.ini" \
        "$HOME/.var/app/$FLATPAK_ID/config/dolphin-emu/Dolphin.ini" \
        "$HOME/.local/share/dolphin-emu/Config/Dolphin.ini"; do
        [ -f "$ini" ] && sed -n 's/^ISOPath[0-9]* *= *//p' "$ini"
    done
    for dir in Games games ROMs Roms roms Emulation Downloads Documents Desktop; do
        printf '%s\n' "$HOME/$dir"
    done
}

find_disc() {
    search_dirs | while IFS= read -r dir; do
        [ -d "$dir" ] || continue
        find -L "$dir" -maxdepth 4 -type f \( -iname '*.iso' -o -iname '*.gcm' \
            -o -iname '*.ciso' -o -iname '*.rvz' -o -iname '*.gcz' \
            -o -iname '*.wia' -o -iname '*.nfs' \) 2>/dev/null
    done | while IFS= read -r file; do
        if is_melee "$file"; then
            printf '%s\n' "$file"
            break
        fi
    done
}

vanilla_ok() {
    [ -f "$GAME/sys/main.vanilla.dol" ] &&
        [ "$(sha1sum "$GAME/sys/main.vanilla.dol" | cut -d' ' -f1)" = "$VANILLA_SHA1" ]
}

# the game is extracted once, later runs only re-patch, so updates are quick
if ! vanilla_ok; then
    if [ -z "$DISC" ]; then
        say "looking for your Melee disc..."
        DISC=$(find_disc)
        [ -n "$DISC" ] || die "no NTSC 1.02 Melee disc found, run: sh setup.sh /path/to/melee.iso"
    fi
    [ -f "$DISC" ] || die "no such file: $DISC"
    is_melee "$DISC" || die "$DISC is not NTSC 1.02 Melee (GALE01 revision 2)"
    say "using $DISC"
    say "extracting the game to $GAME, about 1.4 GB..."
    rm -rf "$GAME" "$GAME.tmp"
    mkdir -p "$DEST"
    "$HERE/nodtool" --no-color extract -q "$DISC" "$GAME.tmp"
    mv "$GAME.tmp" "$GAME"
    cp "$GAME/sys/main.dol" "$GAME/sys/main.vanilla.dol"
    vanilla_ok || die "the extracted main.dol is not vanilla 1.02, use a clean disc dump"
fi

say "patching main.dol..."
python3 "$HERE/install.py" install --dol --patch "$HERE/meelemod.patch" \
    "$GAME/sys/main.vanilla.dol" "$GAME/sys/main.dol" >/dev/null

# mod files are new files only, the old set goes first so removed stages and
# costumes leave
rm -f "$GAME"/files/GrMd[0-9][0-9].dat "$GAME/files/MdList.dat" \
    "$GAME/files/MnSlMod.dat" "$GAME/files/IfMod.dat" \
    "$GAME/files/GmTtMod.dat" \
    "$GAME"/files/Pl[A-Z][a-z]Md[0-9][0-9].dat "$GAME/files/MdCoList.dat" \
    "$GAME/files/MnSlCoMd.dat" "$GAME/files/IfCoMd.dat" \
    "$GAME"/files/audio/md[0-9][0-9]_[0-9].hps
if [ -d "$HERE/files" ]; then
    say "installing mod files..."
    cp -R "$HERE/files/." "$GAME/files/"
fi

cat >"$DEST/play.sh" <<EOF
#!/bin/sh
cd "$DEST" || exit 1
exec $DOLPHIN -C Dolphin.Core.MMU=True -e "$GAME/sys/main.dol"
EOF
chmod +x "$DEST/play.sh"

mkdir -p "$(dirname "$DESKTOP")"
cat >"$DESKTOP" <<EOF
[Desktop Entry]
Type=Application
Name=Melee Mod
Comment=Super Smash Bros. Melee with meelemod
Exec=sh "$DEST/play.sh"
Icon=dolphin-emu
Categories=Game;
EOF

say "installed. Start it from your app menu (Melee Mod) or run: sh $DEST/play.sh"
if [ "$LAUNCH" -eq 1 ]; then
    say "starting Dolphin..."
    exec sh "$DEST/play.sh"
fi
