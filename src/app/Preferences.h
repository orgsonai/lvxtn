#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantMap>

// 設定。名前・説明・選べるもの・最初の値を、1 つの表にまとめて持つ。
// 画面はこの表から作るので、項目を足す時に触るのはこの表と、使う側だけ
class Preferences : public QObject
{
    Q_OBJECT
    // 設定の画面に出すもの: [{key, section, label, help, options: [{value, label}], units}]。
    // units があれば、数を打ち込むもの（値は「5s」「0.1%」「0.1x」）。それも options も空なら、入か切
    Q_PROPERTY(QVariantList items READ items CONSTANT)
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)

public:
    explicit Preferences(QObject *parent = nullptr);

    QVariantList items() const;
    QVariantMap values() const { return m_values; }
    QVariant value(const QString &key) const { return m_values.value(key); }

    // 知らない名前や、選べない値は受け付けない
    Q_INVOKABLE bool set(const QString &key, const QVariant &value);
    Q_INVOKABLE bool isDefault(const QString &key) const;
    Q_INVOKABLE void reset(const QString &key);
    Q_INVOKABLE void resetAll();

    // キーとマウスの割り当て。中身は Actions が決め、ここは覚えておくだけ
    Q_INVOKABLE QVariantMap bindings() const;
    Q_INVOKABLE void setBindings(const QVariantMap &bindings);

    // 別の PC へ持っていくためのファイル。失敗したら理由を返す
    Q_INVOKABLE QString exportTo(const QUrl &url) const;
    Q_INVOKABLE QString importFrom(const QUrl &url);

signals:
    void valuesChanged();
    void changed(const QString &key);
    void bindingsImported();

private:
    QVariantMap m_values;
};
