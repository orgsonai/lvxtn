#!/bin/sh
# Alpine Linux に LVXTN を組み立てて入れる。root で:
#   sh install.sh [ソースの .tar.gz かフォルダ]   （省くと、この台本の隣の lvxtn-src.tar.gz）
# LVXTN に要る版（Qt 6.8 以上・mpv 0.42 以上）は edge にしか無いので、edge の部品を使う。
# 画像の AI（ncnn）は Alpine に無いので外す。ほかの機能は同じ
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${1:-$HERE/lvxtn-src.tar.gz}
WORK=/tmp/lvxtn-alpine
JOBS=${JOBS:-4} # メモリが足りなくならないよう、控えめに
LOG=$HERE/lvxtn-install-alpine.log

[ "$(id -u)" = 0 ] || { echo "root で動かしてください"; exit 1; }
[ -e "$SRC" ] || { echo "ソースが見つかりません: $SRC"; exit 1; }
: > "$LOG"
stop() { echo "失敗しました: $1（記録: $LOG）"; exit 1; }

if ! grep -q '/edge/' /etc/apk/repositories; then
    echo "この Alpine は $(cat /etc/alpine-release) です。LVXTN に要る mpv 0.42 は edge にしかありません。"
    printf "Alpine を edge に上げてから入れます。よいですか？ [y/N] "
    read -r answer
    [ "$answer" = y ] || [ "$answer" = Y ] || { echo "やめました"; exit 1; }
    cp /etc/apk/repositories /etc/apk/repositories.before-lvxtn
    printf 'https://dl-cdn.alpinelinux.org/alpine/edge/main\nhttps://dl-cdn.alpinelinux.org/alpine/edge/community\n' > /etc/apk/repositories
    echo "1/4 Alpine を edge に上げます（元の設定は /etc/apk/repositories.before-lvxtn）"
    { apk update && apk upgrade --available; } >> "$LOG" 2>&1 || stop "edge に上げられません"
else
    echo "1/4 edge の部品を使います"
fi

echo "2/4 足りない部品を入れます"
apk add build-base cmake samurai pkgconf qt6-qtbase-dev qt6-qtdeclarative-dev qt6-qtshadertools-dev qt6-qttools-dev \
    qt6-qtwayland qt6-qtsvg qt6-qtimageformats mpv-dev ffmpeg zlib-dev samba-dev fluidsynth soundfont-timgm font-noto-cjk \
    >> "$LOG" 2>&1 || stop "部品を入れられません"

echo "3/4 組み立てます（途中の様子は $LOG）"
rm -rf "$WORK"
mkdir -p "$WORK/src"
if [ -d "$SRC" ]; then cp -r "$SRC"/. "$WORK/src"; else tar xzf "$SRC" -C "$WORK/src" --strip-components=1; fi
{ cmake -S "$WORK/src" -B "$WORK/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DLVXTN_AI=OFF \
    && cmake --build "$WORK/build" --target lvxtn -j "$JOBS"; } >> "$LOG" 2>&1 || stop "組み立てられません"

echo "4/4 入れます"
cmake --install "$WORK/build" >> "$LOG" 2>&1 || stop "入れられません"
cp "$WORK/build/install_manifest.txt" /usr/local/share/lvxtn-files.txt 2>/dev/null || true
rm -rf "$WORK"
echo "済みました。開く時: z2run lvxtn（z2term 以外では lvxtn）"
echo "消す時: xargs rm -f < /usr/local/share/lvxtn-files.txt"
