#!/bin/bash
# AppImage を作る。古めの Linux（Ubuntu 22.04、glibc 2.35）の中で組み立て、要る部品を全部入れるので、
# Ubuntu 22.04・Debian 12・Fedora 36 以降など、多くのディストリビューションでそのまま動く。
# 使い方: bash packaging/appimage/build.sh   （Docker が要る。コミット済みの内容から作る）
# 出来上がり: /tmp/lvxtn-appimage/out/LVXTN-<版>-x86_64.AppImage
# 組み立てた部品（Qt・FFmpeg・libmpv など）は /tmp/lvxtn-appimage に残り、2 回目からは作り直さない
set -euo pipefail
SRC=$(cd "$(dirname "$0")/../.." && pwd)
WORK=${WORK:-/tmp/lvxtn-appimage}
mkdir -p "$WORK"
rm -rf "$WORK/src"
mkdir -p "$WORK/src"
git -C "$SRC" archive HEAD | tar -x -C "$WORK/src"
# x265 がメモリの置き場を決める呼び出し（set_mempolicy）を許す
docker run --rm --cap-add=SYS_NICE -v "$WORK:/work" -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" ubuntu:22.04 \
    bash /work/src/packaging/appimage/inside.sh 2>&1 | tee "$WORK/log"
ls -la "$WORK"/out/*.AppImage
