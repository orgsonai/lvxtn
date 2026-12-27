#include "TabCarrier.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QDrag>
#include <QFile>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QTemporaryFile>

#include <functional>

namespace {

const QString kSlip = QStringLiteral("/lvxtn-slip.");

// 中身を、読まれた時に作る
class TabData : public QMimeData
{
public:
    explicit TabData(std::function<QByteArray()> make)
        : m_make(std::move(make))
    {
    }
    QStringList formats() const override { return {TabCarrier::kind()}; }
    bool hasFormat(const QString &type) const override { return type == TabCarrier::kind(); }

protected:
    QVariant retrieveData(const QString &type, QMetaType) const override
    {
        return type == TabCarrier::kind() ? QVariant(m_make()) : QVariant();
    }

private:
    std::function<QByteArray()> m_make;
};

QPixmap label(const QString &title, const QVariantMap &look)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(std::max(8, look.value(QStringLiteral("size")).toInt()));
    const QFontMetrics metrics(font);
    const QString text = metrics.elidedText(title, Qt::ElideRight, 220);
    const QSize size(metrics.horizontalAdvance(text) + 24, metrics.height() + 14);
    const qreal ratio = qGuiApp->devicePixelRatio();
    QPixmap picture(size * ratio);
    picture.setDevicePixelRatio(ratio);
    picture.fill(look.value(QStringLiteral("ground")).value<QColor>());
    QPainter painter(&picture);
    painter.setFont(font);
    painter.setPen(look.value(QStringLiteral("line")).value<QColor>());
    painter.drawRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1));
    painter.setPen(look.value(QStringLiteral("ink")).value<QColor>());
    painter.drawText(QRect({}, size), Qt::AlignCenter, text);
    return picture;
}

} // namespace

bool TabCarrier::carry(const QString &title, const QVariantMap &look)
{
    auto *drag = new QDrag(this); // 終わると、自分で片付く
    drag->setMimeData(new TabData([this] {
        emit wanted();
        return m_packed.toUtf8();
    }));
    const QPixmap picture = label(title, look);
    drag->setPixmap(picture);
    drag->setHotSpot({-12, -12});
    return drag->exec(Qt::MoveAction) != Qt::IgnoreAction;
}

QString TabCarrier::issue()
{
    QTemporaryFile file(QDir::tempPath() + kSlip + QStringLiteral("XXXXXX"));
    file.setAutoRemove(false);
    return file.open() ? file.fileName() : QString();
}

bool TabCarrier::pending(const QString &slip)
{
    return QFile::exists(slip);
}

bool TabCarrier::claim(const QString &slip)
{
    // 名前はほかのアプリからも届きうる。札のほかは消さない
    if (QDir::cleanPath(slip) != slip || !slip.startsWith(QDir::tempPath() + kSlip) || slip.indexOf(QLatin1Char('/'), QDir::tempPath().size() + 1) >= 0)
        return false;
    return QFile::remove(slip);
}

bool TabCarrier::launch(const QString &packed)
{
    // 曲の並びが長いと、起動の引数には入りきらない
    QTemporaryFile file;
    file.setAutoRemove(false);
    if (!file.open() || file.write(packed.toUtf8()) < 0)
        return false;
    file.close();
    if (QProcess::startDetached(QCoreApplication::applicationFilePath(), {QStringLiteral("--tab"), file.fileName()}))
        return true;
    file.remove();
    return false;
}

QString TabCarrier::take(const QString &file)
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        return {};
    const QString packed = QString::fromUtf8(in.readAll());
    in.close();
    in.remove();
    return packed;
}
