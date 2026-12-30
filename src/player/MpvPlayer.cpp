#include "MpvPlayer.h"

#include "Midi.h"
#include "MidiRenderer.h"

#include "Equalizer.h"
#include "MediaInfo.h"
#include "MediaKind.h"
#include "PictureCache.h"
#include "Remote.h"
#include "SmbStream.h"
#include "Thumbnailer.h"
#include "UpscalePlan.h"

#include <memory>
#include <QDir>
#include <QThread>
#include <QDebug>
#include <QFile>
#include <QFileInfo>

#include <mpv/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <numbers>
#include <utility>

namespace {
constexpr double kShortestLoop = 0.2; // 秒
constexpr uint64_t kSnapshot = 1; // 返事を見分ける番号。ほかの命令は 0
constexpr uint64_t kSeek = 2;
// 値を聞いた時の番号。上の桁に、何本目に開いたものかを入れて、前の動画への返事を捨てる
constexpr uint64_t kSound = 3;
constexpr uint64_t kMenu = 4;
constexpr uint64_t kRate = 5;
constexpr uint64_t kDrops = 6;

// このファイルにだけ効く設定
QByteArray fileOptions(double gain, double start, double end)
{
    QByteArray options = "volume-gain=" + QByteArray::number(gain, 'f', 2);
    if (start > 0)
        options += ",start=" + QByteArray::number(start, 'f', 3);
    if (end > 0)
        options += ",end=" + QByteArray::number(end, 'f', 3);
    return options;
}

// gain だけ上げても -1 dB を超えないように、上げる前の音をどこで抑えるか
double limitFor(double gain)
{
    return gain > 0 ? std::clamp(std::pow(10, (-1 - gain) / 20), 0.0625, 1.0) : 1;
}

constexpr int kWatchTime = 3000; // ミリ秒
constexpr int kRelinkTime = 3000;
constexpr int kRelinkTimes = 20;
}

MpvPlayer::MpvPlayer(QObject *parent, bool audioOnly)
    : QObject(parent)
    , m_core(MpvCore::create(audioOnly))
    , m_rendererReady(audioOnly) // 音楽は、絵を描く準備を待たない
{
    if (!m_core) {
        m_error = tr("再生の部品（libmpv）を始められませんでした。");
        return;
    }
    connect(&m_shaping, &QTimer::timeout, this, &MpvPlayer::shapeSound);
    connect(&m_fading, &QTimer::timeout, this, &MpvPlayer::fade);
    connect(&m_gliding, &QTimer::timeout, this, &MpvPlayer::glide);
    connect(this, &MpvPlayer::waitingChanged, this, [this] {
        if (std::exchange(m_holding, m_waiting) != m_waiting)
            Thumbnailer::hold(m_waiting ? 1 : -1);
    });
    connect(&MidiRenderer::instance(), &MidiRenderer::finished, this, &MpvPlayer::midiReady);
    connect(&MidiRenderer::instance(), &MidiRenderer::progressed, this, [this](const QString &path, int percent) {
        if (path == m_midiOpen.path)
            update(m_waitingPercent, percent, &MpvPlayer::waitingChanged);
    });
    m_relinking.setSingleShot(true);
    connect(&m_relinking, &QTimer::timeout, this, &MpvPlayer::relink);
    connect(&m_watching, &QTimer::timeout, this, &MpvPlayer::watchSpeed);
    if (!audioOnly)
        m_watching.start(kWatchTime);
    observe();
}

void MpvPlayer::observe()
{
    mpv_handle *mpv = m_core->handle();
    mpv_observe_property(mpv, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "eof-reached", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "disc-menu-active", MPV_FORMAT_FLAG);
    // dwidth は回転の設定で縦横が入れ替わるので、回す前の値と、動画に書いてある向きから出す
    mpv_observe_property(mpv, 0, "video-params/dw", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 0, "video-params/dh", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 0, "video-dec-params/rotate", MPV_FORMAT_INT64);
    mpv_observe_property(mpv, 0, "speed", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "track-list", MPV_FORMAT_NODE);
    mpv_observe_property(mpv, 0, "chapter-list", MPV_FORMAT_NODE);
    mpv_observe_property(mpv, 0, "audio-delay", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "sub-delay", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "hwdec-current", MPV_FORMAT_STRING);
    mpv_observe_property(mpv, 0, "demuxer-cache-time", MPV_FORMAT_DOUBLE);
    mpv_observe_property(mpv, 0, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_observe_property(mpv, 0, "cache-buffering-state", MPV_FORMAT_INT64);
    m_core->setPlayer(this);
    // 届け先を入れる前に来た知らせを取りこぼさない
    QMetaObject::invokeMethod(this, &MpvPlayer::processEvents, Qt::QueuedConnection);
}

MpvPlayer::~MpvPlayer()
{
    if (m_holding)
        Thumbnailer::hold(-1);
    if (m_core)
        m_core->setPlayer(nullptr);
}

// ---- 曲を重ねる

void MpvPlayer::checkOverlap()
{
    if (m_overlap <= 0 || m_exclusive || !m_loaded || m_paused || m_duration <= 0 || m_loopEnd >= 0)
        return;
    // 短い曲では、真ん中まで削らない
    const double length = std::min(m_overlap * m_speed, m_duration / 3);
    const double left = m_duration - m_position;
    if (left > length + 1)
        m_overlapAsked = false; // 戻って聴き直した
    if (left > length || left < 0.3 || std::exchange(m_overlapAsked, true))
        return;
    emit overlapDue();
}

void MpvPlayer::swapCores()
{
    dropLeaving();
    const double left = (m_duration - m_position) / m_speed;
    const bool fresh = !m_other;
    if (fresh)
        m_other = MpvCore::create(true);
    if (!m_other)
        return; // 重ねずに、普通に替える
    m_core->setPlayer(nullptr);
    std::swap(m_core, m_other);
    const char *clear[] = {"playlist-clear", nullptr};
    mpv_command_async(m_other->handle(), 0, clear);
    m_leaving = true;
    m_fadeLength = std::max(0.1, left);
    m_fadeClock.invalidate();
    if (fresh) {
        command({"set", "audio-device", m_audioDevice});
        observe();
    } else {
        // 休んでいた間の知らせは、もう古い
        while (mpv_wait_event(m_core->handle(), 0)->event_id != MPV_EVENT_NONE) { }
        m_core->setPlayer(this);
    }
    m_advancing = m_eof = false;
    m_advancedTo.clear();
    m_filePosition = m_fileDuration = 0;
    update(m_loaded, false, &MpvPlayer::loadedChanged);
    updateEnded();
    command({"set", "speed", QByteArray::number(m_speed, 'f', 3)});
    sendVolume(*m_core, 0);
    m_chained = true; // 前に挟んだものが残っていれば外し、要るなら挟む
    m_chainOld = true;
}

void MpvPlayer::fade()
{
    const double done = !m_fadeClock.isValid() ? 0 : std::min(1.0, double(m_fadeClock.elapsed()) / 1000 / m_fadeLength);
    if (done >= 1) {
        dropLeaving();
        return;
    }
    // 2 つの曲を足した大きさが、途中でへこまない曲線
    sendVolume(*m_core, std::sin(done * std::numbers::pi / 2));
    sendVolume(*m_other, std::cos(done * std::numbers::pi / 2));
}

// 前の曲を止めて、今の曲を元の大きさにする
void MpvPlayer::dropLeaving()
{
    m_fading.stop();
    if (!std::exchange(m_leaving, false))
        return;
    const char *stop[] = {"stop", nullptr};
    mpv_command_async(m_other->handle(), 0, stop);
    int flag = 0; // 最後まで行くと、一時停止になっている
    mpv_set_property_async(m_other->handle(), 0, "pause", MPV_FORMAT_FLAG, &flag);
    sendVolume(*m_core, 1);
}

void MpvPlayer::sendVolume(MpvCore &core, double part)
{
    // libmpv の音量は、3 乗したものが音の大きさになる
    double value = m_wantedVolume * std::cbrt(part);
    mpv_set_property_async(core.handle(), 0, "volume", MPV_FORMAT_DOUBLE, &value);
}

void MpvPlayer::openPart(const QString &path, double gain, double start, double end, double from)
{
    if (!m_core)
        return;
    const Part part{start, end};
    if (part != m_part)
        m_advancedTo.clear(); // 同じファイルの、別の曲
    const QString file = Remote::direct(path) ? path : QFileInfo(path).absoluteFilePath();
    const bool playing = m_advancedTo == file;
    m_wanted = part;
    openPath(path, false, gain, from);
    m_wanted = {};
    if (playing)
        updateTimes();
}

void MpvPlayer::openPath(const QString &path, bool paused, double gain, double start)
{
    if (!m_core)
        return;
    if (!m_rendererReady) {
        m_pending = path;
        m_pendingPaused = paused;
        m_pendingGain = gain;
        m_pendingStart = start;
        return;
    }

    // MIDI は、音にし終わってから開く。待つ間、前の曲は止めておく
    if (Midi::isMidi(path) && !Remote::direct(path)) {
        const QString file = QFileInfo(path).absoluteFilePath();
        if (Midi::source(file) == file && QFileInfo(file).isFile()) {
            m_midiOpen = {file, paused, gain, start};
            if (m_loaded)
                setFlag("pause", true);
            update(m_name, QFileInfo(file).fileName(), &MpvPlayer::nameChanged);
            setError({});
            m_waiting = true;
            m_waitingPercent = 0;
            emit waitingChanged();
            MidiRenderer::instance().want(file);
            return;
        }
    }
    m_midiOpen = {}; // 別のものを開いた

    if (Remote::direct(path)) {
        if (std::exchange(m_advancedTo, {}) != path || paused)
            load(path, {}, paused, gain, start);
        else
            setError({}); // もう鳴り始めている
        update(m_name, Remote::name(path), &MpvPlayer::nameChanged);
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
        load(absolute, {}, paused, gain, start); // ISO は libmpv が中身を見て判断する
    }
    update(m_name, info.fileName(), &MpvPlayer::nameChanged);
}

namespace {
QByteArray nameFor(const QString &path)
{
    return SmbStream::handles(path) ? SmbStream::target(path) : QFile::encodeName(Midi::source(path)); // MIDI は音にしたもの
}
} // namespace

void MpvPlayer::load(const QString &target, const QString &discDevice, bool paused, double gain, double start)
{
    setError({});
    ++m_openRound; // 前のものへ聞いた返事は、もう要らない
    m_rest = Rest::No;
    m_wakeTo = -1;
    m_endKept = false;
    m_tracksDue = 0;
    m_file = discDevice.isEmpty() ? target : QString();
    m_aim = -1;
    m_seeks = 0;
    setLanding(Landing::Trusted);
    m_gliding.stop();
    m_opening = true;
    m_gain = m_wantedGain = gain;
    if (m_leveling && m_sentLimit != limitFor(gain)) {
        m_sentLimit = limitFor(gain);
        m_chainOld = true;
    }
    m_away = discDevice.isEmpty() && Remote::away(target);
    m_relinking.stop();
    m_relinkPlays = false;
    m_lostTries = 0;
    m_waiting = false;
    emit waitingChanged();
    update(m_ahead, 0.0, &MpvPlayer::aheadChanged);
    m_addedSubtitles.clear();
    m_sectionTarget = -1;
    stopLoop();
    if (std::exchange(m_overlapNext, false) && !paused)
        swapCores();
    else
        dropLeaving();
    m_overlapAsked = false;
    m_queued = false; // 読み込むと、待っていたものは消える
    refreshEqualizer();
    m_advancing = false;
    if (!discDevice.isEmpty()) {
        const QByteArray device = QFile::encodeName(discDevice);
        mpv_set_property_string(m_core->handle(), "dvd-device", device.constData());
    }
    setFlag("pause", paused);
    m_pendingPaused = paused;
    // 音量はファイルごとの設定として渡す。鳴っている曲の音量は、替わる瞬間まで動かない
    m_part = m_wanted;
    updateTimes();
    const Part range = start > 0 ? Part{m_part.start + start, m_part.end} : m_part;
    command({"loadfile", nameFor(target), "replace", "-1", fileOptions(gain, range.start, range.end) + remoteOptions(target)});
}

void MpvPlayer::midiReady(const QString &path, const QString &reason)
{
    if (path == m_midiOpen.path) {
        const MidiWait wait = std::exchange(m_midiOpen, {});
        m_waiting = false;
        emit waitingChanged();
        if (reason.isEmpty()) {
            openPath(wait.path, wait.paused, wait.gain, wait.start);
        } else {
            setError(reason);
            emit failed(m_error);
        }
    }
    if (path == m_midiQueue.path) {
        const MidiWait wait = std::exchange(m_midiQueue, {});
        if (reason.isEmpty())
            queuePath(wait.path, wait.gain, wait.start, wait.end);
    }
}

void MpvPlayer::queuePath(const QString &path, double gain, double start, double end)
{
    if (!m_core)
        return;
    if (m_queued)
        command({"playlist-clear"}); // 今のものは残る
    m_midiQueue = {};
    if (Midi::isMidi(path) && !Remote::direct(path) && Midi::source(QFileInfo(path).absoluteFilePath()) == QFileInfo(path).absoluteFilePath()) {
        // 音にし終わったら、続けて鳴らす所へ入れる
        m_queued = false;
        m_midiQueue = {QFileInfo(path).absoluteFilePath(), false, gain, start, end};
        MidiRenderer::instance().want(m_midiQueue.path);
        return;
    }
    m_queued = !path.isEmpty();
    m_nextPart = {start, end};
    if (m_queued)
        command({"loadfile", nameFor(path), "append", "-1", fileOptions(gain, start, end) + remoteOptions(path)});
    m_nextGain = gain;
}

void MpvPlayer::setGain(double gain)
{
    if (!m_core)
        return;
    if (!m_pending.isEmpty()) // まだ開いていない
        m_pendingGain = gain;
    m_wantedGain = gain;
    if (m_loaded && !m_opening && m_gain != gain)
        m_gliding.start(20);
}

// 一度に変えると、音量が跳ねて聞こえる
void MpvPlayer::glide()
{
    if (m_rest != Rest::No) {
        m_gain = m_wantedGain; // 起きる時に、この値で開く
        m_chainOld = m_chainOld || m_leveling;
        m_sentLimit = limitFor(m_gain);
        m_gliding.stop();
        return;
    }
    if (m_wantedGain > m_gain)
        sendLimit(m_wantedGain); // 上げる前に抑える
    m_gain = m_paused ? m_wantedGain : m_gain + std::clamp(m_wantedGain - m_gain, -0.3, 0.3);
    mpv_set_property_async(m_core->handle(), 0, "volume-gain", MPV_FORMAT_DOUBLE, &m_gain);
    if (m_gain == m_wantedGain) {
        sendLimit(m_gain);
        m_gliding.stop();
    }
}

void MpvPlayer::sendLimit(double gain)
{
    if (!m_leveling || m_sentLimit == limitFor(gain))
        return;
    m_sentLimit = limitFor(gain);
    command({"af-command", "level", "limit", QByteArray::number(m_sentLimit, 'f', 4), "alimiter@cap"});
}

void MpvPlayer::setLeveling(bool on)
{
    if (!m_core || on == m_leveling)
        return;
    m_leveling = on;
    m_sentLimit = limitFor(m_wantedGain);
    m_chainOld = true;
    refreshEqualizer();
}

QByteArray MpvPlayer::soundChain(const QList<double> &gains, double headroom) const
{
    QByteArray chain = m_chained ? equalizerChain(gains, headroom) : QByteArray();
    if (m_leveling)
        chain += (chain.isEmpty() ? "" : ",") + QByteArray("@level:lavfi=[alimiter@cap=level=0:latency=1:release=100:limit=")
            + QByteArray::number(m_sentLimit, 'f', 4) + "]";
    return chain;
}

QByteArray MpvPlayer::equalizerChain(const QList<double> &gains, double headroom) const
{
    // 16 kHz の帯は、間引かれた音（22 kHz など）では作れない。その時だけ細かい刻みへ直してからかける
    QByteArray chain = "@eq:lavfi=[aformat=sample_rates=44100|48000|88200|96000|176400|192000|352800|384000,volume@all="
        + QByteArray::number(headroom, 'f', 1) + "dB";
    const QList<double> &bands = Equalizer::bands();
    for (qsizetype i = 0; i < bands.size(); ++i) {
        chain += ",equalizer@b" + QByteArray::number(i) + "=f=" + QByteArray::number(bands[i]) + ":t=o:w=1:g="
            + QByteArray::number(gains.value(i), 'f', 1);
    }
    return chain + "]";
}

void MpvPlayer::setEqualizer(const QVariantList &wanted, double headroom)
{
    QList<double> gains;
    for (const QVariant &gain : wanted)
        gains << gain.toDouble();
    if (gains.isEmpty())
        headroom = 0;
    if (gains == m_gains && headroom == m_headroom)
        return;
    m_gains = gains;
    m_headroom = headroom;
    m_chainOld = true;
    if (!m_loaded) {
        refreshEqualizer();
        return;
    }
    // 部品を作り直すと、鳴っている音が一瞬飛ぶ。中の値だけを替え、部品は次の曲の頭で作り直す
    if (!m_chained) {
        m_chained = true;
        m_sentGains.fill(0, Equalizer::bands().size());
        m_sentHeadroom = 0;
        command({"af", "set", soundChain(m_sentGains, 0)});
        m_shaping.start(250); // 部品は、次の音が通った時に組み上がる。値を送れるのはその後
    } else if (!m_shaping.isActive()) {
        m_shaping.start(20);
    }
}

// 今の値へ少しずつ近づける。一度に大きく変えると、そこで波形に段が付いて「プチッ」と鳴る
void MpvPlayer::shapeSound()
{
    m_shaping.setInterval(20);
    bool more = false;
    const auto approach = [this, &more](double &sent, double wanted, const QByteArray &name, const QByteArray &part) {
        if (sent == wanted)
            return;
        sent += std::clamp(wanted - sent, -1.0, 1.0);
        more = more || sent != wanted;
        command({"af-command", "eq", name, QByteArray::number(sent, 'f', 1) + (name == "volume" ? "dB" : ""), part});
    };
    if (m_loaded && m_chained) {
        approach(m_sentHeadroom, m_headroom, "volume", "volume@all");
        for (qsizetype i = 0; i < m_sentGains.size(); ++i)
            approach(m_sentGains[i], m_gains.value(i), "gain", "equalizer@b" + QByteArray::number(i));
    }
    if (!more)
        m_shaping.stop();
}

void MpvPlayer::refreshEqualizer()
{
    if (!std::exchange(m_chainOld, false))
        return;
    m_shaping.stop();
    m_chained = !m_gains.isEmpty();
    m_sentGains = m_gains;
    m_sentHeadroom = m_headroom;
    command({"af", "set", soundChain(m_gains, m_headroom)});
}

QVariantList MpvPlayer::audioDevices() const
{
    QVariantList devices;
    mpv_node list;
    if (!m_core || mpv_get_property(m_core->handle(), "audio-device-list", MPV_FORMAT_NODE, &list) < 0)
        return devices;
    QString family;
    for (int i = 0; list.format == MPV_FORMAT_NODE_ARRAY && i < list.u.list->num; ++i) {
        const mpv_node &device = list.u.list->values[i];
        if (device.format != MPV_FORMAT_NODE_MAP)
            continue;
        QString name;
        QString label;
        for (int k = 0; k < device.u.list->num; ++k) {
            const mpv_node &value = device.u.list->values[k];
            if (value.format != MPV_FORMAT_STRING)
                continue;
            const char *key = device.u.list->keys[k];
            if (std::strcmp(key, "name") == 0)
                name = QString::fromUtf8(value.u.string);
            else if (std::strcmp(key, "description") == 0)
                label = QString::fromUtf8(value.u.string);
        }
        if (name.isEmpty() || name == QLatin1String("auto"))
            continue;
        // 同じスピーカーが、音の仕組み（pipewire・alsa など）ごとに並ぶ。libmpv が先に使うものだけにする
        const QString kind = name.section(QLatin1Char('/'), 0, 0);
        if (family.isEmpty())
            family = kind;
        if (kind == family)
            devices << QVariantMap{{QStringLiteral("value"), name}, {QStringLiteral("label"), label.isEmpty() ? name : label}};
    }
    mpv_free_node_contents(&list);
    return devices;
}

void MpvPlayer::setAudioDevice(const QString &name)
{
    const QByteArray wanted = name.toUtf8();
    if (!m_core || wanted == m_audioDevice)
        return;
    m_audioDevice = wanted;
    command({"set", "audio-device", wanted});
    if (m_other) { // 曲を重ねる時の、もう片方
        const char *arguments[] = {"set", "audio-device", wanted.constData(), nullptr};
        mpv_command_async(m_other->handle(), 0, arguments);
    }
}

void MpvPlayer::setExclusive(bool on)
{
    if (!m_core || on == m_exclusive)
        return;
    m_exclusive = on;
    if (on) {
        dropLeaving();
        m_holds = true;
        holdSound(false); // 持つものが決まるまで、みな譲る
    }
    for (const auto &core : {m_core, m_other}) {
        if (!core)
            continue;
        mpv_set_property_string(core->handle(), "audio-exclusive", on ? "yes" : "no");
        // 出口が取れない時に、曲ごと止めてしまわない。鳴っていないことは soundBusy で知らせる
        mpv_set_property_string(core->handle(), "audio-fallback-to-null", on ? "yes" : "no");
    }
    if (!on) {
        m_holds = false;
        holdSound(true);
    }
}

void MpvPlayer::holdSound(bool hold)
{
    if (!m_core || hold == m_holds)
        return;
    m_holds = hold;
    // 出口を null にすると、位置も選んだ音声もそのままで、本物の出口だけを手放す。
    // 次のものがすぐ取れるように、手放し終わるまで待つ（0.1 秒もかからない）
    for (const auto &core : {m_core, m_other}) {
        if (core)
            mpv_set_property_string(core->handle(), "ao", hold ? "" : "null");
    }
    if (hold && m_exclusive) {
        QTimer::singleShot(1500, this, [this] {
            if (!m_exclusive || !m_holds || !m_loaded || m_paused || m_audioTrack == 0)
                return;
            char *now = mpv_get_property_string(m_core->handle(), "current-ao");
            const bool silent = now && std::strcmp(now, "null") == 0;
            mpv_free(now);
            if (silent)
                emit soundBusy();
        });
    }
}

void MpvPlayer::setHardware(bool on)
{
    command({"set", "hwdec", on ? "auto-safe" : "no"});
}

// 読み込んでいる途中でも受け付ける。命令は順番どおりに届くので、読み終わった時に効いている
void MpvPlayer::rest()
{
    if (!m_core || !m_loaded || m_rest != Rest::No || m_file.isEmpty() || m_disc)
        return;
    setFlag("pause", true);
    m_restedAt = exactPosition();
    m_rest = Rest::Resting;
    command({"stop"});
}

void MpvPlayer::changeScreen()
{
    if (!m_core || !m_loaded || m_disc)
        return;
    if (!std::exchange(m_moving, true))
        m_movingPlays = !m_paused;
    rest();
}

void MpvPlayer::wake()
{
    if (m_rest != Rest::Resting || m_moving)
        return;
    m_rest = Rest::Waking;
    const auto track = [](int number) { return number > 0 ? QByteArray::number(number) : QByteArray("no"); };
    // 終わりちょうどから始めると、絵が出ない
    const double start = m_duration > 0 ? std::min(m_restedAt, std::max(0.0, m_duration - 0.2)) : m_restedAt;
    QByteArray options = fileOptions(m_gain, start + m_part.start, m_part.end) + remoteOptions(m_file) + ",aid=" + track(m_audioTrack);
    // 後から足した字幕は、開いた後で足し直してから選ぶ
    if (m_addedSubtitles.isEmpty())
        options += ",sid=" + track(m_subtitle) + ",secondary-sid=" + track(m_secondSubtitle);
    command({"loadfile", nameFor(m_file), "replace", "-1", options});
}

// 起こした後の仕上げ。同じファイルなので、残しておいた値がそのまま合う
void MpvPlayer::rebuilt()
{
    for (const QString &file : std::as_const(m_addedSubtitles))
        command({"sub-add", QFile::encodeName(file), "auto"});
    if (!m_addedSubtitles.isEmpty()) {
        m_tracksDue = int(m_subtitles.size());
        m_tracksWanted = {m_audioTrack, m_subtitle, m_secondSubtitle};
    }
    m_rest = Rest::No;
    applyAhead();
    if (m_moving) {
        const double at = m_restedAt;
        rest();
        m_restedAt = at;
        rendererReady();
        return;
    }
    m_endKept = m_ended && m_wakeTo < 0;
    if (m_wakeTo >= 0)
        seekTo(std::exchange(m_wakeTo, -1));
}

void MpvPlayer::leaveEnd()
{
    if (m_rest == Rest::No && !m_endKept)
        return;
    m_endKept = m_eof = false;
    updateEnded();
}

void MpvPlayer::play()
{
    if (!m_core)
        return;
    if (m_moving) {
        m_movingPlays = true;
        return;
    }
    wake();
    m_pendingPaused = false;
    if (m_lostTries > 0)
        m_relinkPlays = true;
    if (m_ended)
        seekTo(0);
    setFlag("pause", false);
}

void MpvPlayer::pause()
{
    if (!m_core)
        return;
    m_pendingPaused = true;
    m_movingPlays = false;
    m_relinkPlays = false;
    dropLeaving();
    setFlag("pause", true);
}

void MpvPlayer::seekTo(double seconds)
{
    m_sectionTarget = -1;
    if (!m_loaded)
        return;
    leaveEnd();
    if (m_rest != Rest::No) {
        m_wakeTo = std::max(0.0, seconds);
        return;
    }
    double target = std::max(0.0, seconds) + m_part.start;
    if (m_part.end > 0)
        target = std::min(target, m_part.end - 0.05); // 次の曲の所へ出ない
    m_aim = target;
    seek(target, "absolute");
}

void MpvPlayer::seek(double to, const char *how)
{
    ++m_seeks;
    command({"seek", QByteArray::number(to, 'f', 3), how}, kSeek);
}

// 目印（キーフレーム）の並びが特殊な動画では、libmpv が頼んだ所より後ろへ着き、頭へも戻れない。
// 行き過ぎたら、ずっと手前から読んで合わせる。遅くなるので、そのファイルだけにする
void MpvPlayer::checkLanding()
{
    int busy = 0;
    double now = 0;
    if (m_aim < 0 || m_seeks > 0 || m_disc || m_rest != Rest::No)
        return;
    mpv_get_property(m_core->handle(), "seeking", MPV_FORMAT_FLAG, &busy);
    if (busy || mpv_get_property(m_core->handle(), "time-pos", MPV_FORMAT_DOUBLE, &now) < 0)
        return; // まだ続きがある
    const double aim = std::exchange(m_aim, -1);
    if (now < aim + 0.5 || m_landing == Landing::GivenUp)
        return;
    if (m_landing == Landing::Wide) {
        setLanding(Landing::GivenUp); // それでも合わない。始まりが 0 でないものなど
        return;
    }
    setLanding(Landing::Wide);
    m_aim = aim;
    seek(aim, "absolute");
}

void MpvPlayer::setLanding(Landing landing)
{
    if (std::exchange(m_landing, landing) != landing)
        command({"set", "hr-seek-demuxer-offset", landing == Landing::Wide ? "10" : "0"});
}

void MpvPlayer::seekBy(double seconds)
{
    m_sectionTarget = -1;
    leaveEnd();
    if (m_part != Part() || m_rest != Rest::No)
        seekTo(m_position + seconds);
    else if (m_loaded && m_landing == Landing::Wide)
        seekTo((m_aim >= 0 ? m_aim : m_position) + seconds);
    else if (m_loaded) {
        // 戻ったのに後ろへ着いたら分かるように。進む時は、少し先へ着いてよい
        m_aim = seconds < 0 ? std::max(0.0, (m_aim >= 0 ? m_aim : m_position) + seconds) : -1;
        seek(seconds, "relative");
    }
}

// libmpv の「add chapter」は使わない。最後の区切りで次を頼むと、動画が終わってしまう
int MpvPlayer::stepSection(int count)
{
    if (!m_loaded)
        return -1;
    const int index = Sections::step(m_sections, m_sectionTarget >= 0 ? m_sectionTarget : m_position, count);
    goToSection(index);
    return index;
}

void MpvPlayer::goToSection(int index)
{
    if (!m_loaded || index < 0 || index >= m_sections.size())
        return;
    const double start = m_sections[index].start;
    if (m_loopingSection)
        setLoop(start, Sections::end(m_sections, index, m_duration), true);
    seekTo(start);
    m_sectionTarget = start;
}

bool MpvPlayer::loopSection()
{
    if (!m_loaded || m_section < 0 || m_duration <= 0)
        return false;
    setLoop(m_sections[m_section].start, Sections::end(m_sections, m_section, m_duration), true);
    return true;
}

bool MpvPlayer::markLoop()
{
    if (!m_loaded)
        return false;
    if (m_loopStart < 0 || m_loopEnd >= 0) {
        setLoop(m_position, -1, false);
        return true;
    }
    // 終わりを始めより前で決めた時は、入れ替える
    const auto [start, end] = std::minmax({m_loopStart, m_position});
    if (end - start < kShortestLoop)
        return false;
    setLoop(start, end, false);
    if (m_position > start) // 終わりを過ぎた所から始めると繰り返さないので、頭へ戻す
        seekTo(start);
    return true;
}

void MpvPlayer::loopFromHere()
{
    if (m_loaded)
        setLoop(m_position, m_loopEnd - m_position >= kShortestLoop ? m_loopEnd : -1, false);
}

bool MpvPlayer::loopToHere()
{
    const double start = std::max(0.0, m_loopStart);
    if (!m_loaded || m_position - start < kShortestLoop)
        return false;
    setLoop(start, m_position, false);
    seekTo(start);
    return true;
}

void MpvPlayer::stopLoop()
{
    setLoop(-1, -1, false);
}

void MpvPlayer::setLoop(double start, double end, bool section)
{
    if (start == m_loopStart && end == m_loopEnd && section == m_loopingSection)
        return;
    const bool on = start >= 0 && end > start;
    command({"set", "ab-loop-a", on ? QByteArray::number(start, 'f', 3) : "no"});
    command({"set", "ab-loop-b", on ? QByteArray::number(end, 'f', 3) : "no"});
    m_loopStart = start;
    m_loopEnd = end;
    m_loopingSection = section;
    emit loopChanged();
}

void MpvPlayer::readSections(const mpv_node *chapters)
{
    QList<Section> found;
    if (chapters) {
        const mpv_node &list = *chapters;
        for (int i = 0; list.format == MPV_FORMAT_NODE_ARRAY && i < list.u.list->num; ++i) {
            const mpv_node &chapter = list.u.list->values[i];
            if (chapter.format != MPV_FORMAT_NODE_MAP)
                continue;
            Section section;
            for (int k = 0; k < chapter.u.list->num; ++k) {
                const mpv_node &value = chapter.u.list->values[k];
                const char *key = chapter.u.list->keys[k];
                if (value.format == MPV_FORMAT_STRING && std::strcmp(key, "title") == 0)
                    section.title = MediaInfo::text(value.u.string).trimmed();
                else if (value.format == MPV_FORMAT_DOUBLE && std::strcmp(key, "time") == 0)
                    section.start = value.u.double_;
            }
            if (section.title == QLatin1String("(unnamed)")) // 名前が無い時に libmpv が入れる
                section.title.clear();
            found << section;
        }
    }
    m_fileSections = Sections::tidy(found);
    applySections();
}

void MpvPlayer::giveSections(const QVariantList &sections, const QString &origin)
{
    m_givenSections.clear();
    for (const QVariant &row : sections) {
        const QVariantMap values = row.toMap();
        m_givenSections << Section{values.value(QStringLiteral("start")).toDouble(),
                                   values.value(QStringLiteral("title")).toString()};
    }
    m_givenSections = Sections::tidy(m_givenSections);
    m_givenOrigin = origin;
    applySections();
}

void MpvPlayer::applySections()
{
    const bool own = m_givenOrigin == QLatin1String("own");
    const bool file = !own && !m_fileSections.isEmpty();
    const QList<Section> &wanted = file ? m_fileSections : m_givenSections;
    const QString origin = own ? m_givenOrigin : file ? QStringLiteral("file")
        : wanted.isEmpty() ? QString() : m_givenOrigin;
    if (wanted == m_sections && origin == m_sectionOrigin)
        return;
    if (m_loopingSection)
        stopLoop(); // 繰り返していた区切りの長さが変わる
    m_sections = wanted;
    m_sectionOrigin = origin;
    m_sectionRows.clear();
    for (const Section &section : std::as_const(m_sections)) {
        const QString title = section.title.isEmpty() ? tr("区切り %1").arg(m_sectionRows.size() + 1) : section.title;
        m_sectionRows << QVariantMap{{QStringLiteral("start"), section.start}, {QStringLiteral("title"), title},
                                     {QStringLiteral("named"), !section.title.isEmpty()}};
    }
    emit sectionsChanged();
    updateSection();
}

int MpvPlayer::addSection()
{
    if (!m_loaded || m_disc)
        return -1;
    QList<Section> sections = m_sections;
    const int index = Sections::add(sections, m_position);
    if (index >= 0)
        edited(sections);
    if (index >= m_sections.size())
        return -1; // 頭に 1 つだけの区切りは、無いのと同じ
    return index;
}

void MpvPlayer::removeSection(int index)
{
    if (m_disc || index < 0 || index >= m_sections.size())
        return;
    QList<Section> sections = m_sections;
    sections.removeAt(index);
    edited(sections);
}

void MpvPlayer::renameSection(int index, const QString &title)
{
    if (m_disc || index < 0 || index >= m_sections.size() || m_sections[index].title == title.trimmed())
        return;
    QList<Section> sections = m_sections;
    sections[index].title = title.trimmed();
    edited(sections);
}

void MpvPlayer::edited(QList<Section> sections)
{
    m_givenSections = Sections::tidy(std::move(sections));
    m_givenOrigin = QStringLiteral("own");
    applySections();
    QVariantList rows;
    for (const Section &section : std::as_const(m_givenSections))
        rows << QVariantMap{{QStringLiteral("start"), section.start}, {QStringLiteral("title"), section.title}};
    emit sectionsEdited(rows);
}

void MpvPlayer::updateSection()
{
    update(m_section, Sections::at(m_sections, m_position), &MpvPlayer::sectionChanged);
}

void MpvPlayer::setVolume(double volume)
{
    if (!m_core)
        return;
    m_wantedVolume = std::clamp(volume, 0.0, 100.0);
    if (m_leaving)
        fade();
    else
        sendVolume(*m_core, 1);
}

void MpvPlayer::discCommand(const QString &action)
{
    if (m_disc)
        command({"discnav", action.toUtf8()});
}

void MpvPlayer::discPointer(QPointF source, bool click)
{
    if (!m_discMenu || source.x() < 0 || source.y() < 0)
        return;
    command({"discnav", click ? "mouse-click" : "mouse-move",
             QByteArray::number(source.x(), 'f', 6), QByteArray::number(source.y(), 'f', 6)});
}

void MpvPlayer::setLook(double zoom, QPointF panPart, int rotation, bool flipH, bool flipV)
{
    if (zoom <= 0)
        return;
    const auto set = [this](const char *name, const QByteArray &value) {
        if (std::exchange(m_look[name], value) != value) // 同じ値は送らない
            command({"set", name, value});
    };
    set("video-zoom", QByteArray::number(std::log2(zoom), 'f', 6));
    set("video-pan-x", QByteArray::number(panPart.x(), 'f', 6));
    set("video-pan-y", QByteArray::number(panPart.y(), 'f', 6));
    set("video-rotate", QByteArray::number(rotation));
    m_flipH = flipH;
    m_flipV = flipV;
    applyFlip();
}

void MpvPlayer::applyFlip()
{
    // 反転は、動画に書いてある向きへ回すより前の絵にかかる。横倒しで入っている動画では軸が逆になる
    const bool lying = m_fileRotation % 180 != 0;
    // 「vf」の hflip などは使わない。GPU で読んだ絵にはかけられず、黙って外される
    QStringList files;
    if (lying ? m_flipV : m_flipH)
        files << UpscalePlan::file(QStringLiteral("flip_h.glsl"));
    if (lying ? m_flipH : m_flipV)
        files << UpscalePlan::file(QStringLiteral("flip_v.glsl"));
    if (std::exchange(m_flips, files) != files)
        sendShaders();
}

void MpvPlayer::sendShaders()
{
    command({"change-list", "glsl-shaders", "clr", ""});
    for (const QString &file : m_upscaler + m_flips) {
        if (!file.isEmpty())
            command({"change-list", "glsl-shaders", "append", QFile::encodeName(file)});
    }
}

void MpvPlayer::setAspect(const QString &aspect)
{
    command({"set", "video-aspect-override", aspect.isEmpty() ? "no" : aspect.toUtf8()});
}

void MpvPlayer::setSpeed(double speed)
{
    command({"set", "speed", QByteArray::number(std::clamp(speed, 0.1, 4.0), 'f', 3)});
}

void MpvPlayer::stepFrame(int direction)
{
    if (m_loaded)
        command({direction < 0 ? "frame-back-step" : "frame-step"});
}

// 一覧は、変わった知らせに付いて来たものを使う。聞き直すと、動画を開いている間は返事が遅く、画面が止まる
void MpvPlayer::readTracks(const mpv_node *tracks)
{
    m_audioTracks.clear();
    m_subtitles = {QVariantMap{{QStringLiteral("value"), 0}, {QStringLiteral("label"), tr("無し")}}};
    m_audioTrack = m_subtitle = m_secondSubtitle = 0;
    if (!tracks) {
        emit tracksChanged();
        return;
    }
    const mpv_node &list = *tracks;
    for (int i = 0; list.format == MPV_FORMAT_NODE_ARRAY && i < list.u.list->num; ++i) {
        const mpv_node &track = list.u.list->values[i];
        if (track.format != MPV_FORMAT_NODE_MAP)
            continue;
        QVariantMap values;
        for (int k = 0; k < track.u.list->num; ++k) {
            const mpv_node &value = track.u.list->values[k];
            const QString key = QString::fromUtf8(track.u.list->keys[k]);
            if (value.format == MPV_FORMAT_STRING)
                values.insert(key, MediaInfo::text(value.u.string));
            else if (value.format == MPV_FORMAT_INT64)
                values.insert(key, qlonglong(value.u.int64));
            else if (value.format == MPV_FORMAT_FLAG)
                values.insert(key, value.u.flag != 0);
        }
        const auto text = [&](const char *key) { return values.value(QLatin1String(key)).toString(); };
        const int id = values.value(QStringLiteral("id")).toInt();
        const bool selected = values.value(QStringLiteral("selected")).toBool();
        QStringList words;
        for (const QString &word : {text("lang"), text("title")}) {
            if (!word.isEmpty())
                words << word;
        }
        if (words.isEmpty() || values.value(QStringLiteral("forced")).toBool())
            words << (words.isEmpty() ? tr("%1 番").arg(id) : tr("一部だけ"));
        const QVariantMap row{{QStringLiteral("value"), id}, {QStringLiteral("label"), words.join(QStringLiteral("　"))}};
        if (text("type") == QLatin1String("audio")) {
            m_audioTracks << row;
            if (selected)
                m_audioTrack = id;
        } else if (text("type") == QLatin1String("sub")) {
            m_subtitles << row;
            if (selected)
                (values.value(QStringLiteral("main-selection")).toInt() == 1 ? m_secondSubtitle : m_subtitle) = id;
        }
    }
    emit tracksChanged();
}

void MpvPlayer::selectTrack(const QString &what, int number)
{
    const char *property = what == QLatin1String("audio") ? "aid" : what == QLatin1String("second") ? "secondary-sid" : "sid";
    command({"set", property, number > 0 ? QByteArray::number(number) : "no"});
}

bool MpvPlayer::addSubtitle(const QUrl &file)
{
    if (!m_loaded || !file.isLocalFile() || !QFileInfo(file.toLocalFile()).isFile())
        return false;
    command({"sub-add", QFile::encodeName(file.toLocalFile()), "select"});
    if (!m_addedSubtitles.contains(file.toLocalFile()))
        m_addedSubtitles << file.toLocalFile();
    return true;
}

void MpvPlayer::setAudioDelay(double seconds)
{
    command({"set", "audio-delay", QByteArray::number(seconds, 'f', 3)});
}

void MpvPlayer::setSubtitleDelay(double seconds)
{
    command({"set", "sub-delay", QByteArray::number(seconds, 'f', 3)});
}

void MpvPlayer::setSubtitleStyle(double scale, int position)
{
    command({"set", "sub-scale", QByteArray::number(scale, 'f', 2)});
    command({"set", "secondary-sub-scale", QByteArray::number(scale, 'f', 2)});
    command({"set", "sub-pos", QByteArray::number(position)});
}

void MpvPlayer::setSubtitleFont(const QString &family)
{
    command({"set", "sub-font", family.isEmpty() ? "sans-serif" : family.toUtf8()});
}

double MpvPlayer::exactPosition() const
{
    double now = 0;
    if (!m_core || mpv_get_property(m_core->handle(), "time-pos", MPV_FORMAT_DOUBLE, &now) < 0)
        return m_position;
    return std::max(0.0, now - m_part.start);
}

void MpvPlayer::setEnhance(bool on)
{
    m_enhance = on;
    command({"set", "scale", on ? "ewa_lanczos4sharpest" : m_light ? "bilinear" : "lanczos"});
    command({"set", "scale-antiring", on ? "0.8" : "0"}); // 輪郭の外に、にじんだ線が出ないように
}

void MpvPlayer::setUpscaler(const QString &kind, int level)
{
    QStringList files;
    const QStringList names = UpscalePlan::shaders(kind, level);
    for (const QString &name : names)
        files << UpscalePlan::file(name);
    if (files.contains(QString())) {
        qWarning("シェーダーを一時置き場に出せませんでした");
        files.clear(); // 片方だけかけても、正しい絵にならない
    }
    if (files == m_upscaler)
        return;
    m_upscaler = files;
    sendShaders();
    m_dropped = -1;
    m_slowTimes = 0;
    m_watching.start(kWatchTime); // 数え直す
}

// 1 度だけなら、ほかのアプリや読み込みのせいかもしれない。続けて 2 度なら、この機械には重い
void MpvPlayer::watchSpeed()
{
    if (!m_core || !m_loaded || m_paused || m_ended || m_rest != Rest::No) {
        m_dropped = -1;
        m_slowTimes = 0;
        return;
    }
    // 返事は answered へ来る。待つと、忙しい時に画面が止まる
    ask("container-fps", MPV_FORMAT_DOUBLE, kRate);
    ask("frame-drop-count", MPV_FORMAT_INT64, kDrops);
}

void MpvPlayer::countDropped(qint64 dropped)
{
    if (m_paused || m_ended || m_rest != Rest::No)
        return;
    const qint64 before = std::exchange(m_dropped, dropped);
    if (before < 0 || dropped < before)
        return;
    const bool slow = UpscalePlan::tooSlow(dropped - before, m_rate, m_speed, kWatchTime / 1000.0);
    if (slow)
        emit dropping();
    m_slowTimes = slow && !m_upscaler.isEmpty() ? m_slowTimes + 1 : 0;
    if (m_slowTimes < 2)
        return;
    m_slowTimes = 0;
    emit upscalerTooSlow();
}

void MpvPlayer::setDeband(const QString &strength)
{
    const bool strong = strength == QLatin1String("strong");
    // 弱い方は libmpv の最初の値。強い方は、広い段もならすように回数としきい値を上げる
    command({"set", "deband-iterations", strong ? "3" : "1"});
    command({"set", "deband-threshold", strong ? "64" : "48"});
    command({"set", "deband", strong || strength == QLatin1String("soft") ? "yes" : "no"});
}

void MpvPlayer::setToneMapping(const QString &method)
{
    command({"set", "tone-mapping", method.toUtf8()});
}

void MpvPlayer::setKeepPitch(bool keep)
{
    command({"set", "audio-pitch-correction", keep ? "yes" : "no"});
}

void MpvPlayer::setSubtitleEncoding(const QString &encoding)
{
    // 「+」は、UTF-8 に見えてもこの文字コードで読む、の意味
    command({"set", "sub-codepage", encoding.isEmpty() ? "auto" : "+" + encoding.toUtf8()});
    if (m_subtitle > 0)
        command({"sub-reload"});
}

void MpvPlayer::snapshot(const QString &path)
{
    if (!m_loaded || path.isEmpty()) {
        emit snapped(path, false);
        return;
    }
    m_shots << path;
    const QByteArray file = QFile::encodeName(path);
    const char *arguments[] = {"screenshot-to-file", file.constData(), "video", nullptr};
    mpv_command_async(m_core->handle(), kSnapshot, arguments);
}

void MpvPlayer::command(const QList<QByteArray> &arguments, uint64_t mark)
{
    if (!m_core)
        return;
    QList<const char *> raw;
    for (const QByteArray &argument : arguments)
        raw << argument.constData();
    raw << nullptr;
    mpv_command_async(m_core->handle(), mark, raw.data());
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
    if (std::exchange(m_moving, false)) {
        if (m_rest == Rest::Waking) {
            // 起きる途中で移った。前の窓に出そうとしていたので、起きてからもう一度読む
            m_moving = true;
            return;
        }
        if (m_movingPlays)
            play();
        else
            wake();
    }
    if (!m_pending.isEmpty())
        openPath(std::exchange(m_pending, {}), m_pendingPaused, m_pendingGain, m_pendingStart);
}

// GPU の無い所（スマホの Xvfb など）では、Mesa が CPU で OpenGL を描く。libmpv の
// 標準の描き方（lanczos・ガンマを戻してからの縮小・ディザ）は、それだけでコマが落ちる。
// mpv の profile=fast と同じ軽い描き方にする。頼まれて足すもの（輪郭・AI・バンド除去）はそのまま
void MpvPlayer::lightenDrawing()
{
    m_light = true;
    static constexpr const char *options[][2] = {
        {"dscale", "bilinear"},
        {"cscale", "bilinear"},
        {"dither", "no"},
        {"correct-downscaling", "no"},
        {"linear-downscaling", "no"},
        {"sigmoid-upscaling", "no"},
        {"hdr-compute-peak", "no"},
    };
    for (const auto &option : options)
        command({"set", option[0], option[1]});
    setEnhance(m_enhance);
}

void MpvPlayer::rendererFailed(const QString &reason)
{
    setError(tr("映像を描く準備に失敗しました: %1").arg(reason));
}

void MpvPlayer::ask(const char *name, int format, uint64_t what)
{
    mpv_get_property_async(m_core->handle(), m_openRound << 8 | what, name, mpv_format(format));
}

void MpvPlayer::answered(uint64_t mark, const mpv_event_property *value)
{
    if (mark >> 8 != m_openRound)
        return; // もう別のものを開いた
    switch (mark & 0xff) {
    case kSound: // 音の無い動画では "no" になる
        m_hasSound = value && std::strcmp(*static_cast<const char *const *>(value->data), "no") != 0;
        break;
    case kMenu: // ディスクは、メニューで音が無くても音のあるものとして扱う
        emit opened(m_hasSound || value);
        findSubtitles();
        break;
    case kRate:
        m_rate = value ? *static_cast<const double *>(value->data) : 0;
        break;
    case kDrops:
        if (value)
            countDropped(*static_cast<const int64_t *>(value->data));
        break;
    }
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
            if (!std::exchange(m_advancing, false)) {
                // 前のものが最後で止まっていると、keep-open が「再生」を取り消していることがある
                if (m_rest == Rest::No)
                    setFlag("pause", m_pendingPaused);
                break;
            }
            m_queued = false;
            m_part = m_nextPart;
            m_overlapAsked = false;
            refreshEqualizer();
            char *path = mpv_get_property_string(m_core->handle(), "path");
            m_advancedTo = path ? Midi::original(SmbStream::local(QFile::decodeName(path))) : QString();
            m_file = m_advancedTo;
            m_aim = -1;
            setLanding(Landing::Trusted);
            m_gliding.stop();
            m_gain = m_wantedGain = m_nextGain;
            sendLimit(m_gain);
            m_away = Remote::away(m_file);
            update(m_ahead, 0.0, &MpvPlayer::aheadChanged);
            mpv_free(path);
            emit advanced();
            break;
        }
        case MPV_EVENT_FILE_LOADED: {
            if (m_rest != Rest::No) {
                rebuilt();
                break;
            }
            update(m_loaded, true, &MpvPlayer::loadedChanged);
            m_opening = false;
            if (m_gain != m_wantedGain) { // 開いている間に、測り終わった
                // まだ鳴り始めていないので、すぐに合わせる
                sendLimit(m_wantedGain);
                m_gain = m_wantedGain;
            }
            mpv_set_property_async(m_core->handle(), 0, "volume-gain", MPV_FORMAT_DOUBLE, &m_gain);
            if (m_leaving && !m_fadeClock.isValid()) {
                m_fadeClock.start();
                m_fading.start(20);
            }
            // 返事は聞いた順に answered へ来て、そこで opened を出す。ここで待つと、準備が済むまで画面が止まる
            ++m_openRound;
            ask("aid", MPV_FORMAT_STRING, kSound);
            ask("disc-menu-active", MPV_FORMAT_FLAG, kMenu);
            break;
        }
        case MPV_EVENT_END_FILE: {
            const auto *end = static_cast<const mpv_event_end_file *>(event->data);
            // 最後のものは keep-open で止まるので、ここへ来るのは次へ進む時だけ
            if (end->reason == MPV_END_FILE_REASON_EOF) {
                m_advancing = true;
                break;
            }
            if (m_rest != Rest::No && end->reason != MPV_END_FILE_REASON_ERROR)
                {
#ifdef __GLIBC__
                malloc_trim(0); // 手放した分を、システムへ返す
#endif
                break; // 休ませるために止めた
            }
            if (m_lostTries > 0 && m_lostTries < kRelinkTimes) {
                m_rest = Rest::Resting; // まだつながらない。少し待って、もう一度
                m_relinking.start(kRelinkTime);
                break;
            }
            m_lostTries = 0;
            emit waitingChanged();
            m_rest = Rest::No;
            update(m_loaded, false, &MpvPlayer::loadedChanged);
            if (end->reason == MPV_END_FILE_REASON_ERROR) {
                setError(QString::fromUtf8(mpv_error_string(end->error)));
                emit failed(m_error);
            }
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART: // 飛び終わった
            checkLanding();
            m_sectionTarget = -1;
            m_dropped = -1; // 飛んだ直後のコマ落ちは数えない
            m_slowTimes = 0;
            break;
        case MPV_EVENT_PROPERTY_CHANGE:
            onProperty(*static_cast<const mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_GET_PROPERTY_REPLY:
            answered(event->reply_userdata, event->error < 0 ? nullptr : static_cast<const mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_COMMAND_REPLY:
            if (event->reply_userdata == kSeek)
                m_seeks = std::max(0, m_seeks - 1);
            if (event->reply_userdata == kSnapshot && !m_shots.isEmpty())
                emit snapped(m_shots.takeFirst(), event->error >= 0);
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

void MpvPlayer::updateVideoSize()
{
    if (m_rawSize.isEmpty())
        return; // 切り替わる途中。前の大きさのままにする
    const QSizeF size = m_fileRotation % 180 ? m_rawSize.transposed() : m_rawSize;
    update(m_videoSize, size, &MpvPlayer::videoSizeChanged);
}

void MpvPlayer::updateTimes()
{
    const double end = m_part.end > 0 ? std::min(m_part.end, m_fileDuration) : m_fileDuration;
    update(m_duration, std::max(0.0, end - m_part.start), &MpvPlayer::durationChanged);
    update(m_position, std::clamp(m_filePosition - m_part.start, 0.0, std::max(0.0, m_part.end > 0 ? m_duration : 1e9)),
           &MpvPlayer::positionChanged);
    updateSection();
}

// ---- ネットワーク上のもの

QByteArray MpvPlayer::remoteOptions(const QString &path) const
{
    if (!Remote::away(path))
        return {};
    // 確保する長さは、全体の長さが分かってから決める（applyAhead）。それまでは 30 秒分
    const qint64 room = m_aheadMemory > 0 ? qint64(m_aheadMemory) << 20 : std::max(qint64(512) << 20, PictureCache::available() / 4);
    const qint64 most = m_aheadMemory > 0 ? room : std::min(qint64(4) << 30, room);
    return ",cache=yes,cache-secs=30,cache-pause-wait=3,demuxer-max-bytes=" + QByteArray::number(most)
        + ",demuxer-max-back-bytes=" + QByteArray::number(most / 4);
}

void MpvPlayer::setAhead(int percent, int megabytes)
{
    m_aheadPercent = percent;
    m_aheadMemory = megabytes; // 次に開く時から
    applyAhead();
}

void MpvPlayer::applyAhead()
{
    if (!m_core || !m_away || m_fileDuration <= 0)
        return;
    // 短いものでも、少しの途切れは越えられるように
    double seconds = std::max(10.0, m_fileDuration * m_aheadPercent / 100);
    mpv_set_property_async(m_core->handle(), 0, "cache-secs", MPV_FORMAT_DOUBLE, &seconds);
}

// 終わりよりずっと手前で読めなくなったのは、終わったのではなく、切れた
bool MpvPlayer::lostLink()
{
    if (!m_away || !m_eof || m_rest != Rest::No || m_fileDuration <= 0 || m_file.isEmpty())
        return false;
    const double end = m_part.end > 0 ? std::min(m_part.end, m_fileDuration) : m_fileDuration;
    if (m_filePosition > end - std::max(3.0, m_fileDuration * 0.01))
        return false;
    m_restedAt = m_position;
    m_relinkPlays = true;
    m_eof = false;
    ++m_lostTries;
    m_rest = Rest::Resting;
    command({"stop"});
    m_relinking.start(kRelinkTime);
    emit waitingChanged();
    return true;
}

void MpvPlayer::relink()
{
    if (m_rest != Rest::Resting || m_lostTries == 0)
        return;
    ++m_lostTries;
    if (m_relinkPlays)
        setFlag("pause", false);
    wake();
}

void MpvPlayer::reread()
{
    if (!m_core || !m_loaded || !m_away || m_rest != Rest::No || m_file.isEmpty())
        return;
    m_restedAt = exactPosition();
    m_rest = Rest::Resting;
    command({"stop"});
    wake();
}

// 直接読んでいるものは、libmpv が隣の字幕を探せない。同じ名前のものを代わりに探す
void MpvPlayer::findSubtitles()
{
    if (!SmbStream::handles(m_file) || Media::kindOfName(m_file) != MediaKind::Video)
        return;
    auto found = std::make_shared<QStringList>();
    QThread *thread = QThread::create([file = m_file, found] { // 一覧の返事を待つ間、画面を止めない
        const QFileInfo movie(file);
        const QStringList names = movie.dir().entryList(QDir::Files, QDir::Name);
        for (const QString &name : names) {
            if (Media::isSubtitle(name) && (name.section(u'.', 0, -2) + u'.').startsWith(movie.completeBaseName() + u'.', Qt::CaseInsensitive))
                *found << movie.dir().filePath(name);
        }
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, found, file = m_file] {
        if (file != m_file || !m_loaded || m_rest != Rest::No)
            return;
        for (const QString &one : std::as_const(*found)) {
            if (m_addedSubtitles.contains(one))
                continue;
            command({"sub-add", QFile::encodeName(one), one == found->first() ? "select" : "auto"});
            m_addedSubtitles << one;
        }
    });
    thread->start();
}

void MpvPlayer::updateEnded()
{
    if (lostLink())
        return;
    // 次へ進む瞬間にも一度立つことがある。それは終わりではない。
    // 次のものを渡すのが間に合わなかった時は、最後で止まる（keep-open）ので見分けられる
    update(m_ended, m_endKept || (m_eof && (!m_queued || m_paused)), &MpvPlayer::endedChanged);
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
    } else if (m_rest != Rest::No) {
        return;
    } else if (is("eof-reached")) {
        m_eof = flag();
        updateEnded();
    } else if (is("time-pos")) {
        m_filePosition = number();
        if (m_lostTries > 0 && m_filePosition - m_part.start > m_restedAt + 1) {
            m_lostTries = 0; // 続きが流れている
            emit waitingChanged();
        }
        updateTimes();
        checkOverlap();
    } else if (is("duration")) {
        m_fileDuration = number();
        applyAhead();
        updateTimes();
    } else if (is("volume")) {
        if (present && !m_leaving)
            update(m_volume, number(), &MpvPlayer::volumeChanged);
    } else if (is("disc-menu-active")) {
        // ディスクを開いている間だけ値がある
        update(m_disc, present, &MpvPlayer::discChanged);
        update(m_discMenu, flag(), &MpvPlayer::discMenuChanged);
    } else if (is("video-params/dw")) {
        m_rawSize.setWidth(integer());
        updateVideoSize();
    } else if (is("video-params/dh")) {
        m_rawSize.setHeight(integer());
        updateVideoSize();
    } else if (is("video-dec-params/rotate")) {
        m_fileRotation = integer();
        updateVideoSize();
        applyFlip();
    } else if (is("track-list")) {
        readTracks(present ? static_cast<const mpv_node *>(property.data) : nullptr);
        if (m_tracksDue > 0 && m_subtitles.size() >= m_tracksDue) {
            m_tracksDue = 0;
            selectTrack(QStringLiteral("audio"), m_tracksWanted[0]);
            selectTrack(QStringLiteral("subtitle"), m_tracksWanted[1]);
            selectTrack(QStringLiteral("second"), m_tracksWanted[2]);
        }
    } else if (is("chapter-list")) {
        readSections(present ? static_cast<const mpv_node *>(property.data) : nullptr);
    } else if (is("demuxer-cache-time")) {
        // 細かく動くので、見て分かる分だけ知らせる
        const double to = m_away && present ? std::max(0.0, number() - m_part.start) : 0;
        if (std::abs(to - m_ahead) > std::max(0.2, m_duration / 1000) || to == 0)
            update(m_ahead, to, &MpvPlayer::aheadChanged);
    } else if (is("paused-for-cache")) {
        update(m_waiting, m_away && flag(), &MpvPlayer::waitingChanged);
    } else if (is("cache-buffering-state")) {
        update(m_waitingPercent, integer(), &MpvPlayer::waitingChanged);
    } else if (is("audio-delay")) {
        update(m_audioDelay, number(), &MpvPlayer::delaysChanged);
    } else if (is("sub-delay")) {
        update(m_subtitleDelay, number(), &MpvPlayer::delaysChanged);
    } else if (is("speed")) {
        if (present)
            update(m_speed, number(), &MpvPlayer::speedChanged);
    } else if (is("hwdec-current")) {
        const QString value = present
            ? QString::fromUtf8(*static_cast<const char *const *>(property.data))
            : QString();
        update(m_decoder, value, &MpvPlayer::decoderChanged);
    }
}
