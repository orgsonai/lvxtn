#include "PlaylistModel.h"
#include "Session.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <unistd.h>
#include <utility>

// 再生側への頼みごとを、順番どおりに文字で集めて確かめる
class SessionTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<Session> m_session;
    QStringList m_asked;

    QString at(const QString &name) const { return m_dir->filePath(name); }
    QStringList asked() { return std::exchange(m_asked, {}); }

    void start()
    {
        m_session = std::make_unique<Session>(nullptr, at(QStringLiteral("data")));
        Session *s = m_session.get();
        connect(s, &Session::loadVideo, this, [this](int id, const QString &, bool paused) {
            m_asked << QStringLiteral("load%1%2").arg(id).arg(paused ? QStringLiteral(" paused") : QString());
        });
        connect(s, &Session::playVideo, this, [this](int id) { m_asked << QStringLiteral("play%1").arg(id); });
        connect(s, &Session::pauseVideo, this, [this](int id) { m_asked << QStringLiteral("pause%1").arg(id); });
        connect(s, &Session::startMusic, this, [this](const QString &path, double) {
            m_asked << QStringLiteral("start ") + QFileInfo(path).fileName();
        });
        connect(s, &Session::resumeMusic, this, [this] { m_asked << QStringLiteral("resume"); });
        connect(s, &Session::pauseMusic, this, [this] { m_asked << QStringLiteral("pause"); });
    }

    void openFile(const QString &name, bool newTab = false) { m_session->open(at(name), newTab); }

private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void init()
    {
        QSettings().clear();
        m_dir = std::make_unique<QTemporaryDir>();
        for (const char *name : {"1.mp3", "2.mp3", "10.mp3", "a.jpg", "b.jpg", "v.mp4", "w.mp4"}) {
            QFile file(at(QString::fromLatin1(name)));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        start();
        m_asked.clear();
    }

    void cleanup() { m_session.reset(); }

    void musicPlaysOverPictures()
    {
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("1.mp3"));
        QCOMPARE(asked(), QStringList{QStringLiteral("start 1.mp3")});
        QCOMPARE(m_session->kind(), QStringLiteral("audio")); // 音楽のタブへ移り、画像は元のタブに残る
        QCOMPARE(m_session->count(), 2);
        m_session->activate(0);
        QCOMPARE(m_session->kind(), QStringLiteral("image"));
        m_session->openNeighbor(1, true);
        QVERIFY(m_session->path().endsWith(QStringLiteral("b.jpg")));
        QVERIFY(asked().isEmpty());
        QVERIFY(m_session->musicPlaying());
    }

    // 空のタブや新しいタブで開いた曲は、前の曲のタブを残す。移ると、そのタブの曲に替わる
    void songsKeepTheirTabs()
    {
        const auto title = [this](int row) { return m_session->index(row).data(Session::TitleRole).toString(); };
        const auto sounding = [this](int row) { return m_session->index(row).data(Session::SoundRole).toBool(); };
        QList<double> from;
        connect(m_session.get(), &Session::startMusic, this, [&](const QString &, double, double, double, double at) { from << at; });
        connect(m_session.get(), &Session::songParking, this, [this] { m_session->parkAt(12.5); });
        openFile(QStringLiteral("1.mp3"));
        m_session->newTab();
        openFile(QStringLiteral("2.mp3"));
        QCOMPARE(m_session->count(), 2);
        openFile(QStringLiteral("10.mp3"), true);
        QCOMPARE(m_session->count(), 3);
        QCOMPARE(m_session->current(), 2);
        QCOMPARE(QStringList({title(0), title(1), title(2)}), QStringList({QStringLiteral("1.mp3"), QStringLiteral("2.mp3"), QStringLiteral("10.mp3")}));
        QVERIFY(!sounding(0) && !sounding(1) && sounding(2));
        asked();
        from.clear();
        m_session->activate(0);
        QCOMPARE(asked(), QStringList{QStringLiteral("start 1.mp3")});
        QCOMPARE(from, QList<double>{12.5});
        QVERIFY(sounding(0) && !sounding(2));
        m_session->musicEnded(); // このタブの並びで次へ
        QCOMPARE(title(0), QStringLiteral("2.mp3"));
        m_session->toggleMusic();
        asked();
        m_session->activate(2); // 止めている時は、止めたまま替わる
        QCOMPARE(asked(), QStringList({QStringLiteral("start 10.mp3"), QStringLiteral("pause")}));
        QVERIFY(!m_session->musicPlaying());
        m_session->toggleMusic();
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
        const QString waiting = m_session->pack(m_session->index(1).data(Session::IdRole).toInt(), {});
        QVERIFY(waiting.contains(QStringLiteral("12.5")) && waiting.contains(QStringLiteral("songs")));
        m_session->close(0); // 待っているタブを閉じても、鳴っている曲は続く
        QVERIFY(asked().isEmpty());
        m_session->close(1); // 鳴っているタブを閉じると、隣の曲は止まったまま
        QCOMPARE(title(0), QStringLiteral("2.mp3"));
        QVERIFY(m_session->hasMusic() && !m_session->musicPlaying());
    }

    void musicHasOneTab()
    {
        const auto title = [this](int row) { return m_session->index(row).data(Session::TitleRole).toString(); };
        const auto sounding = [this](int row) { return m_session->index(row).data(Session::SoundRole).toBool(); };
        openFile(QStringLiteral("1.mp3"));
        QCOMPARE(m_session->count(), 1);
        QCOMPARE(title(0), QStringLiteral("1.mp3"));
        QVERIFY(sounding(0));
        openFile(QStringLiteral("a.jpg")); // 音楽のタブは置き換えない
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->current(), 1);
        m_session->musicEnded(); // 自分で次へ進んでも、見ているタブは動かさない
        QCOMPARE(m_session->current(), 1);
        QCOMPARE(title(0), QStringLiteral("2.mp3"));
        m_session->stepMusic(1);
        QCOMPARE(m_session->current(), 1);
        QCOMPARE(title(0), QStringLiteral("10.mp3"));
        openFile(QStringLiteral("1.mp3")); // 上書きする時は、音楽のタブが相手
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->current(), 0);
        m_session->openNeighbor(1); // ここでは曲だけをめくる
        QCOMPARE(title(0), QStringLiteral("2.mp3"));
        m_session->activate(1);
        m_session->showMusic();
        QCOMPARE(m_session->current(), 0);
        asked();

        m_session->activate(1);
        m_session->close(0);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause")});
        QVERIFY(!m_session->hasMusic());
        QCOMPARE(m_session->kind(), QStringLiteral("image"));
        m_session->reopen();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 2.mp3")});
        QCOMPARE(m_session->count(), 2);
    }

    void neighborsSkipSongs()
    {
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("b.jpg"));
        m_session->openNeighbor(1); // 間に曲があっても、動画へ
        QVERIFY(m_session->path().endsWith(QStringLiteral("v.mp4")));
        QCOMPARE(m_session->count(), 1);
        QVERIFY(!m_session->hasMusic());
    }

    void songsTogetherGoInOneTab()
    {
        openFile(QStringLiteral("a.jpg"));
        m_session->openUrls({QUrl::fromLocalFile(at(QStringLiteral("10.mp3"))), QUrl::fromLocalFile(at(QStringLiteral("1.mp3")))});
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(asked(), QStringList{QStringLiteral("start 10.mp3")});
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 1.mp3")});
    }

    void playlistTabIsTheMusicTab()
    {
        m_session->newPlaylist({at(QStringLiteral("10.mp3")), at(QStringLiteral("1.mp3"))});
        m_session->playRow(0);
        m_session->musicEnded();
        QCOMPARE(m_session->count(), 1);
        openFile(QStringLiteral("a.jpg"));
        QCOMPARE(m_session->count(), 2);
        m_session->showMusic();
        QCOMPARE(m_session->kind(), QStringLiteral("playlist"));
        asked();
        m_session->close(m_session->current());
        QCOMPARE(asked(), QStringList{QStringLiteral("pause")});
    }

    void openingASongOverAVideo()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        asked();
        openFile(QStringLiteral("2.mp3")); // 前の曲が、一瞬戻ったりしない
        QCOMPARE(asked(), (QStringList{QStringLiteral("pause%1").arg(id), QStringLiteral("start 2.mp3")}));
        QCOMPARE(m_session->count(), 2);
        QVERIFY(!m_session->barIsVideo());
    }

    void showsTwoPages()
    {
        const QString folder = at(QStringLiteral("本"));
        QVERIFY(QDir().mkpath(folder));
        QImage tall(4, 6, QImage::Format_RGB32);
        tall.fill(Qt::white);
        const auto page = [&](int number) { return folder + QStringLiteral("/%1.png").arg(number); };
        for (int i = 1; i <= 5; ++i)
            QVERIFY(tall.save(page(i)));
        Session &s = *m_session;
        s.open(page(1));
        QCOMPARE(s.pageOf(page(1)), page(1)); // 初めは 1 枚ずつ
        s.preferences()->set(QStringLiteral("image.spread"), QStringLiteral("spread"));
        QCOMPARE(s.pageOf(page(1)), Spread::join(page(1), page(2)));
        s.openNeighbor(1, true);
        QCOMPARE(s.path(), page(3));
        s.openNeighbor(1); // 画像でないものも含めて進む時も同じ
        QCOMPARE(s.path(), page(5));
        QCOMPARE(s.pageOf(page(5)), page(5));
        s.openNeighbor(-1, true);
        QCOMPARE(s.path(), page(3));
        s.openNeighbor(-1, true, true); // 1 枚だけずらす
        QCOMPARE(s.path(), page(2));
        s.preferences()->set(QStringLiteral("image.pageWay"), QStringLiteral("left"));
        QCOMPARE(s.pageOf(page(2)), Spread::join(page(3), page(2)));
    }

    void slidesGoRound()
    {
        QFile third(at(QStringLiteral("c.jpg")));
        QVERIFY(third.open(QIODevice::WriteOnly));
        openFile(QStringLiteral("b.jpg"));
        const auto step = [this] {
            return m_session->stepSlide() ? QFileInfo(m_session->path()).fileName() : QString();
        };
        m_session->startSlides();
        QCOMPARE(step(), QStringLiteral("c.jpg"));
        QCOMPARE(step(), QStringLiteral("a.jpg"));
        m_session->preferences()->set(QStringLiteral("slideshow.repeat"), false);
        QCOMPARE(step(), QStringLiteral("b.jpg"));
        QCOMPARE(step(), QStringLiteral("c.jpg"));
        QCOMPARE(step(), QString());

        // 混ぜても、1 周の間は 1 枚ずつ
        m_session->preferences()->set(QStringLiteral("slideshow.order"), QStringLiteral("shuffle"));
        m_session->startSlides();
        QStringList seen{QStringLiteral("c.jpg"), step(), step()};
        seen.sort();
        QCOMPARE(seen, (QStringList{QStringLiteral("a.jpg"), QStringLiteral("b.jpg"), QStringLiteral("c.jpg")}));
        QCOMPARE(step(), QString());
    }

    void songsFollowInOrder()
    {
        openFile(QStringLiteral("1.mp3"));
        m_session->musicEnded();
        m_session->musicEnded();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 1.mp3"), QStringLiteral("start 2.mp3"), QStringLiteral("start 10.mp3")}));
        m_session->musicEnded();
        QVERIFY(asked().isEmpty());
        QVERIFY(!m_session->musicPlaying());
    }

    void videoWithSoundHoldsTheMusic()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 1.mp3"), QStringLiteral("load%1").arg(id)}));
        m_session->videoLoaded(id, true);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause")});
        QVERIFY(m_session->barIsVideo());
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
        QVERIFY(m_session->barIsVideo()); // 動画のタブの帯は、いつも動画
        QVERIFY(!m_session->keysAreVideo());
    }

    void nextSongDoesNotStopASilentVideo()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        m_session->videoLoaded(m_session->currentId(), false);
        asked();
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 2.mp3")});
        QVERIFY(m_session->state().videoPlaying);
    }

    // 隠れた動画は、最近見た 2 つを残して、古い順にメモリを空ける
    void oldTabsRest()
    {
        m_session->preferences()->set(QStringLiteral("video.keepInBackground"), false);
        QStringList rested;
        connect(m_session.get(), &Session::restVideo, this, [&](int id) { rested << QString::number(id); });
        QList<int> ids;
        for (int i = 0; i < 5; ++i) {
            openFile(QStringLiteral("v.mp4"), i > 0);
            ids << m_session->currentId();
            m_session->videoLoaded(ids.last(), true);
        }
        QCOMPARE(rested, (QStringList{QString::number(ids[0]), QString::number(ids[1])}));
        rested.clear();
        m_session->activate(0); // 戻ると、今度は 3 つ目が一番古い
        QCOMPARE(rested, QStringList{QString::number(ids[2])});
        rested.clear();
        m_session->activate(4); // 残してある所との行き来では、増えない
        QCOMPARE(rested, QStringList());
        m_session->preferences()->set(QStringLiteral("video.keepInBackground"), true);
        m_session->videoLoaded(ids[4], true);
        for (int row : {3, 0, 1, 2})
            m_session->activate(row);
        QVERIFY(!rested.contains(QString::number(ids[4]))); // 裏で再生しているものは、休ませない
    }

    void tabsPauseAndComeBack()
    {
        m_session->preferences()->set(QStringLiteral("video.keepInBackground"), false);
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        asked();
        openFile(QStringLiteral("a.jpg"), true);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause%1").arg(id)});
        m_session->activateNext(-1);
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(id)});
    }

    void loadingInTheBackgroundWaits()
    {
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->newTab();
        asked();
        m_session->videoLoaded(id, true);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause%1").arg(id)});
        m_session->activateNext(-1);
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(id)});
    }

    // 最初の値では、離れても戻っても止めない
    void tabsKeepPlaying()
    {
        openFile(QStringLiteral("v.mp4"));
        m_session->videoLoaded(m_session->currentId(), true);
        asked();
        openFile(QStringLiteral("a.jpg"), true);
        m_session->activateNext(-1);
        QCOMPARE(asked(), QStringList());
        QVERIFY(m_session->state().videoPlaying);
        QCOMPARE(m_session->state().backgroundSounds, 0);
    }

    void backgroundVideoMayGoOn()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        asked();
        openFile(QStringLiteral("a.jpg"), true);
        QVERIFY(asked().isEmpty());
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
    }

    void apartWindowKeepsPlaying()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        const auto apart = [&](int row) { return m_session->index(row).data(Session::ApartRole).toBool(); };
        m_session->detach(); // 開いている途中
        QCOMPARE(m_session->currentId(), id);
        m_session->videoLoaded(id, true);
        asked();
        m_session->detach();
        QCOMPARE(asked(), QStringList());
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->stripCount(), 1);
        QVERIFY(apart(1));
        QCOMPARE(m_session->kind(), QStringLiteral("audio"));
        m_session->activate(1); // 今のタブにはならない
        m_session->activateNext(1);
        QCOMPARE(m_session->current(), 0);

        m_session->toggleApart(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause%1").arg(id)});
        m_session->toggleMusic(); // 自分で鳴らす。止まっている動画にも、念のため届く
        QVERIFY(asked().contains(QStringLiteral("resume")));
        m_session->toggleApart(id);
        QCOMPARE(asked(), (QStringList{QStringLiteral("pause"), QStringLiteral("play%1").arg(id)}));
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
        m_session->toggleApart(id); // もう一度、頭から
        QCOMPARE(asked(), (QStringList{QStringLiteral("pause"), QStringLiteral("play%1").arg(id)}));

        // 元の窓のタブを閉じても、切り離したものは動かない
        openFile(QStringLiteral("a.jpg"));
        m_session->close(m_session->current());
        QCOMPARE(m_session->stripCount(), 1);
        QCOMPARE(m_session->kind(), QStringLiteral("audio"));
        QCOMPARE(asked(), QStringList());

        m_session->attach(id);
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->currentId(), id);
        QCOMPARE(asked(), QStringList());
        QVERIFY(m_session->state().videoPlaying);
        QCOMPARE(m_session->state().backgroundSounds, 0);

        m_session->detach();
        m_session->closeApart(id);
        QCOMPARE(m_session->count(), 1);
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
        m_session->reopen();
        QVERIFY(m_session->path().endsWith(QStringLiteral("v.mp4")));
    }

    void splitKeepsBothPlaying()
    {
        m_session->preferences()->set(QStringLiteral("video.keepInBackground"), false);
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        const int v = m_session->currentId();
        m_session->videoLoaded(v, true);
        openFile(QStringLiteral("w.mp4"), true);
        const int w = m_session->currentId();
        m_session->videoLoaded(w, true);
        asked();
        m_session->splitNext(false); // 右には無いので、左のタブ
        QCOMPARE(m_session->currentId(), w);
        QVERIFY(m_session->split() != 0);
        QCOMPARE(m_session->area(), QRectF(0, 0, 0.5, 1));
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(v)}); // 離れた時に動いていた
        QCOMPARE(m_session->state().backgroundSounds, 1);

        m_session->focusToward(1);
        QCOMPARE(m_session->currentId(), v);
        QCOMPARE(asked(), QStringList()); // 選び替えても、どちらも止めない
        QCOMPARE(m_session->state().backgroundSounds, 1);
        m_session->toggle();
        QCOMPARE(asked(), QStringList{QStringLiteral("pause%1").arg(v)});

        // 組の外へ移ると両方止まり、音楽が戻る
        openFile(QStringLiteral("a.jpg"), true);
        QCOMPARE(m_session->split(), 0);
        QCOMPARE(asked(), (QStringList{QStringLiteral("pause%1").arg(w), QStringLiteral("resume")}));
        QCOMPARE(m_session->state().backgroundSounds, 0);
        // 戻ると、動いていた方だけが動く
        m_session->activateId(v);
        QCOMPARE(asked(), (QStringList{QStringLiteral("pause"), QStringLiteral("play%1").arg(w)}));

        m_session->close(m_session->current());
        QCOMPARE(m_session->currentId(), w); // 残った方が全体になる
        QCOMPARE(m_session->split(), 0);
        QCOMPARE(m_session->area(), QRectF(0, 0, 1, 1));
        QCOMPARE(asked(), QStringList());
        QVERIFY(m_session->state().videoPlaying);
        QCOMPARE(m_session->state().backgroundSounds, 0);
    }

    void splitAgainInsideASplit()
    {
        openFile(QStringLiteral("a.jpg"));
        const int a = m_session->currentId();
        m_session->splitNext(true); // 相手がいないので、空の画面が出る
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->path(), QString());
        QCOMPARE(m_session->area(), QRectF(0, 0.5, 1, 0.5));
        openFile(QStringLiteral("b.jpg"));
        m_session->splitNext(false);
        QCOMPARE(m_session->area(), QRectF(0.5, 0.5, 0.5, 0.5));
        QCOMPARE(m_session->splitLines().size(), 2);
        m_session->splitTurn();
        QCOMPARE(m_session->area(), QRectF(0, 0.75, 1, 0.25));
        m_session->newTab(); // 組の間には入らない
        QCOMPARE(m_session->current(), 3);
        QCOMPARE(m_session->split(), 0);
        const int alone = m_session->currentId();
        m_session->splitTabs(alone, a, 0);
        QCOMPARE(m_session->current(), 0);
        QCOMPARE(m_session->area(), QRectF(0, 0, 0.5, 0.5));
        m_session->splitLeave();
        QCOMPARE(m_session->currentId(), alone);
        QCOMPARE(m_session->split(), 0);
        m_session->activateId(a);
        QCOMPARE(m_session->splitLines().size(), 2);
        m_session->splitEnd();
        QCOMPARE(m_session->split(), 0);
        QCOMPARE(m_session->count(), 4);
        while (m_session->count() < 10)
            m_session->newTab();
        for (int i = 0; i < 9; ++i)
            m_session->splitNext(false);
        QCOMPARE(m_session->splitLines().size(), 7); // 8 つまで
        QVERIFY(!m_session->message().isEmpty());
    }

    void splitTabsStayTogether()
    {
        const auto ids = [this] {
            QList<int> all;
            for (int i = 0; i < m_session->count(); ++i)
                all << m_session->data(m_session->index(i), Session::IdRole).toInt();
            return all;
        };
        while (m_session->count() < 4)
            m_session->newTab();
        const QList<int> t = ids();
        m_session->splitTabs(t[2], t[1], 1);
        QCOMPARE(ids(), t);
        QVERIFY(m_session->data(m_session->index(1), Session::FirstRole).toBool());
        QVERIFY(!m_session->data(m_session->index(1), Session::LastRole).toBool());
        QVERIFY(m_session->data(m_session->index(2), Session::LastRole).toBool());
        m_session->moveTab(2, 3); // 組の片方を引くと、もう片方も付いてくる
        m_session->gather(t[2]);
        QCOMPARE(ids(), (QList<int>{t[0], t[3], t[1], t[2]}));
        m_session->moveTab(0, 2); // 組の間には入らない
        m_session->gather(t[0]);
        QCOMPARE(ids(), (QList<int>{t[3], t[1], t[2], t[0]}));
        m_session->splitTabs(t[0], t[2], 1);
        m_session->activateId(t[2]);
        m_session->splitLeave(); // 真ん中が抜けると、外へ出る
        QCOMPARE(ids(), (QList<int>{t[3], t[1], t[0], t[2]}));
    }

    void splitLoadsWhileAway()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("a.jpg"));
        const int a = m_session->currentId();
        m_session->newTab();
        const int empty = m_session->currentId();
        m_session->splitTabs(empty, a, 1);
        openFile(QStringLiteral("v.mp4"));
        const int v = m_session->currentId();
        m_session->activateId(a); // 読み込みが終わる前に、となりを選んだ
        asked();
        m_session->videoLoaded(v, true);
        QCOMPARE(asked(), QStringList{QStringLiteral("pause")});
        QCOMPARE(m_session->state().backgroundSounds, 1);
        m_session->activateId(v);
        m_session->detach(); // 別の窓へ。残りは 1 つの画面に戻る
        QCOMPARE(m_session->currentId(), a);
        QCOMPARE(m_session->split(), 0);
        QCOMPARE(asked(), QStringList());
        m_session->closeApart(v);
        QCOMPARE(asked(), QStringList{QStringLiteral("resume")});
    }

    void splitComesBack()
    {
        m_session->preferences()->set(QStringLiteral("tabs.restore"), true);
        m_session->restore({});
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("v.mp4"), true);
        m_session->videoLoaded(m_session->currentId(), true);
        openFile(QStringLiteral("b.jpg"), true);
        m_session->activate(0);
        m_session->splitNext(true);
        m_session->save();
        start();
        asked();
        m_session->restore({});
        QCOMPARE(m_session->count(), 3);
        QCOMPARE(m_session->area(), QRectF(0, 0, 1, 0.5));
        QCOMPARE(asked().size(), 1); // 見えている動画は、止めた状態で読む
    }

    // 別に動いている lvxtn へ、タブを渡す
    void tabMovesToAnotherApp()
    {
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"), true);
        const int movie = m_session->currentId();
        m_session->videoLoaded(movie, true);
        QVERIFY(!m_session->musicPlaying());
        const QString sent = m_session->pack(movie, {{QStringLiteral("position"), 42.5}, {QStringLiteral("playing"), true}});
        const int music = m_session->musicId();
        asked();
        m_session->letGo(movie);
        QCOMPARE(m_session->count(), 2);
        QVERIFY(!m_session->musicPlaying()); // 向こうで続きが鳴っている
        QVERIFY(!asked().contains(QStringLiteral("resume")));
        m_session->reopen(); // 閉じたのではない
        QCOMPARE(m_session->count(), 2);

        m_session->showMusic();
        m_session->toggleMusic();
        m_session->playSongs({at(QStringLiteral("2.mp3")), at(QStringLiteral("10.mp3"))}, at(QStringLiteral("2.mp3")));
        const QString song = m_session->pack(music, {{QStringLiteral("position"), 7.0}});
        m_session->letGo(music);
        QVERIFY(!m_session->hasMusic());

        start(); // ここから、受け取る側
        double from = -1, began = -1;
        connect(m_session.get(), &Session::startMusic, this, [&](const QString &, double, double, double, double at) { from = at; });
        connect(m_session.get(), &Session::loadVideo, this, [&](int, const QString &path, bool) { began = m_session->resumeAt(path); });
        asked();
        const int id = m_session->unpack(sent);
        QVERIFY(id != 0);
        QCOMPARE(m_session->count(), 1); // 空のタブに入る
        QCOMPARE(m_session->path(), at(QStringLiteral("v.mp4")));
        QCOMPARE(began, 42.5);
        QCOMPARE(m_session->resumeAt(at(QStringLiteral("v.mp4"))), 0.0); // その時だけ
        m_session->videoLoaded(id, true);
        QVERIFY(m_session->unpack(song) != 0);
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->kind(), QStringLiteral("audio"));
        QVERIFY(m_session->musicPlaying());
        QCOMPARE(from, 7.0);
        m_session->stepMusic(1); // 並びも付いて来る
        QVERIFY(m_session->path().endsWith(QStringLiteral("10.mp3")));
        QCOMPARE(from, 0.0);
        QCOMPARE(m_session->unpack(QStringLiteral("おかしなもの")), 0);
        QCOMPARE(m_session->unpack(QStringLiteral("{\"path\":\"/無い.mp4\"}")), 0);
    }

    void stoppedTabMovesStopped()
    {
        openFile(QStringLiteral("v.mp4"));
        const QString movie = m_session->pack(m_session->currentId(), {{QStringLiteral("playing"), false}});
        const QString file = m_session->createKept(QStringLiteral("並び"), {at(QStringLiteral("1.mp3")), at(QStringLiteral("2.mp3"))});
        m_session->open(file, true);
        m_session->playRow(1);
        m_session->toggleMusic();
        const int list = m_session->currentId();
        const QString kept = m_session->pack(list, {{QStringLiteral("position"), 3.0}});
        m_session->letGo(list);
        QCOMPARE(m_session->path(), at(QStringLiteral("v.mp4")));

        start();
        asked();
        const int id = m_session->unpack(movie);
        QCOMPARE(asked(), QStringList{QStringLiteral("load%1 paused").arg(id)});
        m_session->videoLoaded(id, true);
        QVERIFY(!asked().contains(QStringLiteral("play%1").arg(id)));
        QVERIFY(m_session->unpack(kept) != 0);
        QCOMPARE(m_session->kind(), QStringLiteral("playlist"));
        QVERIFY(m_session->hasMusic());
        QVERIFY(!m_session->musicPlaying());
        QCOMPARE(m_session->musicId(), m_session->currentId());
    }

    void apartPictureTurnsPages()
    {
        m_session->detach(); // 空のタブ
        QCOMPARE(m_session->stripCount(), 1);
        QVERIFY(!m_session->message().isEmpty());
        openFile(QStringLiteral("a.jpg"));
        const int id = m_session->currentId();
        m_session->detach();
        const auto name = [&] { return QFileInfo(m_session->index(0).data(Session::PathRole).toString()).fileName(); };
        m_session->stepApart(id, 1);
        QCOMPARE(name(), QStringLiteral("b.jpg"));
        m_session->stepApart(id, 1);
        QCOMPARE(name(), QStringLiteral("b.jpg"));
        QCOMPARE(m_session->path(), QString());
        openFile(QStringLiteral("v.mp4"));
        m_session->attach(id); // 元のタブに中身があれば、残る
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->path(), at(QStringLiteral("b.jpg")));
    }

    void whatComesAfterAVideo()
    {
        Preferences *preferences = m_session->preferences();
        const QString key = QStringLiteral("video.afterEnd");
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        asked();
        const QString repeat = QStringLiteral("play.repeat");
        QVERIFY(preferences->set(repeat, QStringLiteral("one")));
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(id)});
        QVERIFY(m_session->state().videoPlaying);
        QVERIFY(preferences->set(repeat, QStringLiteral("off")));

        QVERIFY(preferences->set(key, QStringLiteral("next")));
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("load%1").arg(id)});
        QVERIFY(m_session->path().endsWith(QStringLiteral("w.mp4")));
        m_session->videoLoaded(id, true);
        m_session->videoEnded(id); // 最後の 1 本
        QVERIFY(asked().isEmpty());
        QVERIFY(m_session->state().videoEnded);
    }

    void listHoldsWhatIsPlaying()
    {
        const auto names = [&] {
            QStringList all;
            for (const PlaylistModel::Entry &entry : m_session->list()->entries())
                all << QFileInfo(entry.path).fileName();
            return all.join(QLatin1Char(' '));
        };
        QCOMPARE(names(), QString());
        openFile(QStringLiteral("1.mp3"));
        QCOMPARE(names(), QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        QCOMPARE(names(), QStringLiteral("v.mp4")); // 足していない間は、入れ替わる
        QVERIFY(!m_session->listOwn());
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        asked();

        // 見ているものを足しても、2 つ並べずに、自分の並びにするだけ
        m_session->addToList({at(QStringLiteral("v.mp4"))});
        QCOMPARE(names(), QStringLiteral("v.mp4"));
        QVERIFY(m_session->listOwn());

        m_session->addUrlsToList({QUrl::fromLocalFile(at(QStringLiteral("w.mp4")))});
        m_session->addToList({at(QStringLiteral("2.mp3"))});
        QCOMPARE(names(), QStringLiteral("v.mp4 w.mp4 2.mp3"));
        QVERIFY(m_session->listOwn() && m_session->listSteps());
        QCOMPARE(m_session->list()->current(), 0);

        // 動画 → 動画 → 曲 と続く。止めていた 1.mp3 には戻らない
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("load%1").arg(id)});
        m_session->videoLoaded(id, true);
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("start 2.mp3")});
        QVERIFY(m_session->state().musicPlaying);
        QCOMPARE(m_session->list()->current(), 2);
        m_session->musicEnded(); // 最後。フォルダの次の曲へは行かない
        QCOMPARE(asked(), QStringList());
        QVERIFY(!m_session->state().musicPlaying);

        // リピートなら頭へ
        m_session->preferences()->set(QStringLiteral("play.repeat"), QStringLiteral("all"));
        m_session->playListRow(2);
        asked();
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("load%1").arg(id)});
        QCOMPARE(m_session->list()->current(), 0);
        QCOMPARE(m_session->count(), 2); // 音楽のタブと、動画のタブ。行き来しても増えない

        // 並びに無いものを開いても、並びは残る
        openFile(QStringLiteral("a.jpg"));
        QCOMPARE(names(), QStringLiteral("v.mp4 w.mp4 2.mp3"));
        m_session->playListRow(1); // 画像を見ている時は、新しいタブ
        QCOMPARE(m_session->count(), 3);
        m_session->stepMusic(-1);
        QVERIFY(m_session->path().endsWith(QStringLiteral("v.mp4")));
        QCOMPARE(m_session->count(), 3);

        QVERIFY(m_session->keepList(QStringLiteral("旅")));
        QCOMPARE(m_session->shown()->name(), QStringLiteral("旅")); // 残したものが、そのまま出る
        QCOMPARE(m_session->shown()->count(), 3);
        m_session->clearList();
        QCOMPARE(names(), QStringLiteral("v.mp4"));
        m_session->playShownRow(1);
        QVERIFY(m_session->path().endsWith(QStringLiteral("w.mp4")));
        QCOMPARE(m_session->shown()->current(), 1);
    }

    void steppingFromSongToMovie()
    {
        openFile(QStringLiteral("1.mp3"));
        m_session->addToList({at(QStringLiteral("v.mp4"))});
        asked();
        m_session->stepMusic(1); // 鳴っている途中で、次の動画へ
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        QVERIFY(!m_session->state().musicPlaying);
        QVERIFY(m_session->musicTitle() != QLatin1String("v"));
        asked();
        m_session->videoEnded(id); // 最後。飛ばした曲には戻らない
        QVERIFY(!m_session->state().musicPlaying);
        m_session->stepMusic(-1);
        QVERIFY(m_session->state().musicPlaying);
        QCOMPARE(m_session->list()->current(), 0);
    }

    void listTakesFolders()
    {
        m_session->addToList({m_dir->path()});
        QCOMPARE(m_session->list()->count(), 5); // 曲 3 つと動画 2 つ。画像は入らない
        QCOMPARE(asked(), QStringList()); // 足しただけでは鳴らない
        m_session->list()->moveTo(4, 0);
        m_session->playListRow(0);
        QVERIFY(m_session->path().endsWith(QStringLiteral("w.mp4")));
        while (m_session->list()->count() > 1)
            m_session->removeFromList(1);
        m_session->preferences()->set(QStringLiteral("play.repeat"), QStringLiteral("all"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, false);
        asked();
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(id)});
    }

    void placesOnTheNetwork()
    {
        QStringList calls;
        std::function<void(const QString &, const QString &)> answer;
        Session::setConnector([&](const QString &url, const auto &done) {
            calls << url;
            answer = done;
        });
        QVERIFY(!m_session->openPlace(QStringLiteral("javascript://x")));
        QVERIFY(m_session->openPlace(QStringLiteral("smb://me:secret@nas/media/v.mp4")));
        QVERIFY(m_session->message().contains(QStringLiteral("nas")));
        answer({}, QStringLiteral("だめ"));
        QCOMPARE(m_session->message(), QStringLiteral("だめ"));
        QVERIFY(m_session->places().isEmpty()); // つながった所だけ覚える
        QCOMPARE(m_session->path(), QString());

        m_session->openPlace(QStringLiteral("smb://me:secret@nas/media/v.mp4"));
        const auto late = answer;
        m_session->openPlace(QStringLiteral("smb://nas/media/w.mp4"));
        late(at(QStringLiteral("v.mp4")), {}); // 待つ間に別のものを頼んだら、前の分は開かない
        QCOMPARE(m_session->path(), QString());
        answer(at(QStringLiteral("w.mp4")), {});
        QCOMPARE(m_session->path(), at(QStringLiteral("w.mp4")));
        QCOMPARE(m_session->places(), QStringList{QStringLiteral("smb://nas/media/w.mp4")});

        // 残してあった並び。1 つつなぐと、同じ所のものはまとめて決まる
        calls.clear();
        const QString file = at(QStringLiteral("nas.m3u8"));
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("#EXTM3U\nsmb://nas/media/1.mp3\nsmb://nas/media/2.mp3\nhttps://a.example/b.mp3\n");
        out.close();
        m_session->showKept(file);
        m_session->playShownRow(0);
        QCOMPARE(calls, QStringList{QStringLiteral("smb://nas/media/1.mp3")});
        asked();
        answer(at(QStringLiteral("1.mp3")), {});
        QCOMPARE(asked().last(), QStringLiteral("start 1.mp3"));
        QCOMPARE(m_session->shown()->entries().at(1).path, at(QStringLiteral("2.mp3")));
        m_session->playShownRow(2); // http は、そのまま渡す
        QCOMPARE(calls.size(), 1);
        QVERIFY(m_session->state().musicPlaying);
        QCOMPARE(m_session->musicTitle(), QStringLiteral("b"));

        m_session->open(QStringLiteral("https://a.example/%E6%B5%B7.mp4"));
        QCOMPARE(m_session->path(), QStringLiteral("https://a.example/%E6%B5%B7.mp4"));
        QVERIFY(m_session->shown()->count() == 3);
        m_session->open(QStringLiteral("https://a.example/a.jpg"));
        QVERIFY(m_session->message().contains(QStringLiteral("a.jpg")));
        QFile::remove(file);
        Session::setConnector({});
    }

    void foldersUpAndDown()
    {
        const QString top = m_session->folder()->path();
        QVERIFY(QDir(top).mkpath(QStringLiteral("x/y")));
        m_session->showFolder(top + QStringLiteral("/x/y"));
        QVERIFY(!m_session->showChildFolder());
        QVERIFY(m_session->showParentFolder());
        QVERIFY(m_session->showParentFolder());
        QCOMPARE(m_session->folder()->path(), top);
        QVERIFY(m_session->showChildFolder());
        QVERIFY(m_session->showChildFolder());
        QCOMPARE(m_session->folder()->path(), top + QStringLiteral("/x/y"));
        QVERIFY(!m_session->showChildFolder());
        m_session->showParentFolder();
        m_session->showFolder(top); // 自分で別の所へ移ったら、前の道は使わない
        QVERIFY(!m_session->showChildFolder());
        QVERIFY(QDir(top + QStringLiteral("/x")).removeRecursively());
    }

    void songRepeats()
    {
        m_session->preferences()->set(QStringLiteral("play.repeat"), QStringLiteral("one"));
        openFile(QStringLiteral("1.mp3"));
        asked();
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 1.mp3")});
        m_session->stepMusic(1); // 自分で押した時は、進む
        QCOMPARE(asked(), QStringList{QStringLiteral("start 2.mp3")});
        m_session->stepMusic(-1);
        asked();
        m_session->preferences()->set(QStringLiteral("play.repeat"), QStringLiteral("all"));
        // 鳴っている曲の後ろへ足すと、そのまま続く
        m_session->addToList({at(QStringLiteral("10.mp3"))});
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 10.mp3")});
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 1.mp3")});
    }

    void modesFollowTheOpenSide()
    {
        QString next;
        connect(m_session.get(), &Session::queueMusic, this,
                [&next](const QString &path, double) { next = QFileInfo(path).fileName(); });
        const QString all = QStringLiteral("all"), off = QStringLiteral("off");
        openFile(QStringLiteral("10.mp3")); // フォルダの最後
        QCOMPARE(next, QString());
        m_session->cycleRepeat();
        QCOMPARE(m_session->repeat(), all);
        QCOMPARE(next, QStringLiteral("1.mp3")); // フォルダの頭へ
        QVERIFY(m_session->rangeName().contains(QStringLiteral("3")));

        // プレイリストの側を開いただけでは、今の範囲は動かない
        m_session->createKept(QStringLiteral("夜"), {at(QStringLiteral("2.mp3")), at(QStringLiteral("10.mp3")), at(QStringLiteral("1.mp3"))});
        m_session->showKept(m_session->playlistHome() + QStringLiteral("/夜.m3u8"));
        m_session->setListSide(true);
        QCOMPARE(next, QStringLiteral("1.mp3"));
        QCOMPARE(m_session->repeat(), off); // まだ、こちらにはかかっていない
        asked();
        m_session->cycleRepeat();
        QCOMPARE(m_session->repeat(), all);
        QCOMPARE(asked(), QStringList()); // 今の曲は、そのまま続く
        QCOMPARE(m_session->shown()->current(), 1); // 同じ曲があれば、そこから
        m_session->musicEnded();
        m_session->musicEnded();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 1.mp3"), QStringLiteral("start 2.mp3")}));

        // フォルダの側へ戻して押すと、フォルダへ
        m_session->setListSide(false);
        QCOMPARE(m_session->repeat(), off);
        m_session->cycleRepeat();
        QCOMPARE(m_session->shown()->current(), -1);
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 10.mp3")});
        m_session->cycleRepeat();
        QCOMPARE(m_session->repeat(), QStringLiteral("one"));
        m_session->cycleRepeat();
        QCOMPARE(m_session->repeat(), off);

        // 並びに無い曲からは、並びの頭へ
        m_session->createKept(QStringLiteral("朝"), {at(QStringLiteral("2.mp3")), at(QStringLiteral("1.mp3"))});
        m_session->showKept(m_session->playlistHome() + QStringLiteral("/朝.m3u8"));
        m_session->setListSide(true);
        m_session->toggleShuffle();
        QVERIFY(m_session->shuffle());
        m_session->toggleShuffle();
        QCOMPARE(next, QStringLiteral("2.mp3"));
        m_session->musicEnded();
        m_session->musicEnded();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 2.mp3"), QStringLiteral("start 1.mp3")}));
    }

    void modesCarryOn()
    {
        // 「次の曲へ」が切でも、シャッフルか全体のリピートなら続ける
        m_session->preferences()->set(QStringLiteral("music.playNext"), false);
        openFile(QStringLiteral("1.mp3"));
        m_session->toggleShuffle();
        asked();
        m_session->musicEnded();
        QCOMPARE(asked().size(), 1);
    }

    void moviesOfTheFolder()
    {
        openFile(QStringLiteral("v.mp4"));
        const int id = m_session->currentId();
        m_session->videoLoaded(id, true);
        QVERIFY(m_session->canStep());
        QVERIFY(!m_session->listSteps());
        m_session->cycleRepeat();
        m_session->videoEnded(id);
        QCOMPARE(m_session->path(), at(QStringLiteral("w.mp4")));
        m_session->videoLoaded(id, true);
        m_session->videoEnded(id); // 最後から頭へ
        QCOMPARE(m_session->path(), at(QStringLiteral("v.mp4")));
        m_session->videoLoaded(id, true);
        m_session->cycleRepeat(); // この 1 つ
        asked();
        m_session->videoEnded(id);
        QCOMPARE(asked(), QStringList{QStringLiteral("play%1").arg(id)});
        m_session->stepMusic(1);
        QCOMPARE(m_session->path(), at(QStringLiteral("w.mp4")));
        m_session->cycleRepeat(); // 切
        m_session->videoLoaded(id, true);
        m_session->stepMusic(1); // 最後
        QCOMPARE(m_session->path(), at(QStringLiteral("w.mp4")));
        m_session->toggleShuffle();
        m_session->videoEnded(id);
        QCOMPARE(m_session->path(), at(QStringLiteral("v.mp4")));
        m_session->videoLoaded(id, true);
        asked();
        m_session->videoEnded(id); // 全部を 1 度ずつ見た
        QCOMPARE(asked(), QStringList());
    }

    void keptPlaylists()
    {
        const QString name = QStringLiteral("消す %1").arg(QDateTime::currentMSecsSinceEpoch());
        const QString file = m_session->createKept(name, {at(QStringLiteral("2.mp3"))});
        QCOMPARE(QFileInfo(file).completeBaseName(), name);
        const QString second = m_session->createKept(name); // 同じ名前なら、番号を付ける
        QVERIFY(second != file && !second.isEmpty());
        QCOMPARE(m_session->playlists().size(), 2);
        QCOMPARE(m_session->shown()->file(), second); // 作ったものが出る
        QSignalSpy changed(m_session.get(), &Session::keptChanged);
        QVERIFY(m_session->renameKept(second, QStringLiteral("朝の道")));
        QVERIFY(!changed.isEmpty());
        QCOMPARE(m_session->shown()->name(), QStringLiteral("朝の道"));
        m_session->addUrlsToShown({QUrl::fromLocalFile(at(QStringLiteral("1.mp3")))});
        QCOMPARE(m_session->shown()->count(), 1);
        QCOMPARE(m_session->list()->count(), 0); // 今のプレイリストには入らない

        // 鳴らしている並びを捨てても、曲は続く
        m_session->showKept(file);
        m_session->playShownRow(0);
        m_session->open(file, true);
        asked();
        QStandardPaths::setTestModeEnabled(false); // 試験用の置き場には、ゴミ箱が無い
        const bool gone = m_session->deleteKept(file);
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY2(gone, qPrintable(m_session->message()));
        QVERIFY(!QFileInfo::exists(file));
        QCOMPARE(m_session->shown(), m_session->list());
        QVERIFY(m_session->musicPlaying());
        QVERIFY(m_session->kind() != QLatin1String("playlist"));
        m_session->showMusic();
        QCOMPARE(m_session->musicPath(), at(QStringLiteral("2.mp3")));
        QCOMPARE(asked(), QStringList());
        // ゴミ箱に、試験のものを残さない
        const QString user = QString::number(::getuid());
        for (const QString &trash : {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Trash"),
                                     QDir::homePath() + QStringLiteral("/.local/share/Trash"),
                                     QDir::tempPath() + QStringLiteral("/.Trash-") + user}) {
            QFile::remove(trash + QStringLiteral("/files/") + name + QStringLiteral(".m3u8"));
            QFile::remove(trash + QStringLiteral("/info/") + name + QStringLiteral(".m3u8.trashinfo"));
        }
        const QString temporary = QDir::tempPath() + QStringLiteral("/.Trash-") + user;
        for (const char *empty : {"/files", "/info", ""}) // 中身があれば、消えない
            QDir().rmdir(temporary + QLatin1String(empty));
    }

    void closingAndReopening()
    {
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("b.jpg"), true);
        m_session->close(1);
        QCOMPARE(m_session->count(), 1);
        QVERIFY(m_session->path().endsWith(QStringLiteral("a.jpg")));
        m_session->reopen();
        QCOMPARE(m_session->count(), 2);
        QVERIFY(m_session->path().endsWith(QStringLiteral("b.jpg")));
        m_session->close(0);
        m_session->close(0);
        QCOMPARE(m_session->count(), 1); // 最後は空のタブが残る
        QCOMPARE(m_session->kind(), QString());
    }

    void brokenVideo()
    {
        openFile(QStringLiteral("1.mp3"));
        openFile(QStringLiteral("v.mp4"));
        asked();
        m_session->videoFailed(m_session->currentId(), QStringLiteral("壊れている"));
        QVERIFY(m_session->message().contains(QStringLiteral("v.mp4")));
        QVERIFY(m_session->musicPlaying());
        QCOMPARE(m_session->kind(), QString());
    }

    void tabsAreForgottenUnlessAsked()
    {
        m_session->restore({});
        openFile(QStringLiteral("a.jpg"));
        m_session->save();
        QVERIFY(!QSettings().contains(QStringLiteral("session")));
        m_session->preferences()->set(QStringLiteral("tabs.restore"), true);
        QVERIFY(QSettings().contains(QStringLiteral("session"))); // 入れた時から覚える
        m_session->preferences()->set(QStringLiteral("tabs.restore"), false);
        QVERIFY(!QSettings().contains(QStringLiteral("session"))); // 切れば消す
        start();
        m_session->restore({});
        QCOMPARE(m_session->path(), QString());
    }

    void tabsAreRestoredPaused()
    {
        m_session->preferences()->set(QStringLiteral("tabs.restore"), true);
        m_session->restore({});
        openFile(QStringLiteral("a.jpg"));
        openFile(QStringLiteral("v.mp4"), true);
        m_session->save();
        start();
        asked();
        m_session->restore({});
        QCOMPARE(m_session->count(), 2);
        QCOMPARE(m_session->current(), 1);
        QCOMPARE(asked(), QStringList{QStringLiteral("load%1 paused").arg(m_session->currentId())});
        m_session->videoLoaded(m_session->currentId(), true);
        QVERIFY(!m_session->state().videoPlaying);
    }

    void nextSongIsKnownInAdvance()
    {
        QString next;
        connect(m_session.get(), &Session::queueMusic, this,
                [&next](const QString &path, double) { next = QFileInfo(path).fileName(); });
        openFile(QStringLiteral("1.mp3"));
        QCOMPARE(next, QStringLiteral("2.mp3"));
        m_session->musicEnded();
        QCOMPARE(next, QStringLiteral("10.mp3"));
        QVERIFY(m_session->canOverlap());
        m_session->preferences()->set(QStringLiteral("music.playNext"), false);
        QCOMPARE(next, QString());
        QVERIFY(!m_session->canOverlap());
        m_session->preferences()->set(QStringLiteral("music.playNext"), true);
        QCOMPARE(next, QStringLiteral("10.mp3"));

        m_session->newPlaylist({at(QStringLiteral("10.mp3")), at(QStringLiteral("1.mp3")), at(QStringLiteral("2.mp3"))});
        m_session->playRow(0);
        QCOMPARE(next, QStringLiteral("1.mp3"));
        m_session->playlist()->moveTo(2, 1); // 並べ替えると、続く曲も替わる
        QCOMPARE(next, QStringLiteral("2.mp3"));
        m_session->preferences()->set(QStringLiteral("music.shuffle"), true);
        const QString promised = next;
        asked();
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start ") + promised});
    }

    void playsSongsInGivenOrder()
    {
        QString next;
        connect(m_session.get(), &Session::queueMusic, this,
                [&next](const QString &path, double) { next = QFileInfo(path).fileName(); });
        m_session->playSongs({at(QStringLiteral("10.mp3")), at(QStringLiteral("1.mp3"))}, at(QStringLiteral("10.mp3")));
        QCOMPARE(m_session->musicPath(), at(QStringLiteral("10.mp3")));
        QCOMPARE(next, QStringLiteral("1.mp3"));
        m_session->musicEnded();
        QCOMPARE(m_session->musicPath(), at(QStringLiteral("1.mp3")));
        m_session->playSongs({at(QStringLiteral("ない.mp3"))}, at(QStringLiteral("ない.mp3")));
        QCOMPARE(m_session->musicPath(), at(QStringLiteral("1.mp3")));
    }

    void playsPartsFromTheLibrary()
    {
        QFile cue(at(QStringLiteral("10.cue")));
        QVERIFY(cue.open(QIODevice::WriteOnly));
        cue.write("TITLE \"X\"\nPERFORMER \"P\"\nFILE \"10.mp3\" MP3\nTRACK 01 AUDIO\nTITLE \"one\"\nINDEX 01 00:00:00\n"
                  "TRACK 02 AUDIO\nTITLE \"two\"\nPERFORMER \"Q\"\nINDEX 01 01:00:00\n");
        cue.close();
        SongLibrary *library = m_session->library();
        library->addFolder(QUrl::fromLocalFile(m_dir->path()));
        QTRY_COMPARE(library->songCount(), 4);
        library->setWords(QStringLiteral("x"));
        const QStringList songs = library->shownSongs();
        QCOMPARE(songs.size(), 2);

        QList<double> began, coming;
        connect(m_session.get(), &Session::startMusic, this,
                [&](const QString &, double, double start, double end) { began = {start, end}; });
        connect(m_session.get(), &Session::queueMusic, this,
                [&](const QString &path, double, double start, double end) {
                    coming = path.isEmpty() ? QList<double>() : QList<double>{start, end};
                });
        m_session->playSongs(songs, songs[0]);
        QCOMPARE(began, (QList<double>{0, 60}));
        QCOMPARE(coming, (QList<double>{60, 0}));
        QVERIFY(!m_session->canOverlap()); // もともと続いている
        QCOMPARE(m_session->musicTitle(), QStringLiteral("one"));
        QCOMPARE(m_session->musicArtist(), QStringLiteral("P"));
        QCOMPARE(m_session->musicSong(), songs[0]);
        m_session->musicEnded();
        QCOMPARE(began, (QList<double>{60, 0}));
        QCOMPARE(m_session->musicTitle(), QStringLiteral("two"));
        QCOMPARE(m_session->musicArtist(), QStringLiteral("Q"));
        QCOMPARE(coming, QList<double>());
        m_session->stepMusic(-1);
        QCOMPARE(m_session->musicSong(), songs[0]);
        m_session->preferences()->set(QStringLiteral("music.shuffle"), true);
        m_session->musicEnded();
        QCOMPARE(m_session->musicSong(), songs[1]);
        m_session->preferences()->set(QStringLiteral("music.shuffle"), false);

        // 足しても、範囲と並びはそのまま
        m_session->newPlaylist({at(QStringLiteral("1.mp3")), songs[1], songs[0], at(QStringLiteral("2.mp3"))});
        const auto &entries = m_session->playlist()->entries();
        QCOMPARE(entries.size(), 4);
        QCOMPARE(entries[1].start, 60.0);
        QCOMPARE(entries[1].title, QStringLiteral("two"));
        QCOMPARE(entries[2].end, 60.0);
        QVERIFY(!entries[3].part());
        m_session->playRow(2);
        QCOMPARE(m_session->musicSong(), songs[0]);
        openFile(QStringLiteral("10.mp3")); // ファイルから開けば、全体で 1 曲
        QCOMPARE(began, (QList<double>{0, 0}));
    }

    void stopsAtEndWhileMakingLyrics()
    {
        QString next;
        connect(m_session.get(), &Session::queueMusic, this,
                [&next](const QString &path, double) { next = QFileInfo(path).fileName(); });
        m_session->makeLyrics(); // 曲が無い
        QCOMPARE(m_session->lyricMaker()->path(), QString());
        openFile(QStringLiteral("1.mp3"));
        m_session->makeLyrics();
        QCOMPARE(m_session->lyricMaker()->path(), at(QStringLiteral("1.mp3")));
        QCOMPARE(next, QString());
        asked();
        m_session->musicEnded();
        QCOMPARE(m_session->musicPath(), at(QStringLiteral("1.mp3")));
        QVERIFY(!m_session->musicPlaying());
        QCOMPARE(asked(), QStringList());
        m_session->lyricMaker()->close();
        QCOMPARE(next, QStringLiteral("2.mp3"));
    }

    void shuffleHearsEverySongOnce()
    {
        m_session->preferences()->set(QStringLiteral("music.shuffle"), true);
        openFile(QStringLiteral("2.mp3"));
        m_session->musicEnded();
        const QStringList before = asked();
        m_session->stepMusic(-1);
        QCOMPARE(asked(), QStringList{QStringLiteral("start 2.mp3")});
        m_session->stepMusic(1); // 戻った後の「次」は、さっきと同じ曲
        QCOMPARE(asked(), QStringList{before.last()});
        m_session->musicEnded();
        QStringList all = before + asked();
        all.sort();
        QCOMPARE(all, (QStringList{QStringLiteral("start 1.mp3"), QStringLiteral("start 10.mp3"), QStringLiteral("start 2.mp3")}));
        m_session->musicEnded();
        QVERIFY(asked().isEmpty());
        QVERIFY(!m_session->musicPlaying());
    }

    void shuffleFollowsThePlaylist()
    {
        m_session->newPlaylist({at(QStringLiteral("1.mp3")), at(QStringLiteral("2.mp3")), at(QStringLiteral("10.mp3"))});
        m_session->playRow(1);
        m_session->preferences()->set(QStringLiteral("music.shuffle"), true); // 途中で入れても、今の曲は続く
        QVERIFY(QFile::remove(at(QStringLiteral("10.mp3"))));
        m_session->musicEnded();
        m_session->musicEnded();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 2.mp3"), QStringLiteral("start 1.mp3")}));
        QVERIFY(!m_session->musicPlaying());
    }

    void playlistDrivesTheMusic()
    {
        m_session->newPlaylist({at(QStringLiteral("10.mp3")), at(QStringLiteral("1.mp3"))});
        QCOMPARE(m_session->kind(), QStringLiteral("playlist"));
        PlaylistModel *list = m_session->playlist();
        QVERIFY(list);
        QCOMPARE(list->count(), 2);
        m_session->playRow(0);
        list->moveTo(1, 0); // 並べ替えると、次の曲も替わる
        m_session->musicEnded();
        QCOMPARE(asked(), QStringList{QStringLiteral("start 10.mp3")});
        QVERIFY(!m_session->musicPlaying());

        m_session->playRow(0);
        m_session->close(m_session->current()); // 音楽のタブを兼ねているので、閉じると止まる
        m_session->musicEnded();
        QCOMPARE(asked(), (QStringList{QStringLiteral("start 1.mp3"), QStringLiteral("pause")}));
    }
};

QTEST_GUILESS_MAIN(SessionTest)
#include "tst_Session.moc"
