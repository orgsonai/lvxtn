#pragma once

#include "PhotoEdit.h"

#include <QObject>
#include <QThreadPool>
#include <QVariantMap>

#include <atomic>
#include <memory>

// 同じ編集・形式の変更を、何枚もの画像へかける。いつも新しいファイルを作り、元の画像には触らない
class PhotoBatch : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY changed)       // 終わった数。失敗も数える
    Q_PROPERTY(QStringList problems READ problems NOTIFY changed) // 「名前: 理由」
    Q_PROPERTY(QString folder READ folder NOTIFY changed)         // 出来上がりの置き場

public:
    explicit PhotoBatch(QObject *parent = nullptr);
    ~PhotoBatch() override;

    // edit は PhotoEditor::edit の形。parts はその中で使うもの: turn / color / crop / marks。
    // options: {format, quality, keep, longSide}。folder が空なら、それぞれの元の画像の隣に作る
    Q_INVOKABLE bool start(const QStringList &files, const QJsonObject &edit, const QStringList &parts,
                           const QVariantMap &options, const QUrl &folder = {});
    Q_INVOKABLE void stop();
    // 使う分だけを残した編集
    static PhotoEdit partOf(const PhotoEdit &edit, const QStringList &parts, int longSide);

    bool running() const { return m_done < m_total; }
    int total() const { return m_total; }
    int done() const { return m_done; }
    int left() const { return m_total - m_done; }
    QStringList problems() const { return m_problems; }
    QString folder() const { return m_folder; }

signals:
    void changed();
    void finished(int made, int failed);

private:
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_stop; // 1 回ごとに作る。前の回の残りが次に混ざらない
    int m_total = 0;
    int m_done = 0;
    QStringList m_problems;
    QString m_folder;
};
