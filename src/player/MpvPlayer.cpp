#include "MpvPlayer.h"

#include "MediaKind.h"
#include "ViewTransform.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>

#include <mpv/client.h>

#include <algorithm>
#include <cstring>
#include <utility>

MpvPlayer::MpvPlayer(QObject *parent, bool audioOnly)
    : QObject(parent)
    , m_core(MpvCore::create(audioOnly))
    , m_rendererReady(audioOnly) // 音楽は、絵を描く準備を待たない
{
    if (!m_core) {
        m_error = tr("再生の部品（libmpv）を始められませんでした。");
        return;
    }
    mpv_handle *mpv = m_core->handle();
    mpv_observe_property(mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "disc-menu-active", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "dwidth", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 0, "dheight", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 0, "hwdec-current", MPV_FORMAT_STRING);
    m_core->setPlayer(this);
    // 届け先を入れる前に来た知らせを取りこぼさない
    QMetaObject::invokeMethod(this, &MpvPlayer::processEvents, Qt::QueuedConnection);
}

MpvPlayer::~MpvPlayer()
{
    if (m_core)
        m_core->setPlayer(nullptr);
}

void MpvPlayer::openPath(const QString &path, bool paused, double gain)
{
    if (!m_core)
        return;
    if (!m_rendererReady) {
        m_pending = path;
        m_pendingPaused = paused;
        m_pendingGain = gain;
        return;
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        setError(tr("見つかりません"));
        emit failed(m_error);
        return;
    }
    const QString absolute = info.absoluteFilePath();
    if (std::exchange(m_advancedTo, {}) == absolute && !paused) {
        update(m_name, info.fileName(), &MpvPlayer::nameChanged);
        setError({});
        return; // もう鳴り始めている
    }
    if (Media::kindOfPath(absolute) == MediaKind::Disc && !info.isFile()) {
        load(QStringLiteral("dvd://menu"), absolute, paused, gain);
    } else {
        load(absolute, {}, paused, gain); // ISO は libmpv が中身を見て判断する
    }
    update(m_name, info.fileName(), &MpvPlayer::nameChanged);
}

void MpvPlayer::load(const QString &target, const QString &discDevice, bool paused, double gain)
{
    setError({});
    m_queued = false; // 読み込むと、待っていたものは消える
    m_advancing = false;
    if (!discDevice.isEmpty()) {
        const QByteArray device = QFile::encodeName(discDevice);
        mpv_set_property_string(m_core->handle(), "dvd-device", device.constData());
    }
    setFlag("pause", paused);
    // 音量はファイルごとの設定として渡す。鳴っている曲の音量は、替わる瞬間まで動かない
    command({"loadfile", QFile::encodeName(target), "replace", "-1",
             "volume-gain=" + QByteArray::number(gain, 'f', 2)});
}

void MpvPlayer::queuePath(const QString &path, double gain)
{
    if (!m_core)
        return;
    if (m_queued)
        command({"playlist-clear"}); // 今のものは残る
    m_queued = !path.isEmpty();
    if (m_queued)
        command({"loadfile", QFile::encodeName(path), "append", "-1",
                 "volume-gain=" + QByteArray::number(gain, 'f', 2)});
}

void MpvPlayer::setGain(double gain)
{
    if (m_core && m_loaded)
        mpv_set_property_async(m_core->handle(), 0, "volume-gain", MPV_FORMAT_DOUBLE, &gain);
}

void MpvPlayer::setHardware(bool on)
{
    command({"set", "hwdec", on ? "auto-safe" : "no"});
}

// 読み込んでいる途中でも受け付ける。命令は順番どおりに届くので、読み終わった時に効いている
void MpvPlayer::play()
{
    if (!m_core)
        return;
    m_pendingPaused = false;
    if (m_ended)
        seekTo(0);
    setFlag("pause", false);
}

void MpvPlayer::pause()
{
    if (!m_core)
        return;
    m_pendingPaused = true;
    setFlag("pause", true);
}

void MpvPlayer::seekTo(double seconds)
{
    if (m_loaded)
        command({"seek", QByteArray::number(std::max(0.0, seconds), 'f', 3), "absolute"});
}

void MpvPlayer::seekBy(double seconds)
{
    if (m_loaded)
        command({"seek", QByteArray::number(seconds, 'f', 3), "relative"});
}

void MpvPlayer::stepSection(int count)
{
    if (m_loaded)
        command({"add", "chapter", QByteArray::number(count)});
}

void MpvPlayer::setVolume(double volume)
{
    if (!m_core)
        return;
    double value = std::clamp(volume, 0.0, 100.0);
    mpv_set_property_async(m_core->handle(), 0, "volume", MPV_FORMAT_DOUBLE, &value);
}

void MpvPlayer::discCommand(const QString &action)
{
    if (m_disc)
        command({"discnav", action.toUtf8()});
}

void MpvPlayer::discPointer(QPointF point, QSizeF view, bool click)
{
    if (!m_discMenu)
        return;
    const auto source = ViewTransform().toSource(point, view, m_videoSize);
    if (!source)
        return;
    command({"discnav", click ? "mouse-click" : "mouse-move",
             QByteArray::number(source->x(), 'f', 6), QByteArray::number(source->y(), 'f', 6)});
}

void MpvPlayer::command(const QList<QByteArray> &arguments)
{
    if (!m_core)
        return;
    QList<const char *> raw;
    for (const QByteArray &argument : arguments)
        raw << argument.constData();
    raw << nullptr;
    mpv_command_async(m_core->handle(), 0, raw.data());
}

void MpvPlayer::setFlag(const char *property, bool value)
{
    int flag = value ? 1 : 0;
    mpv_set_property_async(m_core->handle(), 0, property, MPV_FORMAT_FLAG, &flag);
}

void MpvPlayer::setError(const QString &error)
{
    if (!error.isEmpty())
        qWarning().noquote() << error;
    update(m_error, error, &MpvPlayer::errorChanged);
}

void MpvPlayer::rendererReady()
{
    m_rendererReady = true;
    if (!m_pending.isEmpty())
        openPath(std::exchange(m_pending, {}), m_pendingPaused, m_pendingGain);
}

void MpvPlayer::rendererFailed(const QString &reason)
{
    setError(tr("映像を描く準備に失敗しました: %1").arg(reason));
}

void MpvPlayer::processEvents()
{
    if (!m_core)
        return;
    for (;;) {
        const mpv_event *event = mpv_wait_event(m_core->handle(), 0);
        switch (event->event_id) {
        case MPV_EVENT_NONE:
            return;
        case MPV_EVENT_START_FILE: {
            if (!std::exchange(m_advancing, false))
                break;
            m_queued = false;
            char *path = mpv_get_property_string(m_core->handle(), "path");
            m_advancedTo = path ? QFile::decodeName(path) : QString();
            mpv_free(path);
            emit advanced();
            break;
        }
        case MPV_EVENT_FILE_LOADED: {
            update(m_loaded, true, &MpvPlayer::loadedChanged);
            // 音の無い動画では "no" になる。ディスクは、メニューで音が無くても音のあるものとして扱う
            char *track = mpv_get_property_string(m_core->handle(), "aid");
            int menu = 0;
            const bool isDisc = mpv_get_property(m_core->handle(), "disc-menu-active", MPV_FORMAT_FLAG, &menu) >= 0;
            const bool sound = isDisc || (track && std::strcmp(track, "no") != 0);
            mpv_free(track);
            emit opened(sound);
            break;
        }
        case MPV_EVENT_END_FILE: {
            const auto *end = static_cast<const mpv_event_end_file *>(event->data);
            // 最後のものは keep-open で止まるので、ここへ来るのは次へ進む時だけ
            if (end->reason == MPV_END_FILE_REASON_EOF) {
                m_advancing = true;
                break;
            }
            update(m_loaded, false, &MpvPlayer::loadedChanged);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                setError(QString::fromUtf8(mpv_error_string(end->error)));
                emit failed(m_error);
            }
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE:
            onProperty(*static_cast<const mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_COMMAND_REPLY:
            if (event->error < 0)
                qWarning("mpv の命令が通りませんでした: %s", mpv_error_string(event->error));
            break;
        case MPV_EVENT_LOG_MESSAGE: {
            const auto *log = static_cast<const mpv_event_log_message *>(event->data);
            qWarning().noquote() << "mpv" << log->prefix << QString::fromUtf8(log->text).trimmed();
            break;
        }
        default:
            break;
        }
    }
}

void MpvPlayer::updateEnded()
{
    // 次へ進む瞬間にも一度立つことがある。それは終わりではない。
    // 次のものを渡すのが間に合わなかった時は、最後で止まる（keep-open）ので見分けられる
    update(m_ended, m_eof && (!m_queued || m_paused), &MpvPlayer::endedChanged);
}

void MpvPlayer::onProperty(const mpv_event_property &property)
{
    // 値が無い間（何も開いていない時など）は data が空で来る
    const bool present = property.format != MPV_FORMAT_NONE && property.data;
    const auto flag = [&] { return present && *static_cast<const int *>(property.data) != 0; };
    const auto number = [&] { return present ? *static_cast<const double *>(property.data) : 0.0; };
    const auto integer = [&] { return present ? int(*static_cast<const int64_t *>(property.data)) : 0; };
    const auto is = [&](const char *name) { return std::strcmp(property.name, name) == 0; };

    if (is("pause")) {
        update(m_paused, flag(), &MpvPlayer::pausedChanged);
        updateEnded();
    } else if (is("eof-reached")) {
        m_eof = flag();
        updateEnded();
    } else if (is("time-pos")) {
        update(m_position, number(), &MpvPlayer::positionChanged);
    } else if (is("duration")) {
        update(m_duration, number(), &MpvPlayer::durationChanged);
    } else if (is("volume")) {
        if (present)
            update(m_volume, number(), &MpvPlayer::volumeChanged);
    } else if (is("disc-menu-active")) {
        // ディスクを開いている間だけ値がある
        update(m_disc, present, &MpvPlayer::discChanged);
        update(m_discMenu, flag(), &MpvPlayer::discMenuChanged);
    } else if (is("dwidth")) {
        m_videoSize.setWidth(integer());
    } else if (is("dheight")) {
        m_videoSize.setHeight(integer());
    } else if (is("hwdec-current")) {
        const QString value = present
            ? QString::fromUtf8(*static_cast<const char *const *>(property.data))
            : QString();
        update(m_decoder, value, &MpvPlayer::decoderChanged);
    }
}
