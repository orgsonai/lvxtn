#include "PhotoEditor.h"

#include "Exif.h"

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonDocument>
#include <QPainter>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace {

constexpr int kPreview = 2560;  // 画面で見る絵の長い辺
constexpr int kUndo = 200;
constexpr int kRecords = 1000;
constexpr double kReach = 10;   // 枠や線をつかめる近さ（画面の px）

const QStringList kKinds{QStringLiteral("line"), QStringLiteral("arrow"), QStringLiteral("text"), QStringLiteral("blur"),
                         QStringLiteral("mosaic")};

double sizeFor(PhotoEdit::Mark::Kind kind, int level)
{
    static constexpr double line[] = {0.003, 0.006, 0.012};
    static constexpr double text[] = {0.025, 0.045, 0.08};
    static constexpr double hide[] = {0.012, 0.022, 0.04};
    const int i = std::clamp(level, 0, 2);
    return kind == PhotoEdit::Mark::Text ? text[i]
        : kind == PhotoEdit::Mark::Blur || kind == PhotoEdit::Mark::Mosaic ? hide[i] : line[i];
}

double stamp(const QFileInfo &file)
{
    return double(file.lastModified().toMSecsSinceEpoch());
}

QImage load(const QString &path, QString *error)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const QImage image = reader.read();
    if (image.isNull() && error)
        *error = reader.errorString();
    return image;
}

QByteArray readAll(const QString &path)
{
    QFile in(path);
    return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray();
}

QByteArray encode(QImage image, const QString &format, int quality)
{
    if (format == QLatin1String("jpeg") && image.hasAlphaChannel()) {
        QImage flat(image.size(), QImage::Format_RGB32);
        flat.fill(Qt::white); // JPEG は透けを持てない
        flat.setColorSpace(image.colorSpace());
        QPainter(&flat).drawImage(0, 0, image);
        image = flat;
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, format.toLatin1());
    if (format != QLatin1String("png"))
        writer.setQuality(quality);
    writer.setOptimizedWrite(true);
    return writer.write(image) ? bytes : QByteArray();
}

QString suffixOf(const QString &format)
{
    return format == QLatin1String("jpeg") ? QStringLiteral("jpg") : format;
}

} // namespace

PhotoEditor::PhotoEditor(const QString &folder, QObject *parent)
    : QObject(parent)
    , m_folder(folder)
{
    m_book = QJsonDocument::fromJson(readAll(m_folder + QStringLiteral("/edits.json"))).object();
    m_later.setSingleShot(true);
    m_later.setInterval(1000);
    connect(&m_later, &QTimer::timeout, this, &PhotoEditor::write);
    connect(&m_tint, &ColorState::changed, this, [this] {
        if (m_applying || !ready())
            return;
        remember("color");
        m_edit.color = m_tint.values();
        keep();
        emit changed();
    });
}

PhotoEditor::~PhotoEditor()
{
    if (m_later.isActive())
        write();
}

void PhotoEditor::open(const QString &path, int rotation, bool flipH, bool flipV, const QVariantMap &color)
{
    close();
    const QFileInfo file(path);
    m_path = file.absoluteFilePath();
    const int number = ++m_number;

    PhotoEdit edit;
    // 画面の見せ方は「反転してから回す」。ここは「回してから反転する」なので、横倒しの時は入れ替わる
    edit.turns = (rotation / 90 % 4 + 4) % 4;
    edit.flipH = edit.turns % 2 ? flipV : flipH;
    edit.flipV = edit.turns % 2 ? flipH : flipV;
    edit.color = color;
    const QJsonObject record = m_book.value(m_path).toObject();
    // 前の編集の後に、ほかのアプリで書き換えられていたら使わない
    if (record.value(QStringLiteral("stamp")).toDouble() == stamp(file)
        && record.value(QStringLiteral("bytes")).toDouble() == double(file.size())) {
        edit = PhotoEdit::fromJson(record.value(QStringLiteral("edit")).toObject());
        const QString original = record.value(QStringLiteral("original")).toString();
        if (!original.isEmpty() && QFileInfo::exists(original))
            m_original = original;
        else if (!original.isEmpty())
            edit = {}; // 控えが無くなった。今の画像にもう 1 度当てると、二重にかかる
    }
    emit opened();

    const QString source = m_original.isEmpty() ? m_path : m_original;
    QThreadPool::globalInstance()->start([self = QPointer(this), source, number, edit] {
        QString error;
        const QImage image = load(source, &error);
        const QSize size = image.size();
        const QImage small = std::max(size.width(), size.height()) > kPreview
            ? image.scaled(kPreview, kPreview, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
        QMetaObject::invokeMethod(qApp, [self, small, size, error, number, edit] {
            if (!self || self->m_number != number)
                return;
            if (small.isNull()) {
                self->close();
                emit self->failed(tr("この画像は編集できません。%1").arg(error));
                return;
            }
            self->m_size = size;
            self->m_small = small;
            self->apply(edit);
            emit self->opened();
        });
    });
}

void PhotoEditor::close()
{
    if (m_later.isActive())
        write();
    ++m_number;
    m_path.clear();
    m_original.clear();
    m_size = {};
    m_small = m_base = m_preview = {};
    m_undo.clear();
    m_redo.clear();
    m_key.clear();
    m_picked = -1;
    m_drag = Nothing;
    m_ratio.clear();
    apply({});
    emit opened();
}

void PhotoEditor::apply(const PhotoEdit &edit)
{
    m_edit = edit;
    if (m_picked >= m_edit.marks.size())
        m_picked = -1;
    m_applying = true;
    m_tint.setValues(m_edit.color);
    m_applying = false;
    emit changed();
}

void PhotoEditor::remember(const char *key)
{
    const QByteArray now(key);
    const bool same = !now.isEmpty() && now == m_key && m_since.isValid() && m_since.elapsed() < 1000;
    m_key = now;
    m_since.start();
    if (same)
        return;
    m_undo << m_edit;
    if (m_undo.size() > kUndo)
        m_undo.removeFirst();
    m_redo.clear();
}

void PhotoEditor::undo()
{
    if (m_undo.isEmpty())
        return;
    m_redo << m_edit;
    m_key.clear();
    apply(m_undo.takeLast());
    keep();
}

void PhotoEditor::redo()
{
    if (m_redo.isEmpty())
        return;
    m_undo << m_edit;
    m_key.clear();
    apply(m_redo.takeLast());
    keep();
}

void PhotoEditor::reset()
{
    if (!ready() || m_edit.empty())
        return;
    remember("");
    m_picked = -1;
    apply({});
    keep();
}

void PhotoEditor::turn(int right)
{
    if (!ready())
        return;
    remember("");
    m_edit.turn(right);
    if (const QStringList parts = m_ratio.split(QLatin1Char(':')); parts.size() == 2)
        m_ratio = parts[1] + QLatin1Char(':') + parts[0];
    keep();
    emit changed();
}

void PhotoEditor::flip(bool horizontal)
{
    if (!ready())
        return;
    remember("");
    m_edit.flip(horizontal);
    keep();
    emit changed();
}

void PhotoEditor::setTilt(double degrees)
{
    const double next = std::round(std::clamp(degrees, -45.0, 45.0) * 10) / 10;
    if (!ready() || next == m_edit.tilt)
        return;
    remember("tilt");
    m_edit.tilt = next;
    keep();
    emit changed();
}

void PhotoEditor::setLongSide(int pixels)
{
    const int next = std::clamp(pixels, 0, 30000);
    if (!ready() || next == m_edit.longSide)
        return;
    remember("size");
    m_edit.longSide = next;
    keep();
    emit changed();
}

void PhotoEditor::setTool(const QString &tool)
{
    if (tool == m_tool)
        return;
    m_tool = tool;
    m_picked = -1;
    emit toolChanged();
    emit changed();
}

double PhotoEditor::ratioValue() const
{
    const QSizeF frame = m_edit.frame(m_size);
    if (m_ratio.isEmpty() || frame.isEmpty())
        return 0;
    if (m_ratio == QLatin1String("same"))
        return 1;
    const QStringList parts = m_ratio.split(QLatin1Char(':'));
    const double w = parts.value(0).toDouble(), h = parts.value(1).toDouble();
    return w > 0 && h > 0 ? w / h * frame.height() / frame.width() : 0;
}

void PhotoEditor::setRatio(const QString &ratio)
{
    if (ratio == m_ratio)
        return;
    m_ratio = ratio;
    if (const QRectF next = PhotoEdit::fitRatio(m_edit.crop, ratioValue()); ready() && next != m_edit.crop) {
        remember("");
        m_edit.crop = next;
        keep();
    }
    emit changed();
}

void PhotoEditor::clearCrop()
{
    m_ratio.clear();
    if (ready() && m_edit.crop != QRectF(0, 0, 1, 1)) {
        remember("");
        m_edit.crop = QRectF(0, 0, 1, 1);
        keep();
    }
    emit changed();
}

// ---- 置いたもの

PhotoEdit::Mark *PhotoEditor::pickedMark()
{
    return m_picked >= 0 && m_picked < m_edit.marks.size() ? &m_edit.marks[m_picked] : nullptr;
}

const PhotoEdit::Mark *PhotoEditor::pickedMark() const
{
    return m_picked >= 0 && m_picked < m_edit.marks.size() ? &m_edit.marks.at(m_picked) : nullptr;
}

PhotoEdit::Mark::Kind PhotoEditor::kindNow() const
{
    if (const auto *mark = pickedMark())
        return mark->kind;
    return PhotoEdit::Mark::Kind(std::max<qsizetype>(0, kKinds.indexOf(m_tool)));
}

QString PhotoEditor::pickedKind() const
{
    const auto *mark = pickedMark();
    return mark ? kKinds.at(mark->kind) : QString();
}

QColor PhotoEditor::pen() const
{
    const auto *mark = pickedMark();
    return mark && !mark->area() ? mark->color : m_pen;
}

void PhotoEditor::setPen(const QColor &color)
{
    m_pen = color;
    if (auto *mark = pickedMark(); mark && !mark->area() && mark->color != color) {
        remember("pen");
        mark = pickedMark();
        mark->color = color;
        keep();
    }
    emit changed();
}

int PhotoEditor::level() const
{
    if (const auto *mark = pickedMark()) {
        int best = 0;
        for (int i = 1; i < 3; ++i) {
            if (std::abs(sizeFor(mark->kind, i) - mark->size) < std::abs(sizeFor(mark->kind, best) - mark->size))
                best = i;
        }
        return best;
    }
    return m_level;
}

void PhotoEditor::setLevel(int level)
{
    m_level = std::clamp(level, 0, 2);
    if (const auto *mark = pickedMark(); mark && mark->size != sizeFor(mark->kind, m_level)) {
        remember("level");
        pickedMark()->size = sizeFor(kindNow(), m_level);
        keep();
    }
    emit changed();
}

QString PhotoEditor::text() const
{
    const auto *mark = pickedMark();
    return mark ? mark->text : QString();
}

void PhotoEditor::setText(const QString &text)
{
    const auto *mark = pickedMark();
    if (!mark || mark->kind != PhotoEdit::Mark::Text || mark->text == text)
        return;
    remember("text");
    pickedMark()->text = text;
    keep();
    emit changed();
}

void PhotoEditor::removePicked()
{
    if (!pickedMark())
        return;
    remember("");
    m_edit.marks.removeAt(m_picked);
    m_picked = -1;
    keep();
    emit changed();
}

void PhotoEditor::unpick()
{
    m_picked = -1;
    emit changed();
}

QRectF PhotoEditor::pickedBounds() const
{
    const auto *mark = pickedMark();
    return mark ? PhotoEdit::bounds(*mark, m_edit.frame(m_size)) : QRectF();
}

// ---- 絵の上でのマウス

void PhotoEditor::press(QPointF point, QSizeF shown)
{
    m_drag = Nothing;
    m_moved = false;
    if (!ready() || shown.isEmpty())
        return;
    m_from = point;
    m_shown = shown;
    const QSizeF reach(kReach / shown.width(), kReach / shown.height());
    if (m_tool == QLatin1String("crop")) {
        m_drag = Crop;
        m_startRect = m_edit.crop;
        m_handle = PhotoEdit::handleAt(m_edit.crop, point, reach);
        if (m_handle == PhotoEdit::Inside && m_edit.crop.width() > 0.999 && m_edit.crop.height() > 0.999)
            m_handle = PhotoEdit::New; // 全体のままでは動かせないので、新しく囲む
        return;
    }
    const int found = m_edit.markAt(point, shown, kReach * 0.6);
    if (found >= 0) {
        m_picked = found;
        m_startMark = m_edit.marks[found];
        m_drag = Move;
        const auto near = [&](QPointF p) {
            return std::abs(p.x() - point.x()) <= reach.width() && std::abs(p.y() - point.y()) <= reach.height();
        };
        if (m_startMark.area()) {
            m_startRect = PhotoEdit::bounds(m_startMark, shown);
            m_handle = PhotoEdit::handleAt(m_startRect, point, reach);
            if (m_handle != PhotoEdit::Inside && m_handle != PhotoEdit::New)
                m_drag = Resize;
        } else if (m_startMark.kind != PhotoEdit::Mark::Text) {
            m_drag = near(m_startMark.b) ? EndB : near(m_startMark.a) ? EndA : Move;
        }
        emit changed();
        return;
    }
    m_picked = -1;
    PhotoEdit::Mark mark;
    mark.kind = kindNow();
    mark.a = mark.b = point;
    mark.color = m_pen;
    mark.size = sizeFor(mark.kind, m_level);
    m_startMark = mark;
    m_drag = Draw;
    if (mark.kind == PhotoEdit::Mark::Text) {
        remember("");
        mark.text = tr("文字");
        m_edit.marks << mark;
        m_picked = int(m_edit.marks.size()) - 1;
        m_startMark = mark;
        m_drag = Move;
        m_moved = true; // 置いて、そのまま動かした分は 1 回にまとめる
        keep();
        emit changed(); // 書く欄が出てから、そこへ移る
        emit textPlaced();
        return;
    }
    emit changed();
}

void PhotoEditor::drag(QPointF point)
{
    if (m_drag == Nothing)
        return;
    const QPointF by = point - m_from;
    if (!m_moved) {
        if (std::hypot(by.x() * m_shown.width(), by.y() * m_shown.height()) < 3)
            return; // 押しただけで、少し揺れた
        remember("");
        m_moved = true;
        if (m_drag == Draw) {
            m_edit.marks << m_startMark;
            m_picked = int(m_edit.marks.size()) - 1;
        }
    }
    const auto inside = [](QPointF p) { return QPointF(std::clamp(p.x(), 0.0, 1.0), std::clamp(p.y(), 0.0, 1.0)); };
    if (m_drag == Crop) {
        m_edit.crop = PhotoEdit::dragCrop(m_startRect, m_handle, m_from, point, ratioValue());
    } else if (auto *mark = pickedMark()) {
        if (m_drag == Draw || m_drag == EndB) {
            mark->b = inside(point);
        } else if (m_drag == EndA) {
            mark->a = inside(point);
        } else if (m_drag == Resize) {
            const QRectF next = PhotoEdit::dragCrop(m_startRect, m_handle, m_from, point, 0);
            mark->a = next.topLeft();
            mark->b = next.bottomRight();
        } else {
            // 真ん中が絵の外へ出ない所まで
            const QPointF middle = (m_startMark.a + m_startMark.b) / 2;
            const QPointF moved = inside(middle + by) - middle;
            mark->a = m_startMark.a + moved;
            mark->b = m_startMark.b + moved;
        }
    }
    emit changed();
}

void PhotoEditor::release()
{
    if (m_drag != Nothing && m_moved)
        keep();
    m_drag = Nothing;
}

Qt::CursorShape PhotoEditor::cursorAt(QPointF point, QSizeF shown) const
{
    if (!ready() || shown.isEmpty())
        return Qt::ArrowCursor;
    const QSizeF reach(kReach / shown.width(), kReach / shown.height());
    const auto forHandle = [](int handle) {
        switch (handle) {
        case PhotoEdit::Left:
        case PhotoEdit::Right:
            return Qt::SizeHorCursor;
        case PhotoEdit::Top:
        case PhotoEdit::Bottom:
            return Qt::SizeVerCursor;
        case PhotoEdit::Left | PhotoEdit::Top:
        case PhotoEdit::Right | PhotoEdit::Bottom:
            return Qt::SizeFDiagCursor;
        case PhotoEdit::Right | PhotoEdit::Top:
        case PhotoEdit::Left | PhotoEdit::Bottom:
            return Qt::SizeBDiagCursor;
        case PhotoEdit::Inside:
            return Qt::SizeAllCursor;
        default:
            return Qt::CrossCursor;
        }
    };
    if (m_tool == QLatin1String("crop")) {
        const int handle = PhotoEdit::handleAt(m_edit.crop, point, reach);
        const bool whole = m_edit.crop.width() > 0.999 && m_edit.crop.height() > 0.999;
        return forHandle(handle == PhotoEdit::Inside && whole ? int(PhotoEdit::New) : handle);
    }
    const int found = m_edit.markAt(point, shown, kReach * 0.6);
    if (found < 0)
        return m_tool == QLatin1String("text") ? Qt::IBeamCursor : Qt::CrossCursor;
    const PhotoEdit::Mark &mark = m_edit.marks[found];
    return mark.area() ? forHandle(PhotoEdit::handleAt(PhotoEdit::bounds(mark, shown), point, reach) % PhotoEdit::New)
                       : Qt::SizeAllCursor;
}

QImage PhotoEditor::preview() const
{
    if (m_small.isNull())
        return {};
    PhotoEdit wanted = m_edit;
    wanted.marks.clear();
    wanted.crop = QRectF(0, 0, 1, 1);
    wanted.longSide = 0;
    if (m_base.isNull() || !(wanted == m_baseOf)) {
        m_base = wanted.base(m_small);
        m_baseOf = wanted;
        m_preview = {};
    }
    wanted.marks = m_edit.marks;
    if (m_preview.isNull() || !(wanted == m_previewOf)) {
        m_preview = m_base;
        wanted.draw(m_preview);
        m_previewOf = wanted;
    }
    return m_preview;
}

// ---- 記録と保存

void PhotoEditor::keep()
{
    if (m_path.isEmpty())
        return;
    if (m_edit.empty() && m_original.isEmpty()) {
        m_book.remove(m_path);
    } else {
        const QFileInfo file(m_path);
        QJsonObject record{{QStringLiteral("edit"), m_edit.toJson()}, {QStringLiteral("stamp"), stamp(file)},
                           {QStringLiteral("bytes"), double(file.size())},
                           {QStringLiteral("when"), double(QDateTime::currentMSecsSinceEpoch())}};
        if (!m_original.isEmpty())
            record.insert(QStringLiteral("original"), m_original);
        m_book.insert(m_path, record);
    }
    m_later.start();
}

void PhotoEditor::write()
{
    m_later.stop();
    // 増えすぎたら古いものから。控えのあるものは、元に戻せなくなるので消さない
    while (m_book.size() > kRecords) {
        QString oldest;
        double when = 0;
        for (auto it = m_book.begin(); it != m_book.end(); ++it) {
            const QJsonObject record = it.value().toObject();
            const double at = record.value(QStringLiteral("when")).toDouble();
            if (!record.contains(QStringLiteral("original")) && (oldest.isEmpty() || at < when)) {
                oldest = it.key();
                when = at;
            }
        }
        if (oldest.isEmpty())
            break;
        m_book.remove(oldest);
    }
    QDir().mkpath(m_folder);
    QSaveFile out(m_folder + QStringLiteral("/edits.json"));
    if (out.open(QIODevice::WriteOnly)) {
        out.write(QJsonDocument(m_book).toJson(QJsonDocument::Compact));
        out.commit();
    }
}

QVariantList PhotoEditor::formats() const
{
    QVariantList list{QVariantMap{{QStringLiteral("value"), QString()}, {QStringLiteral("label"), tr("元と同じ")}}};
    const QList<QByteArray> able = QImageWriter::supportedImageFormats();
    for (const auto &[id, label] : {std::pair("jpeg", "JPEG"), std::pair("png", "PNG"), std::pair("webp", "WebP"), std::pair("avif", "AVIF")}) {
        if (able.contains(id))
            list << QVariantMap{{QStringLiteral("value"), QLatin1String(id)}, {QStringLiteral("label"), QLatin1String(label)}};
    }
    return list;
}

QVariantMap PhotoEditor::saveOptions() const
{
    QVariantMap map{{QStringLiteral("format"), QString()}, {QStringLiteral("quality"), 92}, {QStringLiteral("keep"), QStringLiteral("all")}};
    map.insert(QSettings().value(QStringLiteral("photo")).toMap());
    return map;
}

QString PhotoEditor::formatFor(const QVariantMap &options) const
{
    QString format = options.value(QStringLiteral("format")).toString();
    if (format.isEmpty())
        format = QString::fromLatin1(QImageReader::imageFormat(m_original.isEmpty() ? m_path : m_original));
    if (format == QLatin1String("jpg"))
        format = QStringLiteral("jpeg");
    static const QStringList known{QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"), QStringLiteral("avif"),
                                   QStringLiteral("bmp"), QStringLiteral("tiff")};
    // 書けない形式（GIF や RAW など）は、画質の落ちない PNG にする
    return known.contains(format) && QImageWriter::supportedImageFormats().contains(format.toLatin1()) ? format : QStringLiteral("png");
}

bool PhotoEditor::canOverwrite() const
{
    if (!ready() || !QFileInfo(m_path).isWritable())
        return false;
    QByteArray format = QImageReader::imageFormat(m_path);
    if (format == "jpg")
        format = "jpeg";
    QImageReader reader(m_path);
    return formatFor({}).toLatin1() == format && !(reader.supportsAnimation() && reader.imageCount() > 1);
}

QUrl PhotoEditor::suggested(const QVariantMap &options) const
{
    if (m_path.isEmpty())
        return {};
    const QFileInfo file(m_path);
    QDir dir = file.dir();
    if (!QFileInfo(dir.absolutePath()).isWritable()) {
        dir = QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/lvxtn"));
        dir.mkpath(QStringLiteral("."));
    }
    const QString suffix = suffixOf(formatFor(options));
    const QString base = tr("%1 編集").arg(file.completeBaseName());
    QString path = dir.absoluteFilePath(base + QLatin1Char('.') + suffix);
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = dir.absoluteFilePath(QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(suffix));
    return QUrl::fromLocalFile(path);
}

void PhotoEditor::save(const QVariantMap &options, const QUrl &place)
{
    const QString target = (place.isEmpty() ? suggested(options) : place).toLocalFile();
    // 元の画像を選んだ時は、控えを取る方の道へ
    const bool same = QFileInfo(target).canonicalFilePath() == QFileInfo(m_path).canonicalFilePath() && QFileInfo::exists(target);
    if (same)
        overwrite(options);
    else
        start(options, target, false);
}

void PhotoEditor::overwrite(const QVariantMap &options)
{
    if (!canOverwrite()) {
        emit failed(tr("この画像には上書きできません。別名で保存してください。"));
        return;
    }
    QVariantMap own = options;
    own.insert(QStringLiteral("format"), QString()); // 名前と中身の形式がずれないように
    start(own, m_path, true);
}

void PhotoEditor::start(const QVariantMap &options, const QString &target, bool replace)
{
    if (!ready() || m_saving || target.isEmpty())
        return;
    if (!replace)
        QSettings().setValue(QStringLiteral("photo"), options);
    const QString keepWord = options.value(QStringLiteral("keep")).toString();
    const auto exif = keepWord == QLatin1String("none") ? Exif::Keep::None
        : keepWord == QLatin1String("noPlace") ? Exif::Keep::NoPlace : Exif::Keep::All;
    const int quality = std::clamp(options.value(QStringLiteral("quality"), 92).toInt(), 1, 100);
    // 選んだ場所の拡張子が、形式より優先
    QString format = formatFor(options);
    if (!replace) {
        const QString suffix = QFileInfo(target).suffix().toLower();
        for (const char *known : {"png", "webp", "avif"}) {
            if (suffix == QLatin1String(known))
                format = suffix;
        }
        if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg"))
            format = QStringLiteral("jpeg");
    }
    const QString source = m_original.isEmpty() ? m_path : m_original;
    QString original = m_original;
    if (replace && original.isEmpty()) {
        const QByteArray name = QCryptographicHash::hash((m_path + QString::number(stamp(QFileInfo(m_path)))).toUtf8(),
                                                         QCryptographicHash::Sha256).toHex().left(16);
        original = m_folder + QStringLiteral("/originals/") + QString::fromLatin1(name) + QLatin1Char('-') + QFileInfo(m_path).fileName();
    }
    m_saving = true;
    emit savingChanged();

    QThreadPool::globalInstance()->start([self = QPointer(this), edit = m_edit, path = m_path, source, target, original, format,
                                          quality, exif, replace] {
        Saved result{target, original, {}, replace};
        const QByteArray file = readAll(source);
        QByteArray out;
        if (format == QLatin1String("jpeg") && (edit.onlyTurned() || edit.empty()))
            out = Exif::turnJpeg(file, edit.turns, edit.flipH, edit.flipV, exif); // 絵には触らない
        if (out.isEmpty()) {
            const QImage image = edit.render(load(source, &result.error));
            if (!image.isNull())
                out = Exif::insert(encode(image, format, quality), Exif::forNewPicture(Exif::read(file), exif, image.size()));
        }
        if (out.isEmpty() && result.error.isEmpty())
            result.error = tr("この形式では書けませんでした。");
        if (!out.isEmpty() && replace && source == path) {
            QDir().mkpath(QFileInfo(original).absolutePath());
            // 控えが取れなければ、上書きもしない
            QSaveFile copy(original);
            if (!copy.open(QIODevice::WriteOnly) || copy.write(file) != file.size() || !copy.commit())
                result.error = tr("元の画像の控えを取れないため、上書きしませんでした。");
        }
        if (result.error.isEmpty()) {
            QSaveFile save(target);
            if (!save.open(QIODevice::WriteOnly) || save.write(out) != out.size() || !save.commit())
                result.error = save.errorString();
        }
        QMetaObject::invokeMethod(qApp, [self, result, path] {
            if (!self)
                return;
            self->m_saving = false;
            emit self->savingChanged();
            if (!result.error.isEmpty()) {
                emit self->failed(tr("保存できませんでした。%1").arg(result.error));
                return;
            }
            if (result.replaced) {
                // 保存の間に別の画像へ移っていても、控えの場所は必ず記録する
                if (self->m_path == path) {
                    self->m_original = result.original;
                    self->keep();
                    emit self->opened();
                } else {
                    QJsonObject record = self->m_book.value(path).toObject();
                    const QFileInfo now(path);
                    record.insert(QStringLiteral("original"), result.original);
                    record.insert(QStringLiteral("stamp"), stamp(now));
                    record.insert(QStringLiteral("bytes"), double(now.size()));
                    self->m_book.insert(path, record);
                }
                self->write();
            }
            emit self->saved(result.path, result.replaced);
        });
    });
}

void PhotoEditor::restoreOriginal()
{
    if (m_original.isEmpty() || m_saving)
        return;
    const QByteArray file = readAll(m_original);
    QSaveFile out(m_path);
    if (file.isEmpty() || !out.open(QIODevice::WriteOnly) || out.write(file) != file.size() || !out.commit()) {
        emit failed(tr("元の画像に戻せませんでした。%1").arg(out.errorString()));
        return;
    }
    // 控えは残す。編集の記録は消えるが、取り消しで戻せる
    m_original.clear();
    if (!m_edit.empty()) {
        remember("");
        m_picked = -1;
        apply({});
    }
    keep();
    write();
    emit opened();
    emit saved(m_path, true);
}
