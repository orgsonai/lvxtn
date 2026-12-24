#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>
#include <QVector3D>

// 色の変換表（.cube）。元の色を入れると、変えた後の色が出る
class CubeLut
{
public:
    // 読めなければ valid() が偽になり、error に理由が入る
    static CubeLut parse(const QByteArray &text);
    static CubeLut load(const QString &path);

    bool valid() const { return m_size > 0; }
    QString error() const { return m_error; }
    QVector3D at(QVector3D color) const; // 0〜1 の色
    // シェーダーへ渡す絵。青ごとの正方形を横に並べたもの。高さが 1 辺の数になる
    QImage strip() const;
    int stripSize() const;

private:
    bool m_flat = false; // 赤・緑・青を別々に変える表（1D）
    int m_size = 0;
    QVector3D m_low{0, 0, 0};
    QVector3D m_high{1, 1, 1};
    QList<QVector3D> m_values;
    QString m_error;
};
