#pragma once

#include <QObject>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

// 見たままの絵を、ファイルとクリップボードへ
class Snapshot : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    // 「海 00-01-23.450.png」のような、まだ無い名前。置き場はピクチャーの中の lvxtn。
    // 作れなければ空。seconds が負なら時刻は付けない
    Q_INVOKABLE static QString newPath(const QString &source, double seconds = -1);
    Q_INVOKABLE void take(QQuickItem *item, const QString &path);

signals:
    void done(const QString &path, bool ok);
};
