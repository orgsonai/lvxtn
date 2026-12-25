#pragma once

#include "Apng.h"
#include "Book.h"

#include <QImage>
#include <QImageReader>
#include <QMap>
#include <QQuickItem>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <memory>

// 動く画像（GIF・WebP・APNG など）。Qt の AnimatedImage は、全部のコマを持たないと戻れないので自前で持つ。
// 覚えておく量に上限を置き、消えたコマへ戻る時は頭から読み直す
class AnimatedPicture : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(int frame READ frame NOTIFY frameChanged) // 0 から
    Q_PROPERTY(int frameCount READ frameCount NOTIFY sourceChanged)
    Q_PROPERTY(bool mirrorH MEMBER m_mirrorH WRITE setMirrorH NOTIFY mirrorChanged)
    Q_PROPERTY(bool mirrorV MEMBER m_mirrorV WRITE setMirrorV NOTIFY mirrorChanged)

public:
    explicit AnimatedPicture(QQuickItem *parent = nullptr);

    // コマが 2 つ以上ある画像か
    Q_INVOKABLE static bool moves(const QUrl &url);

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    bool playing() const { return m_playing; }
    void setPlaying(bool playing);
    int frame() const { return m_frame; }
    int frameCount() const { return m_count; }
    void setMirrorH(bool on);
    void setMirrorV(bool on);
    QImage image() const { return m_image; }

    // 止めて、1 コマ進む・戻る。端まで行くと反対側へ回る
    Q_INVOKABLE void step(int direction);

signals:
    void sourceChanged();
    void playingChanged();
    void frameChanged();
    void mirrorChanged();
    void ready(QSize size);

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:
    struct Frame {
        QImage image;
        int delay = 100;
    };
    bool show(int frame);
    void restart(); // 次は頭から読む
    bool readNext(); // 次の 1 コマを読んで覚える
    void advance();

    QUrl m_source;
    std::unique_ptr<Book::Reader> m_reader;
    std::unique_ptr<Apng> m_png; // 動く PNG の時は、m_reader の代わりにこちら
    int m_next = 0; // 次に読むコマ
    QMap<int, Frame> m_frames;
    qsizetype m_bytes = 0;
    QImage m_image;
    bool m_changed = false;
    int m_frame = 0;
    int m_count = 0;
    bool m_playing = false;
    bool m_mirrorH = false;
    bool m_mirrorV = false;
    QTimer m_timer;
};
