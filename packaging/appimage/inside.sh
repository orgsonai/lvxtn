#!/bin/bash
# Docker の Ubuntu 22.04 の中で動く（build.sh から呼ぶ）。/work/src が元、/work が作業場所
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
W=/work
D=$W/deps # ソースから組み立てた部品の置き場
S=$W/sources
J=$(nproc)

# 使う版。LVXTN が要るのは Qt 6.8 以上・libmpv 0.42 以上
QT=6.13.0
FFMPEG=n9.1
MPV=v0.42.0
PLACEBO=v7.387.0
NCNN=20261020
VULKAN_HEADERS=v1.4.365 # 1.4.370 では、FFmpeg 9.1 が使う VK_KHR_portability_subset が消えている
NV_HEADERS=n12.2.72.0
DAV1D=1.6.0 # Ubuntu 22.04 のもの（0.9）は、FFmpeg 9 には古い

step() { echo; echo "=== $* ==="; }
done_mark() { touch "$D/.$1"; }
built() { [ -f "$D/.$1" ]; }

step 道具と、Ubuntu にある部品を入れる
apt-get update -qq
apt-get install -y -qq --no-install-recommends build-essential git curl ca-certificates pkg-config nasm file patchelf \
    python3-pip python3-jinja2 python3-markupsafe \
    libass-dev libdvdnav-dev libdvdread-dev libva-dev libvdpau-dev libdrm-dev libegl-dev libgl-dev libgles-dev \
    libx11-dev libxext-dev libxrandr-dev libxpresent-dev libxss-dev libxkbcommon-dev libpulse-dev libasound2-dev \
    libx264-dev libx265-dev libsvtav1enc-dev libopus-dev libmp3lame-dev libvorbis-dev libvpx-dev libwebp-dev libzimg-dev \
    glslang-dev glslang-tools libvulkan-dev zlib1g-dev libzstd-dev libfontconfig1-dev libfreetype-dev \
    libxcb1 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 \
    libxcb-xfixes0 libxcb-xinerama0 libxcb-xkb1 libxkbcommon-x11-0 libxcb-sync1 libxcb-shm0 libxcb-util1 \
    libwayland-client0 libwayland-cursor0 libwayland-egl1 libdbus-1-3 libgl1 libegl1 libopengl0 libglib2.0-0 \
    fluidsynth xvfb > /dev/null
pip3 install -q 'meson>=1.3' ninja aqtinstall 'cmake>=3.28'
export PATH=/usr/local/bin:$D/bin:$PATH
export PKG_CONFIG_PATH=$D/lib/pkgconfig:$D/share/pkgconfig
export LD_LIBRARY_PATH=$D/lib
mkdir -p "$D" "$S"

if ! built qt; then
    step "Qt $QT（Qt 公式の組み立て済みのもの）"
    aqt install-qt -O "$W/qt" linux desktop "$QT" linux_gcc_64 -m qtshadertools qtimageformats
    done_mark qt
fi
QTDIR=$W/qt/$QT/gcc_64

if ! built headers; then
    step Vulkan と NVIDIA のヘッダー
    rm -rf "$S/vkh" "$S/nvh"
    git clone -q --depth 1 -b "$VULKAN_HEADERS" https://github.com/KhronosGroup/Vulkan-Headers.git "$S/vkh"
    cmake -S "$S/vkh" -B "$S/vkh/build" -DCMAKE_INSTALL_PREFIX="$D" > /dev/null && cmake --install "$S/vkh/build" > /dev/null
    git clone -q --depth 1 -b "$NV_HEADERS" https://github.com/FFmpeg/nv-codec-headers.git "$S/nvh"
    make -C "$S/nvh" PREFIX="$D" install > /dev/null
    done_mark headers
fi

if ! built placebo; then
    step "libplacebo $PLACEBO"
    rm -rf "$S/placebo"
    git clone -q --depth 1 --recursive -b "$PLACEBO" https://github.com/haasn/libplacebo.git "$S/placebo"
    meson setup "$S/placebo/build" "$S/placebo" --prefix="$D" --libdir=lib --buildtype=release \
        -Dvulkan=enabled -Dvulkan-registry="$D/share/vulkan/registry/vk.xml" -Dglslang=enabled -Dshaderc=disabled \
        -Dopengl=enabled -Dd3d11=disabled -Ddemos=false -Dtests=false
    ninja -C "$S/placebo/build" install > /dev/null
    done_mark placebo
fi

if ! built dav1d; then
    step "dav1d $DAV1D"
    rm -rf "$S/dav1d"
    git clone -q --depth 1 -b "$DAV1D" https://code.videolan.org/videolan/dav1d.git "$S/dav1d"
    meson setup "$S/dav1d/build" "$S/dav1d" --prefix="$D" --libdir=lib --buildtype=release -Denable_tools=false -Denable_tests=false > /dev/null
    ninja -C "$S/dav1d/build" install > /dev/null
    done_mark dav1d
fi

if ! built ffmpeg; then
    step "FFmpeg $FFMPEG"
    rm -rf "$S/ffmpeg"
    git clone -q --depth 1 -b "$FFMPEG" https://github.com/FFmpeg/FFmpeg.git "$S/ffmpeg"
    (cd "$S/ffmpeg" && ./configure --prefix="$D" --enable-shared --disable-static --disable-doc --disable-debug \
        --enable-gpl --enable-version3 --extra-cflags="-I$D/include" --extra-ldflags="-L$D/lib" \
        --enable-libx264 --enable-libx265 --enable-libsvtav1 --enable-libopus --enable-libmp3lame --enable-libvorbis \
        --enable-libdav1d --enable-libvpx --enable-libwebp --enable-libzimg --enable-libass --enable-libfreetype --enable-libplacebo --enable-vulkan \
        --enable-vaapi --enable-vdpau --enable-libdrm --enable-ffnvcodec --enable-nvenc --enable-nvdec > "$W/ffmpeg.log" 2>&1 \
        && make -j"$J" >> "$W/ffmpeg.log" 2>&1 && make install >> "$W/ffmpeg.log" 2>&1) \
        || { tail -20 "$S/ffmpeg/ffbuild/config.log"; tail -20 "$W/ffmpeg.log"; exit 1; }
    done_mark ffmpeg
fi

if ! built mpv; then
    step "libmpv $MPV"
    rm -rf "$S/mpv"
    git clone -q --depth 1 -b "$MPV" https://github.com/mpv-player/mpv.git "$S/mpv"
    meson setup "$S/mpv/build" "$S/mpv" --prefix="$D" --libdir=lib --buildtype=release \
        -Dlibmpv=true -Dcplayer=false -Dlua=disabled -Djavascript=disabled -Dmanpage-build=disabled \
        -Ddvdnav=enabled -Dpulse=enabled -Dalsa=enabled -Dpipewire=disabled -Dvaapi=enabled -Dgl=enabled -Degl=enabled
    ninja -C "$S/mpv/build" install > /dev/null
    done_mark mpv
fi

if ! built ncnn; then
    step "ncnn $NCNN（画像の AI）"
    rm -rf "$S/ncnn"
    git clone -q --depth 1 --recursive --shallow-submodules -b "$NCNN" https://github.com/Tencent/ncnn.git "$S/ncnn"
    cmake -S "$S/ncnn" -B "$S/ncnn/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$D" \
        -DNCNN_VULKAN=ON -DNCNN_SIMPLEVK=ON -DNCNN_SHARED_LIB=OFF -DNCNN_BUILD_TOOLS=OFF -DNCNN_BUILD_EXAMPLES=OFF \
        -DNCNN_BUILD_BENCHMARK=OFF -DNCNN_BUILD_TESTS=OFF > /dev/null
    cmake --build "$S/ncnn/build" > /dev/null && cmake --install "$S/ncnn/build" > /dev/null
    done_mark ncnn
fi

step LVXTN
VERSION=$(sed -n 's/^project(lvxtn VERSION \([0-9.]*\).*/\1/p' "$W/src/CMakeLists.txt")
rm -rf "$W/build" "$W/AppDir"
cmake -S "$W/src" -B "$W/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_PREFIX_PATH="$QTDIR;$D" -Dncnn_DIR="$D/lib/cmake/ncnn"
cmake --build "$W/build" > /dev/null
# 並び順は言語の設定で変わる。PC と同じ日本語の設定で確かめる（C のままだと、Qt は数字を数として並べない）
# root では、ゴミ箱へ移すなど、ふつうの使い方と違う所がある。一般の利用者で動かす
# 一時ファイルはホームの下に作る（Docker の /tmp は、ゴミ箱から見てホームと別の場所になる）
id tester > /dev/null 2>&1 || useradd -m tester
# 新しく作った利用者には ~/.local/share が無く、Qt がゴミ箱を作れない（ふつうの PC にはある）
mkdir -p /home/tester/tmp /home/tester/.local/share && chown -R tester /home/tester
chown -R tester "$W/build"
(cd "$W/build" && runuser -u tester -- env PATH="$PATH" LD_LIBRARY_PATH="$LD_LIBRARY_PATH" TMPDIR=/home/tester/tmp LANG=ja_JP.UTF-8 QT_QPA_PLATFORM=offscreen \
    ctest --output-on-failure -j8 > "$W/test.log" 2>&1) \
    || { grep -E "FAIL|Loc|Actual|Expected|tests passed|Failed" "$W/test.log" | head -40; exit 1; }
grep "tests passed" "$W/test.log"
DESTDIR="$W/AppDir" cmake --install "$W/build" > /dev/null

step AppImage
# LVXTN は ffmpeg・ffprobe・fluidsynth を名前で呼ぶので、中に入れて PATH の先頭に置く。
# libGL・libasound・libfreetype などは AppImage の決まりで入れない（どのデスクトップにもある）。
# libjack だけは、fluidsynth が求めるのにデスクトップに無いことが多いので入れる（LVXTN は jack では鳴らさない）
cp "$D/bin/ffmpeg" "$D/bin/ffprobe" /usr/bin/fluidsynth "$W/AppDir/usr/bin/"
cat > "$W/AppRun" <<'RUN'
#!/bin/sh
HERE=$(dirname "$(readlink -f "$0")")
export PATH="$HERE/usr/bin:$PATH"
# 中の libva が、どのディストリビューションの GPU の部品も見つけられるように
export LIBVA_DRIVERS_PATH="${LIBVA_DRIVERS_PATH:-/usr/lib/x86_64-linux-gnu/dri:/usr/lib64/dri:/usr/lib/dri}"
exec "$HERE/usr/bin/lvxtn" "$@"
RUN
chmod +x "$W/AppRun"
cd "$W"
for tool in linuxdeploy linuxdeploy-plugin-qt; do
    [ -x "$W/$tool.AppImage" ] || curl -sSL -o "$W/$tool.AppImage" \
        "https://github.com/linuxdeploy/$tool/releases/download/continuous/$tool-x86_64.AppImage"
    chmod +x "$W/$tool.AppImage"
done
export QMAKE=$QTDIR/bin/qmake QML_SOURCES_PATHS=$W/src/src/ui EXTRA_QT_MODULES="svg;waylandclient"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so" LD_LIBRARY_PATH="$D/lib:$QTDIR/lib" LINUXDEPLOY_OUTPUT_VERSION=$VERSION
export APPIMAGE_EXTRACT_AND_RUN=1
# Wayland の上で OpenGL の絵を出す部品は、linuxdeploy-plugin-qt が入れないので、先に入れておく
# （無いと Wayland の PC では「Failed to create RHI」で窓を描けずに終わる。X11 では要らないので気づきにくい）
mkdir -p "$W/AppDir/usr/plugins"
cp -a "$QTDIR/plugins/wayland-graphics-integration-client" "$W/AppDir/usr/plugins/"
mkdir -p "$W/out"
rm -f "$W"/out/*.AppImage
extra=()
[ -x "$W/AppDir/usr/bin/lvxtn-enhance" ] && extra=(-e "$W/AppDir/usr/bin/lvxtn-enhance")
"$W/linuxdeploy.AppImage" --appdir "$W/AppDir" -e "$W/AppDir/usr/bin/lvxtn" -e "$W/AppDir/usr/bin/ffmpeg" \
    -e "$W/AppDir/usr/bin/ffprobe" -e "$W/AppDir/usr/bin/fluidsynth" "${extra[@]}" \
    -l "$(ldconfig -p | sed -n 's/.*libjack.so.0 (libc6,x86-64) => //p' | head -1)" \
    -d "$W/AppDir/usr/share/applications/com.zerotoship.lvxtn.desktop" \
    -i "$W/AppDir/usr/share/icons/hicolor/scalable/apps/com.zerotoship.lvxtn.svg" \
    --custom-apprun "$W/AppRun" --plugin qt --output appimage > "$W/linuxdeploy.log" 2>&1 || { tail -30 "$W/linuxdeploy.log"; exit 1; }
mv "$W"/LVXTN*.AppImage "$W/out/"

step ".deb と .rpm（AppImage と同じ中身を /opt/lvxtn に入れる）"
# 各ディストリビューションの Qt と libmpv は LVXTN には古いので、中に入れたまま配る。
# 使う人の PC に求めるのは、AppImage の決まりで中に入れなかった、画面と音の基本の部品だけ
apt-get install -y -qq --no-install-recommends rpm > /dev/null
R=$W/pkgroot
rm -rf "$R"
mkdir -p "$R/opt" "$R/usr/bin" "$R/usr/share/doc/lvxtn"
cp -a "$W/AppDir" "$R/opt/lvxtn"
ln -s ../../opt/lvxtn/AppRun "$R/usr/bin/lvxtn"
cp -a "$W/AppDir/usr/share/applications" "$W/AppDir/usr/share/icons" "$W/AppDir/usr/share/metainfo" "$R/usr/share/"
cp "$W/src/LICENSE" "$R/usr/share/doc/lvxtn/copyright"
# 中のものが PC から借りる部品（中に無いもの）を、実際に調べる
needs=$(find "$R/opt/lvxtn" -type f \( -name '*.so*' -o -perm -u+x \) -exec sh -c 'file -b "$1" | grep -q ELF && LD_LIBRARY_PATH="'"$R"'/opt/lvxtn/usr/lib" ldd "$1" 2>/dev/null' _ {} \; \
    | awk '$3 ~ /^\/(usr\/)?lib/ {print $3}' | sort -u)
sonames=$(for lib in $needs; do basename "$lib"; done | sort -u)
# /lib と /usr/lib は同じ場所だが、dpkg はどちらか片方の名前でしか覚えていない
debs=$(for lib in $needs; do { dpkg -S "$lib" || dpkg -S "/usr${lib#/usr}" || dpkg -S "${lib#/usr}"; } 2>/dev/null | head -1 | cut -d: -f1; done | sort -u | grep -v '^libc6$' | tr '\n' ',' | sed 's/,$//; s/,/, /g')
echo "PC から借りる部品: $(echo $sonames)"
mkdir -p "$R/DEBIAN"
cat > "$R/DEBIAN/control" <<CONTROL
Package: lvxtn
Version: $VERSION-1
Architecture: amd64
Maintainer: Zero to Ship <270548806+orgsonai@users.noreply.github.com>
Depends: libc6 (>= 2.35), $debs
Recommends: fluid-soundfont-gm, fonts-noto-cjk
Section: video
Priority: optional
Homepage: https://github.com/orgsonai/lvxtn
Description: Open videos, music and pictures in one window
 LVXTN opens videos, DVD menus, music and pictures in the same list and tabs.
 Qt, libmpv and FFmpeg are included under /opt/lvxtn.
CONTROL
dpkg-deb --root-owner-group --build "$R" "$W/out/lvxtn_${VERSION}-1_amd64.deb" > /dev/null
rm -rf "$R/DEBIAN"
requires=$(for name in $sonames; do printf 'Requires: %s()(64bit)\n' "$name"; done | grep -v 'libc.so\|libm.so\|libdl.so\|libpthread.so\|librt.so\|ld-linux')
mkdir -p "$W/rpm/SPECS"
cat > "$W/rpm/SPECS/lvxtn.spec" <<SPEC
Name: lvxtn
Version: $VERSION
Release: 1
Summary: Open videos, music and pictures in one window
License: GPL-3.0-or-later AND LGPL-3.0-or-later AND MIT AND BSD-3-Clause
URL: https://github.com/orgsonai/lvxtn
AutoReqProv: no
$requires
Recommends: fluid-soundfont-gm
%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none
%description
LVXTN opens videos, DVD menus, music and pictures in the same list and tabs.
Qt, libmpv and FFmpeg are included under /opt/lvxtn.
%install
cp -a $R/. %{buildroot}/
%files
/opt/lvxtn
/usr/bin/lvxtn
/usr/share/applications/com.zerotoship.lvxtn.desktop
/usr/share/icons/hicolor/scalable/apps/com.zerotoship.lvxtn.svg
/usr/share/metainfo/com.zerotoship.lvxtn.metainfo.xml
%license /usr/share/doc/lvxtn/copyright
SPEC
rpmbuild --quiet -bb --define "_topdir $W/rpm" "$W/rpm/SPECS/lvxtn.spec"
cp "$W"/rpm/RPMS/x86_64/lvxtn-*.rpm "$W/out/"
chown -R "${HOST_UID:-0}:${HOST_GID:-0}" "$W"
ls -la "$W/out"
