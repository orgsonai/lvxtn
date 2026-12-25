#pragma once

#include "Enhancer.h"

#include <QQuickImageProvider>

// AI で描き直した画像: image://better/<番号>
class BetterProvider : public QQuickImageProvider
{
public:
    BetterProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        const QImage image = Enhancer::shared().image(id.toInt());
        *size = image.size();
        return image;
    }
};
