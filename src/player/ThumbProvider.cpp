#include "ThumbProvider.h"

#include "Thumbnailer.h"

#include <QQuickTextureFactory>
#include <QUrl>

#include <atomic>
#include <memory>

namespace {

struct Job {
    std::atomic_bool cancelled = false;
};

class Response : public QQuickImageResponse
{
public:
    Response(const QString &path, QThreadPool *pool)
        : m_job(std::make_shared<Job>())
    {
        pool->start([this, path, job = m_job] {
            if (!job->cancelled)
                m_image = Thumbnailer::video(path, job->cancelled);
            emit finished(); // Qt は、これが来るまでこの返事を消さない
        });
    }
    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    QString errorString() const override { return m_image.isNull() ? QStringLiteral("絵を作れません") : QString(); }
    void cancel() override { m_job->cancelled = true; } // 一覧の外へ流れた

private:
    std::shared_ptr<Job> m_job;
    QImage m_image;
};

} // namespace

ThumbProvider::ThumbProvider()
{
    m_pool.setMaxThreadCount(2);
}

ThumbProvider::~ThumbProvider()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &)
{
    return new Response(QUrl::fromPercentEncoding(id.toUtf8()), &m_pool);
}
