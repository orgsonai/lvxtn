# LVXTN

[English](README.md) | 日本語

**LVXTN**（ルクストン、/ˈlʌkstən/）は、動画・音楽・画像を、ひとつの窓で開く Linux アプリです。

フォルダを開くと、動画も音楽も画像も同じ一覧に並びます。種類ごとの画面の切り替えはありません。
音楽を流したまま、写真をめくれます。

**状態: 開発中。** 書いてあるもの:

- 動画・DVD のメニュー・音楽・画像を、同じ一覧とタブで開く
- 画像と動画の拡大・移動・回転・反転、スクリーンショット
- 動く GIF などの再生とコマ送り・コマ戻し
- 色の調整と LUT（`.cube`）。画像と動画に同じものが効く
- 画像の編集（切り抜き・傾き・文字・線・ぼかし・大きさ）と、選んだ画像へのまとめての編集。元の画像は残る
- 小さい画像・動画を大きく見る時に、輪郭を整える。めくる先の画像は先に読んでおく
- スライドショー、区切り（チャプター）の自動検索、範囲の繰り返し
- 動画を前に止めた所から始める
- 動画と画像のタブを、別の窓に切り離して並べて見る
- タブを窓の外で離すと、新しく立ち上げた窓で続きから開く。別の窓へ入れると、その窓のタブになる
- 動画の速度・縦横比・コマ送り、字幕と音声の切り替え（2 つ同時、ずれ、大きさ、文字コード）
- プレイリスト（M3U8）と、曲ごとの音量を揃えて聴くこと。シャッフル、曲間なしの再生、見つからない曲の探し直し
- 歌詞とジャケット。`.lrc` `.ass` `.srt` `.txt` か曲の中の歌詞を使い、文字ごとの時刻があればカラオケのように色が進む
- 音楽のタブに、曲に合わせて動く映像（19 種類）。使うものを選べて、ランダムにすると時間ごとになめらかに替わる
- 歌詞に時刻を付ける画面。行の頭から、文字ごとまで
- 曲の編集。波形を見ながらいらない所を消し、波形の合う所でつなぐ。フェードと音量も付けて、別名で書き出す
- 再生位置の線を指すと、そこの小さな絵が出る。色の縞模様の軽減と、HDR の動画の直し方も選べる
- MIDI（`.mid`・`.kar` など）。FluidSynth で、選んだ音色（SoundFont）を使って鳴らす。`.kar` の中の歌詞も、カラオケのように流れる
- イコライザー、クロスフェード、CUE シート。音の出口（スピーカーや USB DAC）を選べる
- 登録したフォルダの曲を、アーティスト・アルバム・曲名で探す
- メディアキー（MPRIS）
- プレイリストをまとめて変換（FLAC・ALAC・WAV・Opus・MP3・AAC・Vorbis）。動画は動画のままでも、音だけでも変換できる。音量は、決めた大きさに揃えるか、決めた量だけ動かせる。元のファイルには書きません
- プレイリストの曲を、空けたり重ねたり、段を分けて同時に鳴らしたりして、1 つの曲につなぐ
- 一覧の並び順を変える。今のフォルダの中を、奥のフォルダまで探す
- 12 の言語: 日本語・英語・中国語（簡体字・繁体字）・韓国語・スペイン語・ポルトガル語（ブラジル）・フランス語・ドイツ語・イタリア語・ロシア語・インドネシア語。設定で選べる
- 設定の画面と、キー・マウスの割り当て。設定はファイルに書き出して、別の PC で読み込める
- NAS（`smb://`・`sftp://` など）と `https://` のファイルを開く（`Ctrl+L`）。今の位置から決めた割合だけ先を、いつも確保しておく。つなぐのは自分で開いた場所だけで、パスワードはファイルに残さない
- ZIP・CBZ をフォルダのように開く。2 枚を並べた見開き（`W`）と、右から左へのめくり（`Shift+W`）
- モニターの色のファイル（ICC）と、ほかのアプリの音と混ぜない出し方も選べる
- 小さい動画と画像を、AI で細かく描き直して見る（最初は切。`H` で入れる）。インターネットには接続せず、この PC の中だけで計算する。動画は「まとめて変換」でファイルにも残せる

## 対象

ディストリビューションやデスクトップ環境を問わない Linux（X11 / Wayland、x86_64 / aarch64）

## 入れ方

[Releases](https://github.com/orgsonai/lvxtn/releases/latest) から取ってください（特に書いていなければ x86_64）。

| 使っているもの | ファイル | 入れ方 |
|---|---|---|
| 最近のディストリビューションならどれでも（Ubuntu 22.04・Debian 12・Fedora 36 以降など） | `LVXTN-*-x86_64.AppImage` | `chmod +x LVXTN-*.AppImage` してから開く |
| Ubuntu・Debian・Linux Mint | `lvxtn_*_amd64.deb` | `sudo apt install ./lvxtn_*_amd64.deb` |
| Fedora・openSUSE | `lvxtn-*.x86_64.rpm` | `sudo dnf install ./lvxtn-*.x86_64.rpm`（openSUSE は `sudo zypper install`） |
| Arch Linux | `lvxtn-*-x86_64.pkg.tar.zst` | `sudo pacman -U lvxtn-*.pkg.tar.zst` |
| Alpine Linux edge（x86_64・aarch64） | `lvxtn-*-<arch>.apk` | `sudo apk add --allow-untrusted ./lvxtn-*.apk` |

AppImage・`.deb`・`.rpm` には Qt・libmpv・FFmpeg を入れてあります。多くのディストリビューションには、LVXTN に要る版がまだ無いためです。Alpine 用には画像の AI がありません（Alpine に ncnn が無いため）。
MIDI を鳴らすには、音色も入れてください: `soundfont-fluid`（Arch）、`fluid-soundfont-gm`（Debian・Ubuntu・Fedora）、`soundfont-timgm`（Alpine）。

## 組み立て

Qt 6.8 以上、libmpv 0.42 以上、FFmpeg（`ffmpeg` と `ffprobe`）、CMake、Ninja、C++20 のコンパイラが要ります。Arch Linux の例:

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-shadertools qt6-tools qt6-wayland mpv ffmpeg smbclient fluidsynth soundfont-fluid
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/lvxtn フォルダかファイル   # DVD は ISO・フォルダ・/dev/sr0
sudo cmake --install build         # メニューと「このアプリで開く」に出したい時
```

動画を AI で描き直してファイルに残すには、FFmpeg に `libplacebo` が要ります。画像の AI には、Vulkan の使える [ncnn](https://github.com/Tencent/ncnn)（Arch では `ncnn`）も要ります。無ければ、その機能だけを外して組み立てます。`smbclient` が無い時は、NAS をフォルダ越しに読みます。MIDI を鳴らすには `fluidsynth` と音色（Arch では `soundfont-fluid`、Debian・Ubuntu・Fedora では `fluid-soundfont-gm`）が要ります。

### Arch Linux のパッケージ

コミット済みの内容から作ります。入れると、メニューと「このアプリで開く」に出ます。

```sh
cd packaging/arch
mkdir -p /tmp/lvxtn-pkg
BUILDDIR=/tmp/lvxtn-pkg SRCDEST=/tmp/lvxtn-pkg PKGDEST=/tmp/lvxtn-pkg makepkg -f
sudo pacman -U /tmp/lvxtn-pkg/lvxtn-git-*.pkg.tar.zst
```

## 同梱しているもの

- 動画の AI: Anime4K（MIT）、FSRCNNX（LGPL-3.0-or-later）。`src/shaders/mpv/`
- 画像の AI: Real-ESRGAN（BSD-3-Clause）、Real-CUGAN（MIT）の学習済みモデル。`src/enhance/models/`

AppImage・`.deb`・`.rpm` には、ほかに Qt（LGPL-3.0）、FFmpeg（GPL-3.0。x264・x265 なども入れて組み立てたもの）、libmpv（GPL-2.0-or-later）、libplacebo（LGPL-2.1）、dav1d（BSD-2-Clause）、ncnn（BSD-3-Clause）、FluidSynth（LGPL-2.1）と、それらが使う Ubuntu 22.04 の部品が入っています。元の版は `packaging/appimage/inside.sh` に書いてあり、この台本がそれぞれのソースを取ってきて組み立てます。

## ライセンス

GPL-3.0-or-later
