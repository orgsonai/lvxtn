#pragma once

#include "PhotoEditor.h"

#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

// 編集中の画像。切り抜く時は全体を、それ以外の時は切り抜いた後を出す。
// 描くのと位置の計算だけで、何をどう変えるかは PhotoEditor が決める
class PhotoCanvas : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(PhotoEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(bool comparing MEMBER m_comparing NOTIFY comparingChanged) // 線や枠を隠し、出来上がりだけを見る
    Q_PROPERTY(QColor ground MEMBER m_ground NOTIFY groundChanged)

public:
    explicit PhotoCanvas(QQuickItem *parent = nullptr);

    PhotoEditor *editor() const { return m_editor; }
    void setEditor(PhotoEditor *editor);

    // どれも、この部品の中の位置で受け取る
    Q_INVOKABLE void press(QPointF at);
    Q_INVOKABLE void drag(QPointF at);
    Q_INVOKABLE void release();
    Q_INVOKABLE int cursorAt(QPointF at) const;
    Q_INVOKABLE void zoomBy(double factor, QPointF at);
    Q_INVOKABLE void panBy(QPointF distance);
    Q_INVOKABLE void fit();

    void paint(QPainter *painter) override;

signals:
    void editorChanged();
    void comparingChanged();
    void groundChanged();

private:
    QRectF part() const;  // 絵のうち、出している所（0〜1）
    QRectF place() const; // それを画面のどこに出すか
    QSizeF shown() const; // 絵全体の画面での大きさ
    QPointF toPicture(QPointF at) const;
    QPointF toScreen(QPointF point) const;

    PhotoEditor *m_editor = nullptr;
    bool m_comparing = false;
    QColor m_ground;
    double m_zoom = 1;
    QPointF m_pan;
};
