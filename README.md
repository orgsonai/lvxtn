# LVXTN

English | [日本語](README.ja.md)

**LVXTN** (/ˈlʌkstən/, *LUK-stən*) is a Linux app that opens videos, music and pictures in one window.

Open a folder and its videos, songs and pictures appear together in one list. There is no switching between modes for each kind of file.
You can keep music playing while you flip through photos.

**Status: in development.** What it does so far:

- Opens videos, DVD menus, music and pictures in the same list and tabs
- Zoom, pan, rotate and flip pictures and videos; screenshots
- Plays animated GIFs and similar files, with frame-by-frame stepping
- Color adjustments and LUTs (`.cube`), which work the same on pictures and videos
- Picture editing (crop, tilt, text, lines, blur, resize), and applying the same edits to many pictures at once. The originals are kept
- Sharpens edges when small pictures and videos are enlarged. Pictures you are about to turn to are read ahead
- Slideshows, automatic chapter detection, A-B repeat
- Videos resume where you stopped them
- Video and picture tabs can be moved to their own windows and shown side by side
- Dropping a tab outside the window opens it in a new window, continuing from where it was. Dropping it into another window makes it a tab there
- Video speed, aspect ratio and frame stepping; subtitle and audio track switching (two subtitles at once, offset, size, encoding)
- Playlists (M3U8), with volume evened out between songs. Shuffle, gapless playback, and finding songs that have moved
- Lyrics and cover art. Uses `.lrc`, `.ass`, `.srt`, `.txt` or lyrics inside the song; with per-character times, the color moves along like karaoke
- Visuals that move with the music in the music tab (19 kinds). Choose which ones to use; when shuffled, they change smoothly over time
- A screen for adding times to lyrics, from line starts down to each character
- Song editing: remove unwanted parts while looking at the waveform, and join where the waveforms match. Add fades and volume, and export a copy
- Pointing at the seek bar shows a small picture of that point. Reducing color banding and how HDR videos are shown can also be chosen
- MIDI (`.mid`, `.kar` and others), played through FluidSynth with the SoundFont of your choice. Karaoke lyrics inside `.kar` files are shown with the music
- Equalizer, crossfade, CUE sheets. The audio output (speakers, USB DAC) can be chosen
- Search songs in added folders by artist, album or title
- Media keys (MPRIS)
- Convert a whole playlist (FLAC, ALAC, WAV, Opus, MP3, AAC, Vorbis). Videos can stay videos or become sound only. Volume can be matched to a set loudness or changed by a set amount. The original files are never written to
- Join the songs of a playlist into one, with gaps, overlaps, or tracks that play at the same time
- Change the sort order of the list, and search the current folder and every folder inside it
- 12 languages: Japanese, English, Chinese (Simplified and Traditional), Korean, Spanish, Portuguese (Brazil), French, German, Italian, Russian and Indonesian. Chosen in Settings
- A settings screen and key and mouse assignments. Settings can be exported to a file and imported on another PC
- Opens files on a NAS (`smb://`, `sftp://` and others) and `https://` (`Ctrl+L`), always keeping a set share ahead of the current position loaded. It only connects to places you opened yourself, and passwords are never written to a file
- Opens ZIP and CBZ files like folders. Two-page spreads (`W`) and right-to-left page turning (`Shift+W`)
- Monitor color profiles (ICC), and an option to use the audio output without mixing in sound from other apps
- Redraws small videos and pictures in finer detail with AI (off at first; turn it on with `H`). It does not connect to the internet; everything is computed on your PC. Videos can also be saved to files with “Convert all”

## Supported systems

Linux, whatever the distribution or desktop environment (X11 / Wayland, x86_64 / aarch64)

## Building

You need Qt 6.8 or later, libmpv 0.42 or later, FFmpeg (`ffmpeg` and `ffprobe`), CMake, Ninja and a C++20 compiler. For example, on Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-declarative qt6-shadertools qt6-tools qt6-wayland mpv ffmpeg smbclient fluidsynth soundfont-fluid
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/lvxtn folder-or-file   # DVDs: an ISO, a folder or /dev/sr0
sudo cmake --install build     # to show it in the menu and in “Open with”
```

Saving AI-redrawn videos to files needs FFmpeg built with `libplacebo`. The AI for pictures also needs [ncnn](https://github.com/Tencent/ncnn) with Vulkan (`ncnn` on Arch). Without them, only those features are left out of the build. Without `smbclient`, NAS shares are read through a mounted folder. Playing MIDI needs `fluidsynth` and a SoundFont (`soundfont-fluid` on Arch, `fluid-soundfont-gm` on Debian, Ubuntu and Fedora).

### Arch Linux package

Built from what has been committed. Once installed, it appears in the menu and in “Open with”.

```sh
cd packaging/arch
mkdir -p /tmp/lvxtn-pkg
BUILDDIR=/tmp/lvxtn-pkg SRCDEST=/tmp/lvxtn-pkg PKGDEST=/tmp/lvxtn-pkg makepkg -f
sudo pacman -U /tmp/lvxtn-pkg/lvxtn-git-*.pkg.tar.zst
```

## Included third-party files

- Video AI: Anime4K (MIT), FSRCNNX (LGPL-3.0-or-later). In `src/shaders/mpv/`
- Picture AI: trained models from Real-ESRGAN (BSD-3-Clause) and Real-CUGAN (MIT). In `src/enhance/models/`

## License

GPL-3.0-or-later
