#include "ThumbProvider.h"

#include "Book.h"
#include "Thumbnailer.h"

#include <QQuickTextureFactory>
#include <QUrl>

#include <atomic>
#include <functional>
#include <memory>
#include <utility>

namespace {

struct Job {
    std::atomic_bool cancelled = false;
};

class Response : public QQuickImageResponse
{
public:
    using Make = std::function<QImage(const std::atomic_bool &)>;

    Response(Make make, QThreadPool *pool)
        : m_job(std::make_shared<Job>())
    {
        pool->start([this, make = std::move(make), job = m_job] {
            if (!job->cancelled)
                m_image = make(job->cancelled);
            emit finished(); // Qt は、これが来るまでこの返事を消さない
        });
    }
    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    QString errorString() const override { return m_image.isNull() ? QStringLiteral("絵を作れません") : QString(); }
    void cancel() override { m_job->cancelled = true; } // 一覧の外へ流れたか、別の所を指した

private:
    std::shared_ptr<Job> m_job;
    QImage m_image;
};

} // namespace

ThumbProvider::ThumbProvider()
{
    m_pool.setMaxThreadCount(2);
    m_awayPool.setMaxThreadCount(1);
}

ThumbProvider::~ThumbProvider()
{
    Thumbnailer::quit();
    m_awayPool.clear();
    m_awayPool.waitForDone();
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &)
{
    const qsizetype slash = id.indexOf(QLatin1Char('/'));
    const QString way = id.left(slash);
    const QString path = QUrl::fromPercentEncoding(id.mid(slash + 1).toUtf8());
    const auto from = way == QLatin1String("away") ? Thumbnailer::From::Away
        : way == QLatin1String("kept")             ? Thumbnailer::From::Kept
                                                   : Thumbnailer::From::Here;
    return new Response([path, from](const std::atomic_bool &cancelled) { return Thumbnailer::video(path, cancelled, from); },
                        from == Thumbnailer::From::Here ? &m_pool : &m_awayPool);
}

InsideProvider::~InsideProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *InsideProvider::requestImageResponse(const QString &id, const QSize &)
{
    const QString path = QUrl::fromPercentEncoding(id.toUtf8());
    return new Response([path](const std::atomic_bool &) {
        Book::Reader reader(path);
        reader->setAutoTransform(true);
        const QSize size = reader->size();
        if (size.width() > 176 && size.height() > 176) // 形式によっては、小さく読む方がずっと速い
            reader->setScaledSize(size.scaled(176, 176, Qt::KeepAspectRatioByExpanding));
        return reader->read();
    }, &m_pool);
}

FrameProvider::FrameProvider()
{
    m_pool.setMaxThreadCount(1);
}

FrameProvider::~FrameProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *FrameProvider::requestImageResponse(const QString &id, const QSize &)
{
    const qsizetype slash = id.indexOf(QLatin1Char('/'));
    const double at = id.left(slash).toDouble();
    const QString path = QUrl::fromPercentEncoding(id.mid(slash + 1).toUtf8());
    return new Response([path, at](const std::atomic_bool &cancelled) { return Thumbnailer::frame(path, at, cancelled); }, &m_pool);
}
