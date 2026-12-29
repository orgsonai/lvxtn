#pragma once

#include "Loudness.h"
#include "TaskPool.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>

#include <optional>

class TrackCache;

// ファイルごとの音量の差をなくす。大きさを測り、決めた値になるよう何 dB 動かすかを返す。
// 測るのは別のプロセスで、済んだら changed で知らせる。元のファイルは変えない
class Leveler : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed) // seen の答えが変わるたびに増える

public:
    explicit Leveler(TrackCache *cache, QObject *parent = nullptr);

    void set(bool on, double target); // target は LUFS
    bool on() const { return m_on; }
    int revision() const { return m_revision; }

    // 動かす量（dB）。まだ測っていなければ測り始め、それまでの仮の値を返す。
    // start と end は、1 つのファイルを分けた曲の範囲（秒）
    Q_INVOKABLE double gain(const QString &path, double start = 0, double end = 0);
    // 画面に出す分: state（measuring・known・none）と、測れていれば lufs・gain
    QVariantMap seen(const QString &path, double start = 0, double end = 0) const;

    // 長いものは、全体に散らした短い所だけを測る
    static QStringList sampleArguments(const QString &path, double start, double length, int pieces, double each);

signals:
    void changed();

private:
    struct Spot {
        QString path;
        double start = 0;
        double end = 0;
        QString part() const;
        QString key() const { return path + QLatin1Char('\n') + part(); }
    };
    std::optional<Loudness::Track> known(const Spot &spot) const;
    double gainOf(const Loudness::Track &track) const;
    void measure(const Spot &spot);
    void listen(const Spot &spot, const QStringList &arguments, const QString &part);
    void finish(const Spot &spot, bool ok);
    void tell();

    TrackCache *m_cache;
    TaskPool m_pool; // 変換とは別に。変換が終わるのを待たない
    QHash<QString, int> m_running; // 何を → TaskPool の番号
    QStringList m_order;           // 頼んだ順
    QSet<QString> m_failed;
    bool m_on = false;
    double m_target = -16;
    double m_last = 0; // 最後に使った量
    int m_revision = 0;
};
