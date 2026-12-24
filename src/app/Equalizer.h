#pragma once

#include <QList>
#include <QObject>
#include <QVariantList>

class Preferences;

// 高い音・低い音の量。鳴るもの全部（音楽と動画）にかかる
class Equalizer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
    Q_PROPERTY(QVariantList gains READ gainList NOTIFY changed) // 帯ごとの量（dB）
    Q_PROPERTY(double headroom READ headroom NOTIFY changed)    // 音割れを防ぐために、全体を下げる量（dB、0 以下）
    Q_PROPERTY(QString preset READ preset NOTIFY changed)       // 今の形の名前。手で動かした形なら空
    Q_PROPERTY(QStringList labels READ labels CONSTANT)         // 帯の名前
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)      // [{value, label}]

public:
    static constexpr double kMost = 12;

    explicit Equalizer(Preferences *preferences, QObject *parent = nullptr);

    bool on() const;
    void setOn(bool on);
    QList<double> gains() const { return m_gains; }
    QVariantList gainList() const;
    double headroom() const { return headroomFor(m_gains); }
    QString preset() const;
    QStringList labels() const;
    QVariantList presets() const;

    Q_INVOKABLE void setGain(int band, double gain);
    Q_INVOKABLE void use(const QString &preset);

    static const QList<double> &bands(); // 真ん中の高さ（Hz）
    // その高さの音が、全部の帯を通って何 dB 変わるか
    static double response(const QList<double> &gains, double frequency);
    static double headroomFor(const QList<double> &gains);

signals:
    void changed();

private:
    void read();
    void store(const QList<double> &gains);

    Preferences *m_preferences;
    QList<double> m_gains;
};
