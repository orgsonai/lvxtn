#pragma once

#include "Shuffle.h"

#include <QObject>
#include <QVariantList>

class Preferences;

// 音楽のタブに流すエフェクトの、どれを出すか。描くのは画面の側（EffectView.qml と src/shaders/effects）
class EffectDeck : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
    Q_PROPERTY(bool random READ random WRITE setRandom NOTIFY changed)
    Q_PROPERTY(QVariantList effects READ effects NOTIFY changed) // [{id, label, used}]
    Q_PROPERTY(QString now READ now NOTIFY changed)      // 今出すもの。切か、1 つも選んでいなければ空
    Q_PROPERTY(QString label READ label NOTIFY changed)  // その名前

public:
    explicit EffectDeck(Preferences *preferences, QObject *parent = nullptr);

    bool on() const;
    void setOn(bool on);
    bool random() const;
    void setRandom(bool on);
    QVariantList effects() const;
    QString now() const;
    QString label() const;

    static QStringList ids();
    QStringList used() const; // 入にしてあるもの

    Q_INVOKABLE void use(const QString &id, bool used);
    Q_INVOKABLE void useAll();
    Q_INVOKABLE void show(const QString &id); // 切にしてあったものなら、入にする
    Q_INVOKABLE void step(int count);         // 並びの次・前。端まで行ったら、反対の端から
    Q_INVOKABLE void turn();                  // ランダムに次へ。全部を 1 度ずつ出してから、混ぜ直す

signals:
    void changed();

private:
    void setNow(const QString &id);

    Preferences *m_preferences;
    Shuffle m_order;
};
