#!/usr/bin/env bash
# Installs the release named in update.txt, which the menu writes when the player says yes; play.sh runs it and starts
# the game again. Only the package's own files are replaced; the old ones stay in previous/.
cd -- "$(dirname -- "$(readlink -f -- "$0")")" || exit 1
IFS= read -r version < update.txt
rm -f update.txt
give_up() { rm -rf update.tmp; read -r -p "Not updated: $1. Enter starts the version you have. "; exit 1; }
[[ $version =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]] || give_up "no version"
name=OpenBF1942-Plus-$version-linux-x86_64 site=OpenGamePlus/OpenBF1942-Plus/releases
echo "Downloading OpenBF1942-Plus $version"
rm -rf update.tmp && mkdir update.tmp || give_up "this folder cannot be written"
# The SHA-256 that GitHub states for the package
sum=$(curl -sfL --proto-redir =https -m 30 "https://api.github.com/repos/$site/tags/$version" | tr ',' '\n' |
    awk -v name="\"$name.tar.gz\"" '/"name":/ {ours = index($0, name)} ours && match($0, /sha256:[0-9a-f]+/) {print substr($0, RSTART + 7, 64); exit}')
[ ${#sum} -eq 64 ] || give_up "GitHub does not tell of the package"
curl -fL --proto-redir =https -o update.tmp/package "https://github.com/$site/download/$version/$name.tar.gz" || give_up "the download failed"
echo "$sum  update.tmp/package" | sha256sum -c --quiet || give_up "the download is damaged"
tar xzf update.tmp/package -C update.tmp && [ -x "update.tmp/$name/obf_mapview" ] && [ -f "update.tmp/$name/play.sh" ] || give_up "the package cannot be read"
rm -rf previous && mkdir previous || give_up "this folder cannot be written"
for new in "update.tmp/$name"/*; do
    f=${new##*/}
    if { [ ! -e "$f" ] || mv -- "$f" previous/; } && mv -- "$new" .; then continue; fi
    cp -af previous/. .
    give_up "$f could not be replaced"
done
rm -rf update.tmp
echo "Updated to $version. The version before is in the folder previous."
