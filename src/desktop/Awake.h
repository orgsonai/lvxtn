#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// 見ている間、画面が消えたり眠ったりしないようにデスクトップへ頼む。
// 頼む相手がいない環境では、何も起きない
class Awake : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    using QObject::QObject;
    ~Awake() override;

    bool active() const { return m_active; }
    void setActive(bool active);

signals:
    void activeChanged();

private:
    void ask();
    void askPortal();
    void release();

    bool m_active = false;
    bool m_asking = false; // 返事を待っている。待っている間は、次を頼まない
    uint m_cookie = 0;
    bool m_held = false;   // m_cookie が使える
    QString m_request;     // portal の方で受け付けられたもの
};
