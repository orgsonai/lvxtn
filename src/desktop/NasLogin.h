#pragma once

#include <QObject>
#include <QSet>
#include <QtQml/qqmlregistration.h>

// NAS の名前とパスワードが要る時に、画面へ知らせる。聞くのは NAS ごとに 1 度だけで、
// 答えなくても、つないであるフォルダの側から読める
class NasLogin : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit NasLogin(QObject *parent = nullptr);
    ~NasLogin() override;

    // アプリを閉じるまでだけ覚える
    Q_INVOKABLE void answer(const QString &host, const QString &user, const QString &password);

signals:
    void wanted(const QString &host, const QString &user, bool again); // again: 答えたものが違っていた

private:
    QSet<QString> m_asked;
    QSet<QString> m_answered;
};
