#pragma once

#include <QList>

// 「画面」と「音楽」が互いにどう影響するかを決める。設計書 §4 の表がそのままここに入る。
// 状態と出来事を渡すと、次の状態と、するべきことが返る。再生そのものは行わない。
namespace PlaybackPolicy {

enum class Stage { Empty, Image, Video, Playlist };

enum class Command {
    PauseVideo,      // 画面の動画を止める
    PlayVideo,       // 画面の動画を続きから再生する
    PauseBackground, // 裏のタブで鳴っている動画を止める
    PauseMusic,
    ResumeMusic,     // 止めた所から鳴らす
    StartMusic,      // 選んだ曲を頭から鳴らす
};

struct Settings {
    bool keepBackgroundVideo = true; // 裏のタブの動画を続ける
    bool resumeMusicAfterVideo = true;
};

struct State {
    Stage stage = Stage::Empty;
    bool videoPlaying = false;
    bool videoHasSound = false;
    bool videoEnded = false;
    bool hasMusic = false;
    bool musicPlaying = false;
    bool musicHeld = false;   // 動画のために止めている
    // 裏のタブと別の窓で、音を出している動画の数。別の窓のものは、途中で止めただけなら数えたまま
    int backgroundSounds = 0;

    bool operator==(const State &) const = default;
};

struct Event {
    enum Kind {
        OpenImage,
        OpenVideo, // ディスクも含む。hasSound を使う
        OpenMusic,
        OpenPlaylist,
        ToggleVideo,
        ToggleMusic,
        MusicEnded, // 次の曲も無い
        CloseMusic, // 音楽のタブを閉じた
        VideoEnded,
        BackgroundVideoEnded,
        PlayApart, // 別の窓の動画を再生した
        ShowTab, // タブを替えた・閉じた。下の値は移った先のタブのもの
    };
    Kind kind = OpenImage;
    bool hasSound = false;
    Stage stage = Stage::Empty;
    bool wasPlaying = false;   // 離れる時に再生中だった
    bool stillPlaying = false; // 裏で再生を続けていた
    bool counted = false;      // 止まっているが、backgroundSounds に数えてある
    bool apart = false;        // 離れるタブは、別の窓で続ける
    bool ended = false;
    bool closing = false; // 元のタブは閉じて無くなる
};

struct Decision {
    State state;
    QList<Command> commands;
};

Decision decide(const State &now, const Event &event, const Settings &settings = {});

} // namespace PlaybackPolicy
