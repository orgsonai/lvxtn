#pragma once

#include <QLockFile>
#include <QObject>
#include <QTimer>

#include <vector>

class QWindow;

// 窓の大きさ・最大化・場所を覚えて、次に開いた時に戻す。
// Wayland では、窓の場所はアプリから見えず、決めることもできない。画面の側に覚えてもらう仕組み
// （xdg-session-management）があればそれを使い、無ければ場所だけは画面の側に任せる
class WindowPlace : public QObject
{
    Q_OBJECT

public:
    // QGuiApplication より先に作る。前の印を、起動の引数として足すため。
    // carried は、別の窓から出たタブの窓。同じ場所に重ならないように、大きさだけ合わせる
    WindowPlace(int argc, char **argv, bool carried);

    int &count() { return m_count; }
    char **arguments() { return m_arguments.data(); }

    void show(QWindow *window); // 前の姿にしてから出す
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void write();
    bool leaveFirst();

    std::vector<char *> m_arguments;
    int m_count = 0;
    QByteArray m_session;
    QLockFile m_lock; // 印を使えるのは、一度に 1 つだけ
    bool m_carried;
    bool m_first = false;
    bool m_closing = false;
    QWindow *m_window = nullptr;
    QTimer m_later;
};
