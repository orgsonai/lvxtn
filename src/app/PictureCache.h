#pragma once

#include "ReadAhead.h"

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QStringList>
#include <QThreadPool>
#include <QWaitCondition>

#include <utility>

// 画面に出す画像を読む。めくる先を裏で先に読んでおき、上限を超えた分は遠いものから捨てる。
// どのスレッドから呼んでもよい
class PictureCache
{
public:
    PictureCache();
    ~PictureCache();
    static PictureCache &shared(); // 画面と Session が同じものを使う

    // 画像の場所は、2 枚を並べたもの（Spread::join）でもよい。1 枚の絵として扱う。

    // 画面に出せる形（向きと色を直した後）。先に読んであればすぐ返る。読めなければ空で、理由が入る
    QImage get(const QString &path, QString *error = nullptr);
    // files の current 番目を見ている。direction の向きへ ahead 枚、反対へその半分弱を用意する
    void around(const QStringList &files, int current, int direction, int ahead, qint64 memory);
    void around(const QStringList &files, int current, int direction, const ReadAhead::Settings &settings);
    static constexpr int farthest = 200; // 量だけで決める時も、これより先は考えない
    void clear();

    static QString key(const QString &path); // 中身が替わったら、別のものとして扱う
    static QSize sizeOf(const QString &path); // 向きを直した後の大きさ。中身は読まない。分からなければ空
    static qint64 available(); // 空いているメモリ。分からなければ 0
    static qint64 defaultMemory(); // 空きの 4 分の 1、最大 2 GB

    std::pair<int, qint64> used() const; // 持っている枚数とバイト
    QStringList held() const; // 読み終わって持っているもの。テスト用
    void wait() { m_pool.waitForDone(); }

private:
    struct Entry {
        bool ready = false;
        QImage image;
        QString error;
    };
    void fetch(const QString &path, int round);

    mutable QMutex m_lock;
    QWaitCondition m_done;
    QHash<QString, Entry> m_entries;
    QStringList m_wanted;
    int m_round = 0;
    QThreadPool m_pool;
};
