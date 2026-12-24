# LVXTN（ルクストン）

動画・音楽・画像を、ひとつの窓で開く Linux アプリ。

フォルダを開くと、動画も音楽も画像も同じ一覧に並びます。種類ごとの画面の切り替えはありません。
音楽を流したまま、写真をめくれます。

**状態: 開発中。** 書いてあるもの:

- 動画・DVD のメニュー・音楽・画像を、同じ一覧とタブで開く
- 画像と動画の拡大・移動・回転・反転、スクリーンショット
- 動く GIF などの再生とコマ送り・コマ戻し
- 色の調整。画像と動画に同じものが効く
- 動画を前に止めた所から始める
- 動画の速度・縦横比・コマ送り、字幕と音声の切り替え（2 つ同時、ずれ、大きさ、文字コード）
- プレイリスト（M3U8）と、曲ごとの音量を揃えて聴くこと。シャッフル、曲間なしの再生、見つからない曲の探し直し
- 歌詞とジャケット。`.lrc` `.ass` `.srt` `.txt` か曲の中の歌詞を使い、文字ごとの時刻があればカラオケのように色が進む
- メディアキー（MPRIS）
- プレイリストをまとめて変換（FLAC・ALAC・WAV・Opus・MP3・AAC・Vorbis）。元のファイルには書きません
- 設定の画面と、キー・マウスの割り当て。設定はファイルに書き出して、別の PC で読み込める

LUT・高画質化はこれからです。

## 対象

ディストリビューションやデスクトップ環境を問わない Linux（X11 / Wayland、x86_64 / aarch64）

## 組み立て

Qt 6.8 以上、libmpv 0.42 以上、FFmpeg（`ffmpeg` と `ffprobe`）、CMake、Ninja、C++20 のコンパイラが要ります。Arch Linux の例:

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-shadertools qt6-wayland mpv ffmpeg
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/lvxtn フォルダかファイル   # DVD は ISO・フォルダ・/dev/sr0
```

## ライセンス

GPL-3.0-or-later
