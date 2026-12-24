#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// メディアキーやデスクトップの音楽の表示とつなぐ（MPRIS）。
// D-Bus が無い環境では、黙って何もしない
class Mpris : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active MEMBER active NOTIFY changed)
    Q_PROPERTY(bool playing MEMBER playing NOTIFY changed)
    Q_PROPERTY(bool canStep MEMBER canStep NOTIFY changed)
    Q_PROPERTY(bool shuffle MEMBER shuffle NOTIFY changed)
    Q_PROPERTY(bool fullscreen MEMBER fullscreen NOTIFY changed)
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(QString artist MEMBER artist NOTIFY changed)
    Q_PROPERTY(QString path MEMBER path NOTIFY changed)
    Q_PROPERTY(QUrl cover MEMBER cover NOTIFY changed)
    Q_PROPERTY(double duration MEMBER duration NOTIFY changed)
    Q_PROPERTY(double volume MEMBER volume NOTIFY changed)
    Q_PROPERTY(double position MEMBER position WRITE setPosition NOTIFY positionChanged)

public:
    explicit Mpris(QObject *parent = nullptr);
    ~Mpris() override;

    void setPosition(double seconds);

    bool active = false;
    bool playing = false;
    bool canStep = false;
    bool shuffle = false;
    bool fullscreen = false;
    QString title;
    QString artist;
    QString path;
    QUrl cover;
    double duration = 0;
    double volume = 1;
    double position = 0; // 秒

signals:
    void changed();
    void positionChanged();
    // 相手からの頼みごと
    void run(const QString &action); // 操作の名前。core/Actions と同じもの
    void seekTo(double seconds);
    void volumeAsked(double value);
    void raise();
    void quit();

private:
    void publish();
    QVariantMap state() const;

    QString m_service;
    QVariantMap m_sent;
    bool m_pending = false;
    qint64 m_seen = 0; // 前に位置を受け取った時刻
};

class MprisRoot : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2")
    Q_PROPERTY(bool CanQuit READ yes)
    Q_PROPERTY(bool CanRaise READ yes)
    Q_PROPERTY(bool CanSetFullscreen READ yes)
    Q_PROPERTY(bool Fullscreen READ fullscreen WRITE setFullscreen)
    Q_PROPERTY(bool HasTrackList READ no)
    Q_PROPERTY(QString Identity READ identity)
    Q_PROPERTY(QString DesktopEntry READ desktopEntry)
    Q_PROPERTY(QStringList SupportedUriSchemes READ none)
    Q_PROPERTY(QStringList SupportedMimeTypes READ none)

public:
    explicit MprisRoot(Mpris *parent) : QDBusAbstractAdaptor(parent), m(parent) {}
    bool yes() const { return true; }
    bool no() const { return false; }
    bool fullscreen() const { return m->fullscreen; }
    void setFullscreen(bool on);
    QString identity() const { return QStringLiteral("LVXTN"); }
    QString desktopEntry() const { return QStringLiteral("lvxtn"); }
    QStringList none() const { return {}; }

public slots:
    void Raise() { emit m->raise(); }
    void Quit() { emit m->quit(); }

private:
    Mpris *m;
};

class MprisPlayer : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus READ status)
    Q_PROPERTY(double Rate READ rate WRITE setRate)
    Q_PROPERTY(double MinimumRate READ rate)
    Q_PROPERTY(double MaximumRate READ rate)
    Q_PROPERTY(bool Shuffle READ shuffle WRITE setShuffle)
    Q_PROPERTY(QVariantMap Metadata READ metadata)
    Q_PROPERTY(double Volume READ volume WRITE setVolume)
    Q_PROPERTY(qlonglong Position READ position)
    Q_PROPERTY(bool CanGoNext READ canStep)
    Q_PROPERTY(bool CanGoPrevious READ canStep)
    Q_PROPERTY(bool CanPlay READ active)
    Q_PROPERTY(bool CanPause READ active)
    Q_PROPERTY(bool CanSeek READ canSeek)
    Q_PROPERTY(bool CanControl READ yes)

public:
    explicit MprisPlayer(Mpris *parent) : QDBusAbstractAdaptor(parent), m(parent) {}
    QString status() const;
    double rate() const { return 1; }
    void setRate(double) {}
    bool shuffle() const { return m->shuffle; }
    void setShuffle(bool on);
    QVariantMap metadata() const;
    double volume() const { return m->volume; }
    void setVolume(double value) { emit m->volumeAsked(value); }
    qlonglong position() const { return qlonglong(m->position * 1e6); }
    bool canStep() const { return m->canStep; }
    bool active() const { return m->active; }
    bool canSeek() const { return m->active && m->duration > 0; }
    bool yes() const { return true; }
    QDBusObjectPath track() const;

public slots:
    void Next() { emit m->run(QStringLiteral("music.next")); }
    void Previous() { emit m->run(QStringLiteral("music.previous")); }
    void Pause();
    void PlayPause();
    void Stop() { Pause(); }
    void Play();
    void Seek(qlonglong Offset);
    void SetPosition(const QDBusObjectPath &TrackId, qlonglong Position);

signals:
    void Seeked(qlonglong Position);

private:
    Mpris *m;
};
