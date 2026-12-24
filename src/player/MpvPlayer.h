#pragma once

#include "MpvCore.h"

#include <QObject>
#include <QPointF>
#include <QSize>
#include <QSizeF>
#include <QtQml/qqmlregistration.h>

struct mpv_event_property;

// 動画 1 本（またはディスク 1 枚）の再生。
class MpvPlayer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool ended READ ended NOTIFY endedChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool disc READ disc NOTIFY discChanged)
    Q_PROPERTY(bool discMenu READ discMenu NOTIFY discMenuChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString decoder READ decoder NOTIFY decoderChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit MpvPlayer(QObject *parent = nullptr, bool audioOnly = false);
    ~MpvPlayer() override;

    std::shared_ptr<MpvCore> core() const { return m_core; }

    bool loaded() const { return m_loaded; }
    bool paused() const { return m_paused; }
    bool ended() const { return m_ended; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    double volume() const { return m_volume; }
    bool disc() const { return m_disc; }
    bool discMenu() const { return m_discMenu; }
    QString name() const { return m_name; }
    QString decoder() const { return m_decoder; }
    QString error() const { return m_error; }

    void setVolume(double volume);

    // gain は音量揃えで動かす量（dB）。この 1 本にだけ効く
    Q_INVOKABLE void openPath(const QString &path, bool paused = false, double gain = 0);
    // 終わったら間をあけずに続けるもの。空なら取り消す。続いた時は advanced を出す
    Q_INVOKABLE void queuePath(const QString &path, double gain = 0);
    Q_INVOKABLE void setGain(double gain);
    Q_INVOKABLE void setHardware(bool on); // GPU で再生する
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void seekTo(double seconds);
    Q_INVOKABLE void seekBy(double seconds);
    Q_INVOKABLE void stepSection(int count);
    // up / down / left / right / select / menu / prev
    Q_INVOKABLE void discCommand(const QString &action);
    // 画面の位置をディスクのメニューへ伝える
    Q_INVOKABLE void discPointer(QPointF point, QSizeF view, bool click);

signals:
    // 開き終わった。音の無い動画なら hasSound は偽
    void opened(bool hasSound);
    void failed(const QString &reason);
    // 先に渡しておいた次のものへ、自分で進んだ
    void advanced();
    void loadedChanged();
    void pausedChanged();
    void endedChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void discChanged();
    void discMenuChanged();
    void nameChanged();
    void decoderChanged();
    void errorChanged();

private slots:
    void processEvents();
    void rendererReady();
    void rendererFailed(const QString &reason);

private:
    void command(const QList<QByteArray> &arguments);
    void setFlag(const char *property, bool value);
    void setError(const QString &error);
    void load(const QString &target, const QString &discDevice, bool paused, double gain);
    void updateEnded();
    void onProperty(const mpv_event_property &property);

    template<typename T>
    void update(T &member, const T &value, void (MpvPlayer::*changed)())
    {
        if (member == value)
            return;
        member = value;
        emit (this->*changed)();
    }

    std::shared_ptr<MpvCore> m_core;
    bool m_rendererReady = false;
    // 描く準備ができる前に頼まれたもの
    QString m_pending;
    bool m_pendingPaused = false;
    double m_pendingGain = 0;
    bool m_queued = false;    // 次のものを渡してある
    bool m_advancing = false; // 次のものへ進んでいる途中
    QString m_advancedTo;     // 進んだ先。openPath で同じものを頼まれたら、読み直さない
    bool m_loaded = false;
    bool m_paused = false;
    bool m_ended = false;
    bool m_eof = false;
    double m_position = 0;
    double m_duration = 0;
    double m_volume = 100;
    bool m_disc = false;
    bool m_discMenu = false;
    QSize m_videoSize;
    QString m_name;
    QString m_decoder;
    QString m_error;
};

// 音楽。アプリ全体で 1 つだけ使う
class MusicPlayer : public MpvPlayer
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit MusicPlayer(QObject *parent = nullptr)
        : MpvPlayer(parent, true)
    {
    }
};
