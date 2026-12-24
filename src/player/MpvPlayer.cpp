#include "MpvPlayer.h"

#include "ViewTransform.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <mpv/client.h>

#include <algorithm>
#include <cstring>
#include <sys/stat.h>
#include <utility>

namespace {

bool isBlockDevice(const QString &path)
{
    struct stat info;
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 && S_ISBLK(info.st_mode);
}

bool isDvdFolder(const QString &path)
{
    // Linux は大文字と小文字を分けるが、写した DVD は小文字のこともある
    const QStringList found = QDir(path).entryList(
        {QStringLiteral("VIDEO_TS"), QStringLiteral("VIDEO_TS.IFO")}, QDir::Dirs | QDir::Files);
    return !found.isEmpty();
}

} // namespace

MpvPlayer::MpvPlayer(QObject *parent)
    : QObject(parent)
    , m_core(MpvCore::create())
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

void MpvPlayer::openUrl(const QUrl &url)
{
    if (!url.isLocalFile()) {
        setError(tr("開けるのは、この PC にあるファイルだけです。"));
        return;
    }
    openPath(url.toLocalFile());
}

void MpvPlayer::openDiscDrive()
{
    const QString drive = QStringLiteral("/dev/sr0");
    if (!isBlockDevice(drive)) {
        setError(tr("光学ドライブが見つかりません（%1）。").arg(drive));
        return;
    }
    openPath(drive);
}

void MpvPlayer::openPath(const QString &path)
{
    if (!m_core)
        return;
    if (!m_rendererReady) {
        m_pending = path;
        return;
    }

    const QFileInfo info(path);
    if (!info.exists()) {
        setError(tr("見つかりません: %1").arg(path));
        return;
    }
    const QString absolute = info.absoluteFilePath();
    if (isBlockDevice(absolute) || (info.isDir() && isDvdFolder(absolute))) {
        load(QStringLiteral("dvd://menu"), absolute);
    } else if (info.isDir()) {
        setError(tr("このフォルダは DVD ではありません: %1").arg(absolute));
        return;
    } else {
        load(absolute, {}); // ISO は libmpv が中身を見て判断する
    }
    update(m_name, info.fileName(), &MpvPlayer::nameChanged);
}

void MpvPlayer::load(const QString &target, const QString &discDevice)
{
    setError({});
    if (!discDevice.isEmpty()) {
        const QByteArray device = QFile::encodeName(discDevice);
        mpv_set_property_string(m_core->handle(), "dvd-device", device.constData());
    }
    setFlag("pause", false);
    command({"loadfile", QFile::encodeName(target)});
}

void MpvPlayer::togglePause()
{
    if (!m_loaded)
        return;
    if (m_ended)
        seekTo(0);
    setFlag("pause", m_ended ? false : !m_paused);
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
        openPath(std::exchange(m_pending, {}));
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
        case MPV_EVENT_FILE_LOADED:
            update(m_loaded, true, &MpvPlayer::loadedChanged);
            break;
        case MPV_EVENT_END_FILE: {
            const auto *end = static_cast<const mpv_event_end_file *>(event->data);
            update(m_loaded, false, &MpvPlayer::loadedChanged);
            if (end->reason == MPV_END_FILE_REASON_ERROR)
                setError(tr("開けませんでした: %1").arg(QString::fromUtf8(mpv_error_string(end->error))));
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
    } else if (is("eof-reached")) {
        update(m_ended, flag(), &MpvPlayer::endedChanged);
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
