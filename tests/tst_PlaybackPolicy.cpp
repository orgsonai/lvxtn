#include "PlaybackPolicy.h"

#include <QTest>

using namespace PlaybackPolicy;
using C = QList<Command>;

namespace {

State playing(State s, Stage stage = Stage::Empty)
{
    s.stage = stage;
    s.hasMusic = true;
    s.musicPlaying = true;
    return s;
}

Event open(Event::Kind kind, bool sound = false)
{
    Event e;
    e.kind = kind;
    e.hasSound = sound;
    return e;
}

Event tab(Stage stage, bool wasPlaying = false, bool sound = true)
{
    Event e = open(Event::ShowTab, sound);
    e.stage = stage;
    e.wasPlaying = wasPlaying;
    return e;
}

} // namespace

// 番号は設計書 §4 の表
class PlaybackPolicyTest : public QObject
{
    Q_OBJECT

private slots:
    void row1_imageKeepsMusic()
    {
        const auto d = decide(playing({}), open(Event::OpenImage));
        QCOMPARE(d.commands, C{});
        QVERIFY(d.state.musicPlaying);
        QCOMPARE(d.state.stage, Stage::Image);
    }

    void row2_videoPausesMusic()
    {
        const auto d = decide(playing({}), open(Event::OpenVideo, true));
        QCOMPARE(d.commands, C{Command::PauseMusic});
        QVERIFY(!d.state.musicPlaying);
        QVERIFY(d.state.musicHeld);
    }

    void row3_silentVideoKeepsMusic()
    {
        const auto d = decide(playing({}), open(Event::OpenVideo, false));
        QCOMPARE(d.commands, C{});
        QVERIFY(d.state.musicPlaying);
    }

    void row4_musicReturnsAfterVideo()
    {
        const State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        QCOMPARE(decide(s, open(Event::VideoEnded)).commands, C{Command::ResumeMusic});
        QCOMPARE(decide(s, open(Event::OpenImage)).commands, C{Command::ResumeMusic});
    }

    void row4_musicStoppedByHandStaysStopped()
    {
        State s = decide(playing({}), open(Event::ToggleMusic)).state;
        s = decide(s, open(Event::OpenVideo, true)).state;
        const auto d = decide(s, open(Event::VideoEnded));
        QCOMPARE(d.commands, C{});
        QVERIFY(!d.state.musicPlaying);
    }

    void pausingVideoDoesNotReturnMusic()
    {
        State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        auto d = decide(s, open(Event::ToggleVideo));
        QCOMPARE(d.commands, C{Command::PauseVideo});
        QVERIFY(d.state.musicHeld);
        d = decide(d.state, open(Event::ToggleVideo));
        QCOMPARE(d.commands, C{Command::PlayVideo});
        QCOMPARE(decide(d.state, open(Event::VideoEnded)).commands, C{Command::ResumeMusic});
    }

    void row5_musicOverImage()
    {
        State s;
        s.stage = Stage::Image;
        const auto d = decide(s, open(Event::OpenMusic));
        QCOMPARE(d.commands, C{Command::StartMusic});
        QCOMPARE(d.state.stage, Stage::Image);
    }

    void row6_musicPausesVideo()
    {
        const State s = decide({}, open(Event::OpenVideo, true)).state;
        const auto d = decide(s, open(Event::OpenMusic));
        QCOMPARE(d.commands, (C{Command::PauseVideo, Command::StartMusic}));
        QCOMPARE(d.state.stage, Stage::Video);
        QVERIFY(d.state.musicPlaying);
        // 動画を再開したら、また音楽が譲る
        QCOMPARE(decide(d.state, open(Event::ToggleVideo)).commands,
                 (C{Command::PlayVideo, Command::PauseMusic}));
    }

    void row8and9_tabsMayPause()
    {
        Settings settings;
        settings.keepBackgroundVideo = false;
        const State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        const auto away = decide(s, tab(Stage::Image), settings);
        QCOMPARE(away.commands, (C{Command::PauseVideo, Command::ResumeMusic}));
        const auto back = decide(away.state, tab(Stage::Video, true), settings);
        QCOMPARE(back.commands, (C{Command::PlayVideo, Command::PauseMusic}));
    }

    void pausedVideoTabStaysPaused()
    {
        const auto d = decide(playing({}, Stage::Image), tab(Stage::Video, false));
        QCOMPARE(d.commands, C{});
        QVERIFY(d.state.musicPlaying);
    }

    void closingTabDoesNotPauseIt()
    {
        const State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        Event e = tab(Stage::Image);
        e.closing = true;
        QCOMPARE(decide(s, e).commands, C{Command::ResumeMusic});
    }

    void row10_playlistKeepsMusic()
    {
        const auto d = decide(playing({}, Stage::Image), open(Event::OpenPlaylist));
        QCOMPARE(d.commands, C{});
        QVERIFY(d.state.musicPlaying);
    }

    void row8and9_backgroundVideoHoldsMusicUntilItEnds()
    {
        Settings settings;
        settings.keepBackgroundVideo = true;
        const State s = decide(playing({}), open(Event::OpenVideo, true), settings).state;
        const auto away = decide(s, tab(Stage::Image), settings);
        QCOMPARE(away.commands, C{});
        QCOMPARE(away.state.backgroundSounds, 1);
        QCOMPARE(decide(away.state, open(Event::BackgroundVideoEnded), settings).commands,
                 C{Command::ResumeMusic});

        Event back = tab(Stage::Video);
        back.stillPlaying = true;
        const auto returned = decide(away.state, back, settings);
        QCOMPARE(returned.commands, C{});
        QCOMPARE(returned.state.backgroundSounds, 0);
        QVERIFY(returned.state.videoPlaying);
    }

    void row11_apartVideoHoldsMusic()
    {
        State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        Event away = tab(Stage::Image);
        away.apart = true;
        const auto apart = decide(s, away);
        QCOMPARE(apart.commands, C{}); // 動画も止めない
        QCOMPARE(apart.state.backgroundSounds, 1);
        QCOMPARE(decide(apart.state, open(Event::BackgroundVideoEnded)).commands, C{Command::ResumeMusic});

        // 途中で止めたまま切り離しても、同じく待つ
        s = decide(s, open(Event::ToggleVideo)).state;
        QCOMPARE(decide(s, away).commands, C{});
        // 止めたまま戻す
        Event back = tab(Stage::Video);
        back.counted = true;
        const auto returned = decide(decide(s, away).state, back);
        QCOMPARE(returned.commands, C{});
        QCOMPARE(returned.state.backgroundSounds, 0);
        QVERIFY(!returned.state.videoPlaying);
        QVERIFY(returned.state.musicHeld);
    }

    void row12_playingApartHoldsMusic()
    {
        Event play = open(Event::PlayApart, true);
        const auto d = decide(playing({}, Stage::Image), play);
        QCOMPARE(d.commands, C{Command::PauseMusic});
        QCOMPARE(d.state.backgroundSounds, 1);
        play.counted = true;
        QCOMPARE(decide(d.state, play).state.backgroundSounds, 1);
        QCOMPARE(decide(playing({}, Stage::Image), open(Event::PlayApart, false)).commands, C{});
        // row13
        QCOMPARE(decide(d.state, open(Event::ToggleMusic)).commands, (C{Command::PauseBackground, Command::ResumeMusic}));
    }

    void row17_closingMusicStopsIt()
    {
        const auto closed = decide(playing({}, Stage::Image), open(Event::CloseMusic));
        QCOMPARE(closed.commands, C{Command::PauseMusic});
        QVERIFY(!closed.state.hasMusic);
        State s = decide(playing({}), open(Event::OpenVideo, true)).state;
        s = decide(s, open(Event::CloseMusic)).state; // 動画のために止めている間に閉じた
        QCOMPARE(decide(s, open(Event::VideoEnded)).commands, C{});
    }

    void finishedMusicDoesNotComeBack()
    {
        State s = decide(playing({}), open(Event::MusicEnded)).state;
        QVERIFY(!s.musicPlaying);
        s = decide(s, open(Event::OpenVideo, true)).state;
        QCOMPARE(decide(s, open(Event::VideoEnded)).commands, C{});
    }

    void musicCanBeLeftStopped()
    {
        Settings settings;
        settings.resumeMusicAfterVideo = false;
        const State s = decide(playing({}), open(Event::OpenVideo, true), settings).state;
        const auto d = decide(s, open(Event::VideoEnded), settings);
        QCOMPARE(d.commands, C{});
        QVERIFY(!d.state.musicHeld);
    }
};

QTEST_APPLESS_MAIN(PlaybackPolicyTest)
#include "tst_PlaybackPolicy.moc"
