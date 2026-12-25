#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QThreadPool>

#include <atomic>

class QProcess;

// 小さい画像を、AI で大きく描き直しておく。今の画像 → めくる先、の順に裏で 1 枚ずつ作り、できたら made で知らせる。
// 計算は別のプロセス（lvxtn-enhance）が行うので、そちらが落ちても元の画像は見えたまま
class Enhancer : public QObject
{
    Q_OBJECT

public:
    struct Settings {
        bool drawing = false; // イラスト向け。でなければ写真向け
        int clean = 1;        // ざらつきを取る強さ。0〜2
        QSize room;           // 画像を収める所の大きさ（画面の点の数）
        int ahead = 5;
        qint64 memory = 0;
        bool operator==(const Settings &) const = default;
    };

    Enhancer(const QString &program, const QString &models, QObject *parent = nullptr);
    ~Enhancer() override;
    static Enhancer &shared(); // 画面と Session が同じものを使う

    // 道具とモデルがそろっている。組み立てる時に ncnn が無ければ、入っていない
    Q_INVOKABLE bool installed() const;
    // 出来上がりを出すための場所（image://better/…）。まだ無ければ空
    Q_INVOKABLE QString ready(const QString &path) const;
    QImage image(int number) const;

    // files の current 番目を見ている。direction の向きを先に作る
    void around(const QStringList &files, int current, int direction, const Settings &settings);
    void clear();
    void stop(); // アプリを終える時。作りかけは捨てる
    void wait() { m_pool.waitForDone(); } // テスト用

    // 描き直した後の大きさ。描き直す必要が無いか、大きすぎて待たせるなら空
    static QSize target(QSize picture, const Settings &settings);

signals:
    void made(const QString &path);
    void failed(const QString &reason); // この機械では使えない。1 度だけ出る

private:
    struct Entry {
        int number = 0;
        QString path;
        QImage image;
    };
    // 下の 5 つは、裏の 1 本のスレッドだけで動く
    void plan(const QStringList &near, int current, int direction, const Settings &settings, int round);
    void make(const QString &path, const QString &id, const Settings &settings, int round);
    QImage enlarge(const QImage &picture, const Settings &settings);
    bool startProcess();
    void giveUp(const QString &reason);

    const QString m_program;
    const QString m_models;
    mutable QMutex m_lock;
    QHash<QString, Entry> m_entries;
    QStringList m_asked; // 同じことを頼まれたら、やり直さない
    Settings m_settings;
    int m_direction = 1;
    int m_number = 0;
    std::atomic_int m_round = 0;
    std::atomic_bool m_used = false; // 裏のスレッドを一度でも使った
    std::atomic_bool m_stopped = false;
    std::atomic_bool m_dead = false;
    std::atomic<qint64> m_pid = 0;
    int m_crashes = 0;
    QProcess *m_process = nullptr;
    QThreadPool m_pool;
};
