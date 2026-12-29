#!/bin/bash
# Alpine edge 用のパッケージ（.apk）を、Docker の中で作る。
# 使い方: bash packaging/alpine/build.sh [x86_64|aarch64]   （aarch64 は qemu-user-static が要る）
# 出来上がり: /tmp/lvxtn-alpine/out/<arch>/lvxtn-<版>-r0.apk。鍵は使い捨てなので、入れる時は --allow-untrusted
set -euo pipefail
ARCH=${1:-x86_64}
case $ARCH in x86_64) PLATFORM=linux/amd64 ;; aarch64) PLATFORM=linux/arm64 ;; *) echo "知らない arch: $ARCH"; exit 1 ;; esac
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=${WORK:-/tmp/lvxtn-alpine}
mkdir -p "$WORK/out"
cp "$HERE/APKBUILD" "$WORK/APKBUILD"
docker run --rm --platform "$PLATFORM" -v "$WORK:/work" -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" alpine:edge sh -c '
    set -e
    apk add -q alpine-sdk sudo > /dev/null
    adduser -D builder && addgroup builder abuild && echo "builder ALL=(ALL) NOPASSWD: ALL" > /etc/sudoers.d/builder
    mkdir -p /home/builder/lvxtn && cp /work/APKBUILD /home/builder/lvxtn/ && chown -R builder /home/builder
    # 組み立てに要る部品は root で先に入れる（qemu で真似している時は、abuild が root に切り替われない）
    apk add -q $(. /home/builder/lvxtn/APKBUILD; echo $depends $makedepends) > /dev/null
    # 使い捨ての鍵を作り、この中で信用する鍵にする（しないと、最後の一覧を作る所で止まる）
    # 新しい abuild は、鍵を ~/.config/abuild に置く
    su builder -c "abuild-keygen -a -n > /dev/null 2>&1"
    cp /home/builder/.config/abuild/*.rsa.pub /etc/apk/keys/
    # 置き場は abuild の版で変わるので、はっきり決める
    su builder -c "cd ~/lvxtn && abuild checksum && REPODEST=/home/builder/out abuild -d"
    mkdir -p /work/out
    cp -r /home/builder/out/*/* /work/out/
    cp /home/builder/lvxtn/APKBUILD /work/APKBUILD.checked
    chown -R "$HOST_UID:$HOST_GID" /work'
ls -la "$WORK/out/$ARCH/"
