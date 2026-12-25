#include "Enhancer.h"

#include "Book.h"
#include "PictureCache.h"
#include "ReadAhead.h"
#include "Spread.h"
#include "Wire.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QProcess>

#include <algorithm>
#include <cmath>
#include <csignal>
#include <unistd.h>
#include <utility>

namespace {

constexpr qint64 kMostPixels = 4'000'000; // これより大きい画像は、1 枚に何秒もかかる

QString modelFolder()
{
    const QString installed = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/lvxtn/models");
    if (QFileInfo(installed).isDir())
        return installed;
    return QStringLiteral(LVXTN_MODELS); // 組み立てた場所から、そのまま動かしている
}

QSize sizeOf(const QString &path)
{
    if (Spread::split(path).size() == 1 && Book::of(path).isEmpty()) {
        QImageReader reader(path);
        reader.setDecideFormatFromContent(true);
        if (reader.supportsAnimation() && reader.imageCount() != 1)
            return {}; // 動く画像は、そのまま出す
    }
    return PictureCache::sizeOf(path);
}

} // namespace

Enhancer::Enhancer(const QString &program, const QString &models, QObject *parent)
    : QObject(parent)
    , m_program(program)
    , m_models(models)
{
    // QProcess は作ったスレッドでしか使えないので、いつも同じ 1 本で動かす
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(-1);
    m_pool.setThreadPriority(QThread::LowPriority);
}

Enhancer::~Enhancer()
{
    stop();
}

Enhancer &Enhancer::shared()
{
    static Enhancer enhancer(QCoreApplication::applicationDirPath() + QStringLiteral("/lvxtn-enhance"), modelFolder());
    return enhancer;
}

bool Enhancer::installed() const
{
    return QFileInfo(m_program).isExecutable() && QFileInfo(m_models).isDir();
}

QSize Enhancer::target(QSize picture, const Settings &settings)
{
    if (picture.isEmpty() || settings.room.isEmpty() || qint64(picture.width()) * picture.height() > kMostPixels)
        return {};
    const double fit = std::min(double(settings.room.width()) / picture.width(), double(settings.room.height()) / picture.height());
    if (fit <= 1.01)
        return {}; // 元の絵で足りている
    const double most = settings.drawing ? Wire::drawingScale : Wire::photoScale;
    const double scale = std::min(fit, most);
    return QSize(int(std::lround(picture.width() * scale)), int(std::lround(picture.height() * scale)));
}

QString Enhancer::ready(const QString &path) const
{
    const QMutexLocker lock(&m_lock);
    const auto it = m_entries.constFind(PictureCache::key(path));
    return it == m_entries.cend() ? QString() : QStringLiteral("image://better/%1").arg(it->number);
}

QImage Enhancer::image(int number) const
{
    const QMutexLocker lock(&m_lock);
    for (const Entry &entry : m_entries) {
        if (entry.number == number)
            return entry.image;
    }
    return {};
}

void Enhancer::around(const QStringList &files, int current, int direction, const Settings &settings)
{
    if (m_stopped || m_dead || current < 0 || current >= files.size() || settings.room.isEmpty() || !installed()) {
        clear();
        return;
    }
    const int behind = (settings.ahead * 2 + 4) / 5;
    const int reach = std::max(settings.ahead, behind);
    const qsizetype first = std::max(0, current - reach);
    const QStringList near = files.mid(first, current - first + reach + 1);
    // 今の画像も目印に入れる。同じ並びの中で、めくっただけの時と見分けるため
    const QStringList asked = QStringList{PictureCache::key(files[current])} + near;
    int round = 0;
    {
        const QMutexLocker lock(&m_lock);
        if (asked == m_asked && settings == m_settings && direction == m_direction)
            return;
        const bool changed = settings.drawing != m_settings.drawing || settings.clean != m_settings.clean
            || settings.room != m_settings.room;
        if (changed)
            m_entries.clear(); // 前の決め方で作ったもの
        m_asked = asked;
        m_settings = settings;
        m_direction = direction;
        round = ++m_round;
    }
    m_used = true;
    m_pool.clear();
    m_pool.start([this, near, now = int(current - first), direction, settings, round] {
        plan(near, now, direction, settings, round);
    });
}

void Enhancer::plan(const QStringList &near, int current, int direction, const Settings &settings, int round)
{
    QList<qint64> sizes;
    for (const QString &path : near) {
        const QSize size = target(sizeOf(path), settings);
        sizes << qint64(std::max(0, size.width())) * std::max(0, size.height()) * 4;
    }
    const ReadAhead::Settings range{ReadAhead::Scope::Both, settings.ahead, (settings.ahead * 2 + 4) / 5, settings.memory};
    const ReadAhead::Plan plan = ReadAhead::plan(current, direction, sizes, {}, range);
    QStringList wanted;
    for (int i : plan.wanted)
        wanted << PictureCache::key(near[i]);
    const QMutexLocker lock(&m_lock);
    if (round != m_round)
        return; // もう次へめくっている
    m_entries.removeIf([&](const auto &entry) { return !wanted.contains(entry.key()); });
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        if (!m_entries.contains(wanted[i]))
            m_pool.start([this, path = near[plan.wanted[i]], id = wanted[i], settings, round] { make(path, id, settings, round); });
    }
}

void Enhancer::make(const QString &path, const QString &id, const Settings &settings, int round)
{
    if (round != m_round || m_stopped || m_dead)
        return;
    const QImage picture = PictureCache::shared().get(path);
    const QSize size = target(picture.size(), settings);
    if (size.isEmpty())
        return;
    QImage better = enlarge(picture, settings);
    if (better.isNull())
        return;
    if (better.size() != size)
        better = better.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (picture.hasAlphaChannel()) {
        // 透けている所は AI に渡せないので、普通に大きくして重ねる
        better = better.convertToFormat(QImage::Format_RGBA8888);
        QImage clear = picture.convertToFormat(QImage::Format_Alpha8);
        clear.reinterpretAsFormat(QImage::Format_Grayscale8); // 大きさを変える時に、黒い絵として扱われないように
        better.setAlphaChannel(clear.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        better = better.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
    } else {
        better = better.convertToFormat(QImage::Format_RGBX8888);
    }
    {
        const QMutexLocker lock(&m_lock);
        // 作っている間にめくられていても、同じ決め方なら使えるかもしれない。要らなければ次の plan が捨てる
        if (m_stopped || m_asked.isEmpty() || settings.drawing != m_settings.drawing || settings.clean != m_settings.clean
            || settings.room != m_settings.room)
            return;
        m_entries.insert(id, {++m_number, path, better});
    }
    emit made(path);
}

QImage Enhancer::enlarge(const QImage &picture, const Settings &settings)
{
    // 色と透け具合を分けてから、1 点 3 バイトにする
    const QImage plain = picture.hasAlphaChannel() ? picture.convertToFormat(QImage::Format_RGBA8888) : picture;
    const QImage rgb = plain.convertToFormat(QImage::Format_RGB888);
    Wire::Ask ask;
    ask.drawing = settings.drawing ? 1 : 0;
    ask.clean = std::clamp(settings.clean, 0, 2);
    ask.width = rgb.width();
    ask.height = rgb.height();
    const qsizetype line = qsizetype(rgb.width()) * 3; // QImage の行の後ろにあるすき間は送らない
    QByteArray message(reinterpret_cast<const char *>(&ask), sizeof ask);
    message.reserve(message.size() + line * rgb.height());
    for (int y = 0; y < rgb.height(); ++y)
        message.append(reinterpret_cast<const char *>(rgb.constScanLine(y)), line);

    if (!startProcess())
        return {};
    const auto lost = [this] {
        if (m_stopped)
            return QImage();
        m_process->waitForFinished(300); // 自分で終わったのなら、終わり方が分かるまで待つ
        const bool noGpu = m_process->state() == QProcess::NotRunning && m_process->exitStatus() == QProcess::NormalExit
            && m_process->exitCode() == Wire::noGpu;
        m_process->kill();
        m_process->waitForFinished(1000);
        m_pid = 0;
        delete std::exchange(m_process, nullptr);
        if (noGpu)
            giveUp(tr("この機械では、画像の AI を使えません（Vulkan で動く GPU が見つかりません）。"));
        else if (++m_crashes >= 3)
            giveUp(tr("画像の AI が続けて止まったので、使うのをやめました。元の画像はそのまま見られます。"));
        return QImage();
    };
    const auto receive = [this](qint64 size) {
        while (m_process->bytesAvailable() < size) {
            // 初めの 1 枚は、GPU の準備に時間がかかる
            if (!m_process->waitForReadyRead(60000))
                return false;
        }
        return true;
    };
    m_process->write(message);
    while (m_process->bytesToWrite() > 0) {
        if (!m_process->waitForBytesWritten(60000))
            return lost();
    }
    Wire::Answer answer;
    if (!receive(sizeof answer) || m_process->read(reinterpret_cast<char *>(&answer), sizeof answer) != sizeof answer
        || answer.mark != Wire::magic)
        return lost();
    const int scale = settings.drawing ? Wire::drawingScale : Wire::photoScale;
    if (!answer.ok) {
        // 1 枚だけのことかもしれないが、続くなら待たせるだけになる
        if (++m_crashes >= 3)
            giveUp(tr("画像の AI がうまく動かないので、使うのをやめました。元の画像はそのまま見られます。"));
        return {};
    }
    if (answer.width != rgb.width() * scale || answer.height != rgb.height() * scale)
        return lost();
    const qint64 size = qint64(answer.width) * answer.height * 3;
    if (!receive(size))
        return lost();
    auto *pixels = new QByteArray(m_process->read(size));
    if (pixels->size() != size) {
        delete pixels;
        return lost();
    }
    m_crashes = 0;
    // 200 MB 近くになることがあるので、写しを作らずにそのまま絵として使う
    return QImage(reinterpret_cast<const uchar *>(pixels->constData()), answer.width, answer.height,
                  qsizetype(answer.width) * 3, QImage::Format_RGB888,
                  [](void *held) { delete static_cast<QByteArray *>(held); }, pixels);
}

bool Enhancer::startProcess()
{
    if (m_process && m_process->state() == QProcess::Running)
        return true;
    delete std::exchange(m_process, nullptr);
    m_process = new QProcess;
    m_process->setChildProcessModifier([] { [[maybe_unused]] const int result = ::nice(5); });
    m_process->setStandardErrorFile(QProcess::nullDevice());
    m_process->start(m_program, {m_models});
    if (!m_process->waitForStarted(5000)) {
        giveUp(tr("画像の AI を始められませんでした。"));
        return false;
    }
    m_pid = m_process->processId();
    return true;
}

void Enhancer::giveUp(const QString &reason)
{
    if (!m_dead.exchange(true) && !m_stopped)
        emit failed(reason);
}

void Enhancer::clear()
{
    m_pool.clear();
    const QMutexLocker lock(&m_lock);
    ++m_round;
    m_asked.clear();
    m_entries.clear();
}

void Enhancer::stop()
{
    if (m_stopped.exchange(true))
        return;
    clear();
    if (!m_used)
        return;
    if (const qint64 pid = m_pid)
        ::kill(pid_t(pid), SIGKILL); // 待っている所を、すぐに返す
    m_pool.start([this] {
        if (m_process) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
        m_pid = 0;
        delete std::exchange(m_process, nullptr);
    });
    m_pool.waitForDone();
}
