#pragma once

#include <QMatrix4x4>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QVector4D>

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
    Q_PROPERTY(double shadows MEMBER m_shadows NOTIFY changed)
    Q_PROPERTY(double highlights MEMBER m_highlights NOTIFY changed)
    Q_PROPERTY(double blacks MEMBER m_blacks NOTIFY changed)     // 正で黒が締まる
    Q_PROPERTY(double vibrance MEMBER m_vibrance NOTIFY changed) // 色の薄い所ほど効く鮮やかさ
    Q_PROPERTY(double cast MEMBER m_cast NOTIFY changed)         // 負で緑、正で赤紫
    // 色の変換表（.cube）の場所。無ければ空。大きさは、シェーダーへ渡す絵の 1 辺
    Q_PROPERTY(QString lut READ lut NOTIFY changed)
    Q_PROPERTY(QString lutName READ lutName NOTIFY changed)
    Q_PROPERTY(int lutSize MEMBER m_lutSize NOTIFY changed)
    // 0 でないものだけの表。名前を付けて残す時と、ファイルごとに覚える時に使う
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(bool plain READ plain NOTIFY changed)
    // シェーダーへ渡す値。色 = enrich((matrix × spread(元の色)) の power 乗)。spread と enrich は ColorTone.h
    Q_PROPERTY(QMatrix4x4 matrix READ matrix NOTIFY changed)
    Q_PROPERTY(double power READ power NOTIFY changed)
    Q_PROPERTY(QVector4D tones READ tones NOTIFY changed)

public:
    using QObject::QObject;

    bool plain() const;
    QMatrix4x4 matrix() const;
    double power() const;
    QVector4D tones() const;
    QString lut() const { return m_lut; }
    QString lutName() const;
    QVariantMap values() const;
    Q_INVOKABLE void setValues(const QVariantMap &values);
    // 開けなければ、理由を返して前のままにする。空の場所なら外す
    Q_INVOKABLE QString useLut(const QUrl &file);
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
    double m_shadows = 0;
    double m_highlights = 0;
    double m_blacks = 0;
    double m_vibrance = 0;
    double m_cast = 0;
    QString m_lut;
    int m_lutSize = 0;
};
