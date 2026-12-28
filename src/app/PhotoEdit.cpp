#include "PhotoEdit.h"

#include "ColorState.h"
#include "ColorTone.h"
#include "CubeLut.h"

#include <QColorSpace>
#include <QFont>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainter>
#include <QPainterPath>
#include <QRgba64>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace {

constexpr double least = 0.01; // 切り抜きは、これより小さくしない

double longer(QSizeF size) { return std::max(size.width(), size.height()); }

QFont fontFor(double pixels)
{
    QFont font; // アプリの書体
    font.setPixelSize(std::max(1, int(std::lround(pixels))));
    font.setBold(true);
    return font;
}

// 画面のシェーダー（color.frag・lut.frag）と同じ計算
void tone(QImage &image, const QVariantMap &values)
{
    if (values.isEmpty())
        return;
    ColorState state;
    state.setValues(values);
    if (state.plain())
        return;
    const QMatrix4x4 m = state.matrix();
    const float power = float(state.power());
    const QVector4D tones = state.tones();
    const bool spreads = tones.x() != 0 || tones.y() != 0;
    const bool enriches = tones.z() != 0;
    const CubeLut lut = state.lut().isEmpty() ? CubeLut() : CubeLut::load(state.lut());
    std::array<float, 4096> curve;
    for (size_t i = 0; i < curve.size(); ++i)
        curve[i] = std::pow(float(i) / float(curve.size() - 1), power);
    const auto convert = [&](float &r, float &g, float &b) {
        const auto bend = [&](float v) { return curve[size_t(std::clamp(v, 0.f, 1.f) * float(curve.size() - 1) + 0.5f)]; };
        if (spreads)
            ColorTone::spread(r, g, b, tones);
        float x = bend(m(0, 0) * r + m(0, 1) * g + m(0, 2) * b + m(0, 3));
        float y = bend(m(1, 0) * r + m(1, 1) * g + m(1, 2) * b + m(1, 3));
        float z = bend(m(2, 0) * r + m(2, 1) * g + m(2, 2) * b + m(2, 3));
        if (enriches)
            ColorTone::enrich(x, y, z, tones);
        const QVector3D out = lut.valid() ? lut.at({x, y, z}) : QVector3D(x, y, z);
        r = std::clamp(out.x(), 0.f, 1.f);
        g = std::clamp(out.y(), 0.f, 1.f);
        b = std::clamp(out.z(), 0.f, 1.f);
    };
    const bool deep = image.depth() > 32;
    for (int row = 0; row < image.height(); ++row) {
        if (deep) {
            auto *line = reinterpret_cast<QRgba64 *>(image.scanLine(row));
            for (int x = 0; x < image.width(); ++x) {
                const QRgba64 p = line[x].unpremultiplied();
                float r = p.red() / 65535.f, g = p.green() / 65535.f, b = p.blue() / 65535.f;
                convert(r, g, b);
                line[x] = qRgba64(quint16(r * 65535 + 0.5f), quint16(g * 65535 + 0.5f), quint16(b * 65535 + 0.5f), p.alpha())
                              .premultiplied();
            }
        } else {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(row));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb p = qUnpremultiply(line[x]);
                float r = float(qRed(p)) / 255, g = float(qGreen(p)) / 255, b = float(qBlue(p)) / 255;
                convert(r, g, b);
                line[x] = qPremultiply(qRgba(int(r * 255 + 0.5f), int(g * 255 + 0.5f), int(b * 255 + 0.5f), qAlpha(p)));
            }
        }
    }
}

QPointF turned(QPointF p, int right)
{
    return right > 0 ? QPointF(1 - p.y(), p.x()) : QPointF(p.y(), 1 - p.x());
}

QRectF between(QPointF a, QPointF b)
{
    return QRectF(a, b).normalized();
}

QRect pixels(const QRectF &part, QSize size)
{
    const int left = std::clamp(int(std::lround(part.left() * size.width())), 0, size.width() - 1);
    const int top = std::clamp(int(std::lround(part.top() * size.height())), 0, size.height() - 1);
    const int right = std::clamp(int(std::lround(part.right() * size.width())), left + 1, size.width());
    const int bottom = std::clamp(int(std::lround(part.bottom() * size.height())), top + 1, size.height());
    return QRect(left, top, right - left, bottom - top);
}

QJsonArray json(QPointF p) { return {p.x(), p.y()}; }

QPointF point(const QJsonValue &v)
{
    return {v.toArray().at(0).toDouble(), v.toArray().at(1).toDouble()};
}

} // namespace

void PhotoEdit::turn(int right)
{
    turns = (turns + (right > 0 ? 1 : 3)) % 4;
    std::swap(flipH, flipV); // 回してから反転する決まりなので
    crop = between(turned(crop.topLeft(), right), turned(crop.bottomRight(), right));
    for (Mark &mark : marks) {
        mark.a = turned(mark.a, right);
        mark.b = turned(mark.b, right);
    }
}

void PhotoEdit::flip(bool horizontal)
{
    (horizontal ? flipH : flipV) ^= true;
    tilt = -tilt;
    const auto other = [horizontal](QPointF p) { return horizontal ? QPointF(1 - p.x(), p.y()) : QPointF(p.x(), 1 - p.y()); };
    crop = between(other(crop.topLeft()), other(crop.bottomRight()));
    for (Mark &mark : marks) {
        mark.a = other(mark.a);
        mark.b = other(mark.b);
    }
}

bool PhotoEdit::onlyTurned() const
{
    PhotoEdit rest = *this;
    rest.turns = 0;
    rest.flipH = rest.flipV = false;
    return rest.empty() && !empty();
}

QSize PhotoEdit::frame(QSize source) const
{
    return turns % 2 ? source.transposed() : source;
}

QSize PhotoEdit::output(QSize source) const
{
    if (source.isEmpty())
        return {};
    const QSize size = pixels(crop, frame(source)).size();
    if (longSide <= 0)
        return size;
    return size.scaled(longSide, longSide, Qt::KeepAspectRatio).expandedTo({1, 1});
}

QImage PhotoEdit::base(const QImage &source) const
{
    QImage image = source;
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
    image = image.convertToFormat(image.depth() > 32 ? QImage::Format_RGBA64_Premultiplied : QImage::Format_ARGB32_Premultiplied);
    if (turns)
        image = image.transformed(QTransform().rotate(90 * turns));
    if (flipH || flipV)
        image = image.transformed(QTransform().scale(flipH ? -1 : 1, flipV ? -1 : 1));
    if (tilt != 0) {
        QImage straight(image.size(), image.format());
        straight.fill(Qt::transparent);
        const double angle = tilt * M_PI / 180;
        const double c = std::abs(std::cos(angle)), s = std::abs(std::sin(angle));
        const double w = image.width(), h = image.height();
        const double cover = std::max((w * c + h * s) / w, (w * s + h * c) / h); // 角に空きができない大きさ
        QPainter painter(&straight);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.translate(w / 2, h / 2);
        painter.rotate(tilt);
        painter.scale(cover, cover);
        painter.drawImage(QPointF(-w / 2, -h / 2), image);
        painter.end();
        image = straight;
    }
    tone(image, color);
    return image;
}

void PhotoEdit::draw(QImage &frame) const
{
    const QSizeF size = frame.size();
    const double unit = longer(size);
    const auto place = [&](QPointF p) { return QPointF(p.x() * size.width(), p.y() * size.height()); };
    // 隠すものを先に。線や文字は、その上に描く
    for (const Mark &mark : marks) {
        if (!mark.area())
            continue;
        const QRect rect = pixels(between(mark.a, mark.b) & QRectF(0, 0, 1, 1), frame.size());
        const double cell = std::max(2.0, mark.size * unit);
        const QSize cells(std::max(1, int(std::ceil(rect.width() / cell))), std::max(1, int(std::ceil(rect.height() / cell))));
        const QImage small = frame.copy(rect).scaled(cells, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage hidden = small.scaled(rect.size(), Qt::IgnoreAspectRatio,
                                           mark.kind == Mark::Blur ? Qt::SmoothTransformation : Qt::FastTransformation);
        QPainter painter(&frame);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(rect.topLeft(), hidden);
    }
    QPainter painter(&frame);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    for (const Mark &mark : marks) {
        if (mark.area())
            continue;
        if (mark.kind == Mark::Text) {
            painter.setPen(mark.color);
            painter.setFont(fontFor(mark.size * unit));
            const QRectF rect = bounds(mark, size);
            painter.drawText(QRectF(place(rect.topLeft()), place(rect.bottomRight())), Qt::AlignCenter | Qt::TextDontClip, mark.text);
            continue;
        }
        const double width = std::max(1.0, mark.size * unit);
        QLineF line(place(mark.a), place(mark.b));
        painter.setPen(QPen(mark.color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (mark.kind == Mark::Arrow && line.length() > 0) {
            const double head = std::min(width * 5, line.length());
            const QPointF along = (line.p2() - line.p1()) / line.length();
            const QPointF side(-along.y(), along.x());
            const QPointF back = line.p2() - along * head;
            painter.setBrush(mark.color);
            painter.setPen(Qt::NoPen);
            painter.drawPolygon(QPolygonF{line.p2(), back + side * head * 0.45, back - side * head * 0.45});
            painter.setPen(QPen(mark.color, width, Qt::SolidLine, Qt::RoundCap));
            line.setP2(back); // 先がとがって見えるように、線は根元まで
        }
        painter.drawLine(line);
    }
}

QImage PhotoEdit::render(const QImage &source) const
{
    if (source.isNull())
        return {};
    QImage image = base(source);
    draw(image);
    if (const QRect part = pixels(crop, image.size()); part != image.rect())
        image = image.copy(part);
    if (const QSize wanted = output(source.size()); wanted != image.size())
        image = image.scaled(wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    image.setColorSpace(QColorSpace::SRgb);
    return image;
}

QRectF PhotoEdit::bounds(const Mark &mark, QSizeF frame)
{
    if (mark.kind != Mark::Text || frame.isEmpty())
        return between(mark.a, mark.b);
    const QRectF size = QFontMetricsF(fontFor(mark.size * longer(frame))).boundingRect(QRectF(0, 0, 1e5, 1e5), Qt::AlignLeft, mark.text);
    const QSizeF part(size.width() / frame.width(), size.height() / frame.height());
    return QRectF(mark.a - QPointF(part.width(), part.height()) / 2, part);
}

int PhotoEdit::markAt(QPointF point, QSizeF frame, double reach) const
{
    const auto place = [&](QPointF p) { return QPointF(p.x() * frame.width(), p.y() * frame.height()); };
    const QPointF p = place(point);
    for (const bool area : {false, true}) { // 描く順の逆に探す
        for (qsizetype i = marks.size() - 1; i >= 0; --i) {
            const Mark &mark = marks[i];
            if (mark.area() != area)
                continue;
            if (area || mark.kind == Mark::Text) {
                const QRectF box = bounds(mark, frame);
                if (QRectF(place(box.topLeft()), place(box.bottomRight())).adjusted(-reach, -reach, reach, reach).contains(p))
                    return int(i);
                continue;
            }
            const QPointF a = place(mark.a), d = place(mark.b) - a;
            const double length = QPointF::dotProduct(d, d);
            const double t = length > 0 ? std::clamp(QPointF::dotProduct(p - a, d) / length, 0.0, 1.0) : 0;
            if (QLineF(p, a + d * t).length() <= reach + mark.size * longer(frame) / 2)
                return int(i);
        }
    }
    return -1;
}

QJsonObject PhotoEdit::toJson() const
{
    static const char *const kinds[] = {"line", "arrow", "text", "blur", "mosaic"};
    QJsonObject o;
    if (turns)
        o.insert(QStringLiteral("turns"), turns);
    if (flipH)
        o.insert(QStringLiteral("flipH"), true);
    if (flipV)
        o.insert(QStringLiteral("flipV"), true);
    if (tilt != 0)
        o.insert(QStringLiteral("tilt"), tilt);
    if (!color.isEmpty())
        o.insert(QStringLiteral("color"), QJsonObject::fromVariantMap(color));
    if (crop != QRectF(0, 0, 1, 1))
        o.insert(QStringLiteral("crop"), QJsonArray{crop.x(), crop.y(), crop.width(), crop.height()});
    if (longSide > 0)
        o.insert(QStringLiteral("longSide"), longSide);
    QJsonArray list;
    for (const Mark &mark : marks) {
        QJsonObject m{{QStringLiteral("kind"), QLatin1String(kinds[mark.kind])}, {QStringLiteral("a"), json(mark.a)},
                      {QStringLiteral("b"), json(mark.b)}, {QStringLiteral("size"), mark.size}};
        if (!mark.area())
            m.insert(QStringLiteral("color"), mark.color.name(QColor::HexArgb));
        if (mark.kind == Mark::Text)
            m.insert(QStringLiteral("text"), mark.text);
        list << m;
    }
    if (!list.isEmpty())
        o.insert(QStringLiteral("marks"), list);
    return o;
}

PhotoEdit PhotoEdit::fromJson(const QJsonObject &o)
{
    PhotoEdit e;
    e.turns = std::clamp(o.value(QStringLiteral("turns")).toInt(), 0, 3);
    e.flipH = o.value(QStringLiteral("flipH")).toBool();
    e.flipV = o.value(QStringLiteral("flipV")).toBool();
    e.tilt = std::clamp(o.value(QStringLiteral("tilt")).toDouble(), -45.0, 45.0);
    e.color = o.value(QStringLiteral("color")).toObject().toVariantMap();
    e.longSide = std::clamp(o.value(QStringLiteral("longSide")).toInt(), 0, 30000);
    if (const QJsonArray c = o.value(QStringLiteral("crop")).toArray(); c.size() == 4) {
        const QRectF crop = QRectF(c[0].toDouble(), c[1].toDouble(), c[2].toDouble(), c[3].toDouble()) & QRectF(0, 0, 1, 1);
        if (crop.width() >= least / 2 && crop.height() >= least / 2)
            e.crop = crop;
    }
    const QStringList kinds{QStringLiteral("line"), QStringLiteral("arrow"), QStringLiteral("text"), QStringLiteral("blur"),
                            QStringLiteral("mosaic")};
    for (const QJsonValue &v : o.value(QStringLiteral("marks")).toArray()) {
        const QJsonObject m = v.toObject();
        const qsizetype kind = kinds.indexOf(m.value(QStringLiteral("kind")).toString());
        if (kind < 0)
            continue;
        Mark mark;
        mark.kind = Mark::Kind(kind);
        mark.a = point(m.value(QStringLiteral("a")));
        mark.b = point(m.value(QStringLiteral("b")));
        mark.size = std::clamp(m.value(QStringLiteral("size")).toDouble(), 0.0005, 1.0);
        mark.color = QColor(m.value(QStringLiteral("color")).toString(QStringLiteral("#ffff0000")));
        mark.text = m.value(QStringLiteral("text")).toString();
        e.marks << mark;
    }
    return e;
}

int PhotoEdit::handleAt(const QRectF &crop, QPointF p, QSizeF reach)
{
    if (!crop.adjusted(-reach.width(), -reach.height(), reach.width(), reach.height()).contains(p))
        return New;
    int handle = Inside;
    // 枠が小さい時は、近い方だけ
    const double left = std::abs(p.x() - crop.left()), right = std::abs(p.x() - crop.right());
    const double top = std::abs(p.y() - crop.top()), bottom = std::abs(p.y() - crop.bottom());
    if (std::min(left, right) <= reach.width())
        handle |= left < right ? Left : Right;
    if (std::min(top, bottom) <= reach.height())
        handle |= top < bottom ? Top : Bottom;
    return handle;
}

QRectF PhotoEdit::dragCrop(const QRectF &start, int handle, QPointF from, QPointF to, double ratio)
{
    const QPointF by = to - from;
    if (handle == Inside) {
        return QRectF(QPointF(std::clamp(start.x() + by.x(), 0.0, 1 - start.width()),
                              std::clamp(start.y() + by.y(), 0.0, 1 - start.height())),
                      start.size());
    }
    const bool wide = handle == New || (handle & (Left | Right));
    const bool tall = handle == New || (handle & (Top | Bottom));
    // 動かない角と、引いている角
    QPointF fixed = handle == New ? from : QPointF(handle & Left ? start.right() : start.left(), handle & Top ? start.bottom() : start.top());
    QPointF end = handle == New ? to : QPointF((handle & Left ? start.left() : start.right()) + (wide ? by.x() : 0),
                                               (handle & Top ? start.top() : start.bottom()) + (tall ? by.y() : 0));
    const auto inside = [](QPointF p) { return QPointF(std::clamp(p.x(), 0.0, 1.0), std::clamp(p.y(), 0.0, 1.0)); };
    fixed = inside(fixed);
    end = inside(end);
    // 引っ張る向き。行き過ぎたら裏返る
    const double sx = end.x() != fixed.x() ? (end.x() > fixed.x() ? 1 : -1) : (fixed.x() < 0.5 ? 1 : -1);
    const double sy = end.y() != fixed.y() ? (end.y() > fixed.y() ? 1 : -1) : (fixed.y() < 0.5 ? 1 : -1);
    const double roomX = sx > 0 ? 1 - fixed.x() : fixed.x();
    const double roomY = sy > 0 ? 1 - fixed.y() : fixed.y();
    double w = std::max(least, std::abs(end.x() - fixed.x()));
    double h = std::max(least, std::abs(end.y() - fixed.y()));
    if (ratio > 0 && wide && tall) {
        w = std::max(w, h * ratio);
        w = std::min({w, roomX, roomY * ratio});
        h = w / ratio;
    } else if (ratio > 0) {
        // 1 つの辺を引く時は、もう片方を真ん中から広げる
        const QPointF middle = start.center();
        const double roomW = wide ? roomX : 2 * std::min(middle.x(), 1 - middle.x());
        const double roomH = tall ? roomY : 2 * std::min(middle.y(), 1 - middle.y());
        w = std::min({wide ? w : h * ratio, roomW, roomH * ratio});
        h = w / ratio;
        if (wide)
            return QRectF(sx > 0 ? fixed.x() : fixed.x() - w, middle.y() - h / 2, w, h);
        return QRectF(middle.x() - w / 2, sy > 0 ? fixed.y() : fixed.y() - h, w, h);
    } else {
        w = std::min(w, std::max(roomX, least));
        h = std::min(h, std::max(roomY, least));
    }
    QRectF made(sx > 0 ? fixed.x() : fixed.x() - w, sy > 0 ? fixed.y() : fixed.y() - h, w, h);
    made.moveLeft(std::clamp(made.left(), 0.0, 1 - made.width())); // 端ぎりぎりで始めた時
    made.moveTop(std::clamp(made.top(), 0.0, 1 - made.height()));
    return made;
}

QRectF PhotoEdit::fitRatio(const QRectF &crop, double ratio)
{
    if (ratio <= 0)
        return crop;
    double w = std::min(crop.width(), crop.height() * ratio);
    w = std::max(w, 1e-6);
    const QSizeF size(w, w / ratio);
    return QRectF(crop.center() - QPointF(size.width(), size.height()) / 2, size);
}
