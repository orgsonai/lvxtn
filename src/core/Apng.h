#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QImage>
#include <QList>
#include <QRect>
#include <QString>

#include <memory>

// 動く PNG（APNG）を頭から順に読む。Qt の PNG の部品は 1 枚目しか読まないので、
// コマごとに普通の PNG へ組み直して Qt に渡し、重ね合わせはここでする
class Apng
{
public:
    static bool moves(const QString &path); // 絵のデータの手前までしか読まない。ZIP の中の画像でもよい

    explicit Apng(const QString &path);
    int count() const { return int(m_frames.size()); } // 読めないファイルなら 0
    // 次のコマの出来上がり。delay はミリ秒。終わりか、壊れていたら偽
    bool read(QImage *image, int *delay);

private:
    struct Part {
        qint64 at = 0;
        qint64 size = 0;
    };
    struct Frame {
        QRect rect;
        int delay = 100;
        int dispose = 0; // 次のコマの前に: 0 そのまま / 1 透明に戻す / 2 このコマの前の絵に戻す
        bool over = false; // 下の絵に重ねる
        QList<Part> parts;
    };
    void scan();
    QImage picture(const Frame &frame);

    std::unique_ptr<QIODevice> m_file; // 開けなければ空
    QByteArray m_header; // IHDR の中身
    QByteArray m_common; // 色の表など、どのコマにも要るもの
    QList<Frame> m_frames;
    qsizetype m_next = 0;
    QImage m_canvas;
    QImage m_before;
};
