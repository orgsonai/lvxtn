#include "PictureProvider.h"

#include "PictureCache.h"

#include <QCoreApplication>
#include <QQuickTextureFactory>
#include <QUrl>

#include <atomic>
#include <memory>

namespace {

class Response : public QQuickImageResponse
{
public:
    Response(const QString &path, QThreadPool *pool)
        : m_cancelled(std::make_shared<std::atomic_bool>(false))
    {
        pool->start([this, path, cancelled = m_cancelled] {
            if (!*cancelled)
                m_image = PictureCache::shared().get(path, &m_error);
            if (m_image.isNull() && m_error.isEmpty())
                m_error = QCoreApplication::translate("PictureProvider", "読めません");
            emit finished(); // Qt は、これが来るまでこの返事を消さない
        });
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void cancel() override { *m_cancelled = true; } // もう次へめくった

private:
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QImage m_image;
    QString m_error;
};

} // namespace

PictureProvider::~PictureProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *PictureProvider::requestImageResponse(const QString &id, const QSize &)
{
    return new Response(QUrl::fromPercentEncoding(id.toUtf8()), &m_pool);
}
