#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// 画面に出す画像: image://picture/<場所>。先に読んであれば待たない
class PictureProvider : public QQuickAsyncImageProvider
{
public:
    ~PictureProvider() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    QThreadPool m_pool;
};
