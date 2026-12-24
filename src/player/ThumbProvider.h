#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// 一覧の動画の小さな絵: image://video/<場所>
class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    ThumbProvider();
    ~ThumbProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool; // 再生の邪魔をしないよう、2 つずつ
};
