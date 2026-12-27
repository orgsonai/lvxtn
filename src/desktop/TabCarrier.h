#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// タブを、別に動いている lvxtn の窓へ渡す。
// ファイルとしては渡さない。デスクトップやファイルの一覧へ落とした時に、移動や写しになってしまうので
class TabCarrier : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString kind READ kind CONSTANT)          // 渡すものの種類の名前
    Q_PROPERTY(QString packed MEMBER m_packed)           // 渡す中身。wanted が出たら入れる

public:
    using QObject::QObject;

    static QString kind() { return QStringLiteral("application/x-lvxtn-tab"); }

    // 引き始める。離すまで戻らない。どこかの lvxtn（この窓も）が受け取ったら真。
    // look は、マウスに付いて行く札の色: ground・ink・line と、文字の大きさ size
    Q_INVOKABLE bool carry(const QString &title, const QVariantMap &look);
    // 引き換えの札。受け取った lvxtn が消す。ほかのアプリが受け取った時と見分ける。
    // 先に claim した方が真になり、もう一方は偽になるので、両方が持つことも、両方が手放すことも無い
    Q_INVOKABLE static QString issue();
    Q_INVOKABLE static bool pending(const QString &slip);
    Q_INVOKABLE static bool claim(const QString &slip);
    // 新しく立ち上げて、そこで開く
    Q_INVOKABLE static bool launch(const QString &packed);
    // 起動した側が、渡された中身を受け取る
    static QString take(const QString &file);

signals:
    void wanted(); // 相手が中身を読む。再生位置は、この時のものを渡す

private:
    QString m_packed;
};
