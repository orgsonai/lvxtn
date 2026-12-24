#include "Mpris.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDateTime>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

const QString kObject = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kPlayer = QStringLiteral("org.mpris.MediaPlayer2.Player");

} // namespace

Mpris::Mpris(QObject *parent)
    : QObject(parent)
{
    new MprisRoot(this);
    new MprisPlayer(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.registerObject(kObject, this))
        return;
    m_service = QStringLiteral("org.mpris.MediaPlayer2.lvxtn");
    if (!bus.registerService(m_service)) { // もう 1 つ開いている
        m_service += QStringLiteral(".instance%1").arg(QCoreApplication::applicationPid());
        if (!bus.registerService(m_service)) {
            m_service.clear();
            return;
        }
    }
    m_sent = state();
    // 1 曲替わると値がいくつも動く。まとめて 1 回だけ知らせる
    connect(this, &Mpris::changed, this, [this] {
        if (std::exchange(m_pending, true))
            return;
        QMetaObject::invokeMethod(this, &Mpris::publish, Qt::QueuedConnection);
    });
}

Mpris::~Mpris()
{
    if (!m_service.isEmpty())
        QDBusConnection::sessionBus().unregisterService(m_service);
}

QVariantMap Mpris::state() const
{
    const auto *player = findChild<MprisPlayer *>();
    return {{QStringLiteral("PlaybackStatus"), player->status()}, {QStringLiteral("Metadata"), player->metadata()},
            {QStringLiteral("Volume"), volume},                  {QStringLiteral("Shuffle"), shuffle},
            {QStringLiteral("CanGoNext"), canStep},              {QStringLiteral("CanGoPrevious"), canStep},
            {QStringLiteral("CanPlay"), active},                 {QStringLiteral("CanPause"), active},
            {QStringLiteral("CanSeek"), player->canSeek()}};
}

void Mpris::publish()
{
    m_pending = false;
    const QVariantMap now = state();
    QVariantMap difference;
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        if (m_sent.value(it.key()) != it.value())
            difference.insert(it.key(), it.value());
    }
    if (difference.isEmpty())
        return;
    m_sent = now;
    QDBusMessage message = QDBusMessage::createSignal(kObject, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("PropertiesChanged"));
    message << kPlayer << difference << QStringList();
    QDBusConnection::sessionBus().send(message);
}

void Mpris::setPosition(double seconds)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double expected = position + (playing ? double(now - m_seen) / 1000 : 0);
    m_seen = now;
    if (position == seconds)
        return;
    position = seconds;
    emit positionChanged();
    // 普通に進む分は相手が自分で数える。飛んだ時だけ知らせる決まり
    if (!m_service.isEmpty() && std::abs(expected - seconds) > 1)
        emit findChild<MprisPlayer *>()->Seeked(qlonglong(seconds * 1e6));
}

void MprisRoot::setFullscreen(bool on)
{
    if (on != m->fullscreen)
        emit m->run(QStringLiteral("window.fullscreen"));
}

QString MprisPlayer::status() const
{
    return !m->active ? QStringLiteral("Stopped") : m->playing ? QStringLiteral("Playing") : QStringLiteral("Paused");
}

QDBusObjectPath MprisPlayer::track() const
{
    if (m->path.isEmpty())
        return QDBusObjectPath(QStringLiteral("/org/mpris/MediaPlayer2/TrackList/NoTrack"));
    const QByteArray name = QCryptographicHash::hash(m->path.toUtf8(), QCryptographicHash::Md5).toHex();
    return QDBusObjectPath(QStringLiteral("/lvxtn/track/") + QString::fromLatin1(name));
}

QVariantMap MprisPlayer::metadata() const
{
    QVariantMap map{{QStringLiteral("mpris:trackid"), QVariant::fromValue(track())}};
    if (m->path.isEmpty())
        return map;
    map.insert(QStringLiteral("xesam:title"), m->title);
    map.insert(QStringLiteral("xesam:url"), QUrl::fromLocalFile(m->path).toString(QUrl::FullyEncoded));
    if (!m->artist.isEmpty())
        map.insert(QStringLiteral("xesam:artist"), QStringList{m->artist});
    if (!m->cover.isEmpty())
        map.insert(QStringLiteral("mpris:artUrl"), m->cover.toString(QUrl::FullyEncoded));
    if (m->duration > 0)
        map.insert(QStringLiteral("mpris:length"), qlonglong(m->duration * 1e6));
    return map;
}

void MprisPlayer::setShuffle(bool on)
{
    if (on != m->shuffle)
        emit m->run(QStringLiteral("music.shuffle"));
}

void MprisPlayer::PlayPause()
{
    if (m->active)
        emit m->run(QStringLiteral("play.toggle"));
}

void MprisPlayer::Play()
{
    if (m->active && !m->playing)
        PlayPause();
}

void MprisPlayer::Pause()
{
    if (m->active && m->playing)
        PlayPause();
}

void MprisPlayer::Seek(qlonglong offset)
{
    if (!canSeek())
        return;
    const double wanted = m->position + double(offset) / 1e6;
    if (wanted > m->duration && m->canStep) // 終わりより先は「次の曲」という決まり
        Next();
    else
        emit m->seekTo(std::clamp(wanted, 0.0, m->duration));
}

void MprisPlayer::SetPosition(const QDBusObjectPath &id, qlonglong position)
{
    const double wanted = double(position) / 1e6;
    if (canSeek() && id == track() && wanted >= 0 && wanted <= m->duration)
        emit m->seekTo(wanted);
}
