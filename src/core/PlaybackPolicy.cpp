#include "PlaybackPolicy.h"

#include <algorithm>

namespace PlaybackPolicy {

namespace {

bool videoSounds(const State &s)
{
    return s.stage == Stage::Video && s.videoPlaying && s.videoHasSound;
}

// 一時停止中の動画も含む。動画へ戻るつもりかもしれないので、まだ音楽を返さない
bool videoHoldsSound(const State &s)
{
    return s.stage == Stage::Video && s.videoHasSound && !s.videoEnded;
}

void clearVideo(State &s)
{
    s.videoPlaying = false;
    s.videoHasSound = false;
    s.videoEnded = false;
}

void holdMusic(State &s, QList<Command> &commands)
{
    if (!s.musicPlaying)
        return;
    s.musicPlaying = false;
    s.musicHeld = true;
    commands << Command::PauseMusic;
}

void settleMusic(State &s, QList<Command> &commands, const Settings &settings)
{
    if (videoSounds(s)) {
        holdMusic(s, commands);
        return;
    }
    if (!s.musicHeld || videoHoldsSound(s) || s.backgroundSounds > 0)
        return;
    s.musicHeld = false;
    if (settings.resumeMusicAfterVideo && s.hasMusic) {
        s.musicPlaying = true;
        commands << Command::ResumeMusic;
    }
}

// 音楽を自分で鳴らした時は、動画の側が譲る
void yieldToMusic(State &s, QList<Command> &commands)
{
    if (s.stage == Stage::Video && s.videoPlaying) {
        s.videoPlaying = false;
        commands << Command::PauseVideo;
    }
    if (s.backgroundSounds > 0) {
        s.backgroundSounds = 0;
        commands << Command::PauseBackground;
    }
    s.hasMusic = true;
    s.musicPlaying = true;
    s.musicHeld = false;
}

} // namespace

Decision decide(const State &now, const Event &event, const Settings &settings)
{
    State next = now;
    QList<Command> commands;

    switch (event.kind) {
    case Event::OpenImage:
        next.stage = Stage::Image;
        clearVideo(next);
        break;

    case Event::OpenPlaylist:
        next.stage = Stage::Playlist;
        clearVideo(next);
        break;

    case Event::OpenVideo:
        next.stage = Stage::Video;
        next.videoPlaying = true;
        next.videoHasSound = event.hasSound;
        next.videoEnded = false;
        break;

    case Event::OpenMusic:
        yieldToMusic(next, commands);
        commands << Command::StartMusic;
        return {next, commands};

    case Event::ToggleMusic:
        if (!next.hasMusic)
            break;
        if (next.musicPlaying) {
            next.musicPlaying = false;
            next.musicHeld = false;
            commands << Command::PauseMusic;
        } else {
            yieldToMusic(next, commands);
            commands << Command::ResumeMusic;
        }
        return {next, commands};

    case Event::MusicEnded:
        next.musicPlaying = false;
        next.musicHeld = false;
        return {next, commands};

    case Event::CloseMusic:
        if (next.musicPlaying)
            commands << Command::PauseMusic;
        next.hasMusic = next.musicPlaying = next.musicHeld = false;
        return {next, commands};

    case Event::ToggleVideo:
        if (next.stage != Stage::Video)
            break;
        next.videoPlaying = !next.videoPlaying;
        if (next.videoPlaying)
            next.videoEnded = false;
        commands << (next.videoPlaying ? Command::PlayVideo : Command::PauseVideo);
        break;

    case Event::VideoEnded:
        if (next.stage != Stage::Video)
            break;
        next.videoPlaying = false;
        next.videoEnded = true;
        break;

    case Event::BackgroundVideoEnded:
        next.backgroundSounds = std::max(0, next.backgroundSounds - 1);
        break;

    case Event::PlayApart:
        if (!event.hasSound)
            break;
        next.backgroundSounds += event.counted ? 0 : 1;
        holdMusic(next, commands);
        break;

    case Event::ShowTab:
        if (event.apart) {
            next.backgroundSounds += videoHoldsSound(next) ? 1 : 0;
        } else if (next.stage == Stage::Video && next.videoPlaying && !event.closing) {
            if (settings.keepBackgroundVideo)
                next.backgroundSounds += next.videoHasSound ? 1 : 0;
            else
                commands << Command::PauseVideo;
        }
        next.stage = event.stage;
        clearVideo(next);
        if (event.stage == Stage::Video) {
            next.videoHasSound = event.hasSound;
            next.videoEnded = event.ended;
            next.videoPlaying = event.wasPlaying || event.stillPlaying;
            if ((event.stillPlaying || event.counted) && event.hasSound)
                next.backgroundSounds = std::max(0, next.backgroundSounds - 1);
            else if (event.wasPlaying && !event.stillPlaying)
                commands << Command::PlayVideo;
        }
        break;
    }

    settleMusic(next, commands, settings);
    return {next, commands};
}

} // namespace PlaybackPolicy
