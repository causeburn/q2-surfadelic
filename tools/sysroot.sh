#!/bin/sh
# Fetches the Q2's own C and ALSA libraries, to link against, from a pinned Q2 Pod release.
# Headers come from the distribution: apt install libc6-dev-mipsel-cross libasound2-dev squashfs-tools
set -eu
out=${1:-"$HOME/.cache/q2/surfadelic-sysroot"}
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
curl -fsSL --retry 3 https://github.com/DiamondBond/q2-pod/releases/download/1.9.5/update.tar -o "$tmp/update.tar"
echo "c62c565bc193c3555b46499f17d965f8c54ae86e4907c118cb06ab679379bf01  $tmp/update.tar" | sha256sum -c -
tar -xOf "$tmp/update.tar" recovery-update/rootfs.squashfs > "$tmp/root.sq"
unsquashfs -q -n -d "$tmp/root" "$tmp/root.sq" lib usr/lib usr/share/alsa > /dev/null
cp -a "$tmp/root/." "$out/"
# the ALSA headers alone, so nothing from this PC's own C library is seen
mkdir -p "$out/include/gnu" && cp -r /usr/include/alsa "$out/include/"
cp /usr/mipsel-linux-gnu/include/gnu/stubs-o32_hard.h "$out/include/gnu/stubs-o32_hard_2008.h" # the same list, under the name -mnan=2008 asks for
