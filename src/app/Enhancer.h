#pragma once

#include "ReadAhead.h"

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>

#include <atomic>
#include <utility>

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
        ReadAhead::Scope scope = ReadAhead::Scope::Both;
        bool keep = false;      // 作ったものをディスクにも残す
        QStringList also;       // 別の窓に出ている画像。今の画像のすぐ後に作る
        bool operator==(const Settings &) const = default;
    };

    Enhancer(const QString &program, const QString &models, QObject *parent = nullptr);
    ~Enhancer() override;
    static Enhancer &shared(); // 画面と Session が同じものを使う

    // 道具とモデルがそろっている。組み立てる時に ncnn が無ければ、入っていない
    Q_INVOKABLE bool installed() const;
    Q_INVOKABLE bool works() const { return installed() && !m_dead; } // この機械で使えないと分かったら false
    // 出来上がりを出すための場所（image://better/…）。まだ無ければ空
    Q_INVOKABLE QString ready(const QString &path) const;
    QImage image(int number) const;

    // files の current 番目を見ている。direction の向きを先に作る
    void around(const QStringList &files, int current, int direction, const Settings &settings);
    // 拡大して見ている所だけを、もっと細かく描き直す。part は絵の中の範囲（0〜1）、scale は出している倍率、
    // have は今出ているものの倍率。できたら closeUpMade が来る。part が空ならやめる
    Q_INVOKABLE void closeUp(const QString &path, const QRectF &part, double scale, double have);
    std::pair<int, qint64> used() const; // 持っている枚数とバイト
    static QString keptFolder();
    static void dropKept(qint64 most = 0); // ディスクに残したものを、古い順に、合わせて most バイトになるまで消す
    void clear();
    // 再生中の動画がコマ落ちした。動画を優先して、しばらく休む。続けて呼ばれる間は休み続ける
    Q_INVOKABLE void yieldToVideo();
    bool yielding() const { return m_yielding; }
    // 使わないまま、これだけ経ったら道具を終わらせ、GPU のメモリを返す（ミリ秒）
    void setRestAfter(int time) { m_rest.setInterval(time); }
    void setYieldTime(int time) { m_back.setInterval(time); }
    bool awake() const { return m_pid != 0; }
    void stop(); // アプリを終える時。作りかけは捨てる
    void wait() { m_pool.waitForDone(); } // テスト用

    // 描き直した後の大きさ。描き直す必要が無いか、大きすぎて待たせるなら空
    static QSize target(QSize picture, const Settings &settings);

signals:
    void made(const QString &path);
    void closeUpMade(const QString &path, const QString &place, const QRectF &part);
    void failed(const QString &reason); // この機械では使えない。1 度だけ出る

private:
    struct Entry {
        int number = 0;
        QString path;
        QImage image;
    };
    struct Ask {
        QStringList files;
        int current = 0;
        int direction = 1;
        Settings settings;
    };
    // 下の 7 つは、裏の 1 本のスレッドだけで動く
    void plan(const QStringList &near, int current, int direction, const Settings &settings, int round);
    void make(const QString &path, const QString &id, const Settings &settings, int round);
    QImage redraw(const QImage &picture, const QSize &size, const Settings &settings); // 透け具合も付ける
    QImage enlarge(const QImage &picture, const Settings &settings);
    bool startProcess();
    void giveUp(const QString &reason);
    void endProcess();

    const QString m_program;
    const QString m_models;
    mutable QMutex m_lock;
    QHash<QString, Entry> m_entries;
    Entry m_closeUp;
    std::atomic_int m_closeRound = 0;
    Ask m_last; // 休んだ後に、頼み直す
    std::atomic_bool m_yielding = false;
    QTimer m_back;
    QTimer m_rest;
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
