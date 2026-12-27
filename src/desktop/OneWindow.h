#pragma once

#include <QObject>
#include <QStringList>

// アプリを 1 つだけ動かす。2 つ目が起動されたら、開くものを先に動いている方へ渡して終わる。
// D-Bus の無い環境では何もせず、別々に動く
class OneWindow : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Application")

public:
    explicit OneWindow(QObject *parent = nullptr);

    // 名乗れたら真。もう動いているものがあれば、そちらへ渡して偽
    bool claim(const QStringList &paths);

    // もう動いていても、別の窓として動く。先のものが終わったら、窓口を引き継ぐ
    void queue();

    static QStringList absolute(const QStringList &arguments); // 起動した場所からの書き方と file:// を直す

public slots:
    // デスクトップの決まり（org.freedesktop.Application）どおりの名前
    Q_SCRIPTABLE void Activate(const QVariantMap &platformData);
    Q_SCRIPTABLE void Open(const QStringList &uris, const QVariantMap &platformData);

signals:
    // 開くものが空なら、窓を前に出すだけ
    void asked(const QStringList &paths);

private:
    static void takeToken(const QVariantMap &platformData);
};
