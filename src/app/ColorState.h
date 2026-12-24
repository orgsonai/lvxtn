#pragma once

#include <QMatrix4x4>
#include <QObject>

// 1 つのタブの色の調整。画像と動画が、ここの同じ値を同じシェーダーに渡す。
// どれも -100〜100 で、0 が元のまま
class ColorState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double brightness MEMBER m_brightness NOTIFY changed)
    Q_PROPERTY(double contrast MEMBER m_contrast NOTIFY changed)
    Q_PROPERTY(double gamma MEMBER m_gamma NOTIFY changed)
    Q_PROPERTY(double saturation MEMBER m_saturation NOTIFY changed)
    Q_PROPERTY(double hue MEMBER m_hue NOTIFY changed)
    Q_PROPERTY(double temperature MEMBER m_temperature NOTIFY changed) // 正で暖かい色
    Q_PROPERTY(bool plain READ plain NOTIFY changed)
    // シェーダーへ渡す値。色 = (matrix × 元の色) の power 乗
    Q_PROPERTY(QMatrix4x4 matrix READ matrix NOTIFY changed)
    Q_PROPERTY(double power READ power NOTIFY changed)

public:
    using QObject::QObject;

    bool plain() const;
    QMatrix4x4 matrix() const;
    double power() const;
    Q_INVOKABLE void reset();

signals:
    void changed();

private:
    double m_brightness = 0;
    double m_contrast = 0;
    double m_gamma = 0;
    double m_saturation = 0;
    double m_hue = 0;
    double m_temperature = 0;
};
