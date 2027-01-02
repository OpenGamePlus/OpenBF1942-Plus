#!/usr/bin/env bash
# OpenBF1942-Plus launcher.
#   ./play.sh                      the original main menu (Singleplay, Instant battle: a skirmish)
#   ./play.sh <level> [options]    e.g. ./play.sh Wake --play 1, ./play.sh Market_Garden --play 2 --drive Sherman
#   ./server.sh [level] [options]  the server (Berlin without a level), through this same script
# The Battlefield 1942 folder (the one with Mods/) is asked once and kept in bf1942_dir.txt.
# Console output is also written to play.log / server.log: attach it to bug reports.
set -o pipefail
cd -- "$(dirname -- "$(readlink -f -- "$0")")" || exit 1
program=obf_mapview log=play.log
if [ "$1" = --server ]; then program=obf_server log=server.log; shift; fi

missing=$(ldd "./$program" | awk '/not found/ {print $1}' | sort -u)
if [ -n "$missing" ]; then
    echo "Missing on this system:" $missing
    echo "  Debian, Ubuntu, Mint:  sudo apt install libsdl2-2.0-0 libepoxy0"
    echo "  Fedora:                sudo dnf install SDL2 libepoxy"
    echo "  Arch, Manjaro:         sudo pacman -S sdl2-compat libepoxy"
    echo "A missing GLIBC or GLIBCXX version means an older system than this build is for: build from source."
    exit 1
fi

dir=
[ -d ../Mods/bf1942 ] && dir=..
[ -d Mods/bf1942 ] && dir=.
[ -f bf1942_dir.txt ] && IFS= read -r dir < bf1942_dir.txt
while [ ! -d "$dir/Mods/bf1942" ]; do
    [ -n "$dir" ] && echo "Not found: $dir/Mods/bf1942"
    IFS= read -r -p "Battlefield 1942 folder (the one with Mods): " dir || exit 1
    dir=${dir#[\"\']} dir=${dir%[\"\']} dir=${dir/#\~\//$HOME/}
done
printf '%s\n' "$dir" > bf1942_dir.txt

if [ $program = obf_server ]; then
    [ $# -eq 0 ] && set -- Berlin
    echo "To join with the original game, in its folder:"
    echo "  BF1942.exe +restart 1 +game bf1942 +joinServer SERVER_IP:14567 +isInternet 0"
    echo "SERVER_IP: this PC's address, or 127.0.0.1 on this same PC. Ctrl+C stops the server."
elif [ $# -eq 0 ]; then
    set -- --menu
fi
rm -f update.txt
OBF_LAUNCHER=1 "./$program" "$dir" bf1942 "$@" 2>&1 | tee "$log"
if [ $program = obf_mapview ] && [ -f update.txt ]; then ./update.sh; exec ./play.sh; fi
