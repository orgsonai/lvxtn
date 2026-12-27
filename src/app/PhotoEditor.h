#pragma once

#include "ColorState.h"
#include "PhotoEdit.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

// 画像の編集の進行。今の記録・取り消し・保存と、記録の置き場（edits.json）を持つ。
// 元の画像は変えない。上書きした時は元の控えを取り、次に編集する時はその控えから描き直す
class PhotoEditor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path NOTIFY opened) // 編集中の画像。していなければ空
    Q_PROPERTY(bool ready READ ready NOTIFY opened)  // 絵が読めて、触れる
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool untouched READ untouched NOTIFY changed) // 何も変えていない
    Q_PROPERTY(bool overwritten READ overwritten NOTIFY opened) // 上書き済みで、元の控えがある
    Q_PROPERTY(bool canOverwrite READ canOverwrite NOTIFY opened)
    Q_PROPERTY(double tilt READ tilt WRITE setTilt NOTIFY changed)
    Q_PROPERTY(int longSide READ longSide WRITE setLongSide NOTIFY changed)
    Q_PROPERTY(QSize output READ output NOTIFY changed)
    Q_PROPERTY(ColorState *tint READ tint CONSTANT)
    Q_PROPERTY(QString tool READ tool WRITE setTool NOTIFY toolChanged) // crop / text / line / arrow / blur / mosaic
    Q_PROPERTY(QString ratio READ ratio WRITE setRatio NOTIFY changed)  // ""（自由）/ "same" / "16:9" など
    // 選んだものか、これから置くものの色・大きさ（0〜2）・文字
    Q_PROPERTY(bool picked READ picked NOTIFY changed)
    Q_PROPERTY(QString pickedKind READ pickedKind NOTIFY changed)
    Q_PROPERTY(QColor pen READ pen WRITE setPen NOTIFY changed)
    Q_PROPERTY(int level READ level WRITE setLevel NOTIFY changed)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY changed)

public:
    // folder は記録と控えの置き場
    explicit PhotoEditor(const QString &folder, QObject *parent = nullptr);
    ~PhotoEditor() override;

    // 前の記録があれば続きから。無ければ、見ていた向きと色から始める
    Q_INVOKABLE void open(const QString &path, int rotation = 0, bool flipH = false, bool flipV = false,
                          const QVariantMap &color = {});
    Q_INVOKABLE void close();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void reset(); // 全部戻す。これも取り消せる
    Q_INVOKABLE void turn(int right);
    Q_INVOKABLE void flip(bool horizontal);
    Q_INVOKABLE void clearCrop();
    Q_INVOKABLE void removePicked();
    Q_INVOKABLE void unpick();

    // 絵の上でのマウス。位置は 0〜1、shown は絵全体の画面での大きさ
    void press(QPointF point, QSizeF shown);
    void drag(QPointF point);
    void release();
    Qt::CursorShape cursorAt(QPointF point, QSizeF shown) const;

    // 選べる形式と、前に使った保存のしかた: {format, quality, keep}
    Q_INVOKABLE QVariantList formats() const;
    Q_INVOKABLE QVariantMap saveOptions() const;
    // place が空なら、元の画像の隣に「海 編集.jpg」のような名前で作る
    Q_INVOKABLE void save(const QVariantMap &options, const QUrl &place = {});
    Q_INVOKABLE void overwrite(const QVariantMap &options);
    Q_INVOKABLE void restoreOriginal(); // 上書きする前の画像に戻す
    // 場所を選ぶ窓に、最初に出す名前
    Q_INVOKABLE QUrl suggested(const QVariantMap &options) const;

    Q_INVOKABLE QJsonObject record() const { return m_edit.toJson(); } // まとめての編集へ渡す

    QString path() const { return m_path; }
    bool ready() const { return !m_small.isNull(); }
    bool saving() const { return m_saving; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    bool untouched() const { return m_edit.empty(); }
    bool overwritten() const { return !m_original.isEmpty(); }
    bool canOverwrite() const;
    void flush() // 待っている記録があれば、今書く
    {
        if (m_later.isActive())
            write();
    }
    double tilt() const { return m_edit.tilt; }
    void setTilt(double degrees);
    int longSide() const { return m_edit.longSide; }
    void setLongSide(int pixels);
    QSize output() const { return m_edit.output(m_size); }
    ColorState *tint() { return &m_tint; }
    QString tool() const { return m_tool; }
    void setTool(const QString &tool);
    QString ratio() const { return m_ratio; }
    void setRatio(const QString &ratio);
    bool picked() const { return m_picked >= 0; }
    QString pickedKind() const;
    QColor pen() const;
    void setPen(const QColor &color);
    int level() const;
    void setLevel(int level);
    QString text() const;
    void setText(const QString &text);

    const PhotoEdit &edit() const { return m_edit; }
    QImage preview() const; // 切り抜く前。画面用に縮めてある
    QRectF pickedBounds() const; // 無ければ空

signals:
    void opened();
    void changed();
    void toolChanged();
    void savingChanged();
    void textPlaced(); // 文字を置いた。書く欄へ移る
    void failed(const QString &reason);
    void saved(const QString &path, bool replaced);

private:
    struct Saved {
        QString path;
        QString original;
        QString error;
        bool replaced = false;
    };
    void remember(const char *key); // 変える前に呼ぶ。続けて同じものを動かした分は 1 回にまとめる
    void apply(const PhotoEdit &edit);
    void keep(); // 記録を書き出す予約
    void refresh();
    void write();
    void start(const QVariantMap &options, const QString &target, bool replace);
    QString formatFor(const QVariantMap &options) const;
    double ratioValue() const;
    PhotoEdit::Mark *pickedMark();
    const PhotoEdit::Mark *pickedMark() const;
    PhotoEdit::Mark::Kind kindNow() const;

    QString m_folder;
    QJsonObject m_book;
    QSet<QString> m_dirty; // まだ書いていない画像
    QTimer m_later;

    QString m_path;
    QString m_original; // 上書きする前の控え
    QSize m_size;       // 元の画像の大きさ（向きは直した後）
    QImage m_small;
    int m_number = 0; // 読んでいる間に別の画像へ移った時に、古い結果を捨てる
    bool m_saving = false;

    PhotoEdit m_edit;
    QList<PhotoEdit> m_undo;
    QList<PhotoEdit> m_redo;
    QByteArray m_key;
    QElapsedTimer m_since;
    ColorState m_tint;
    bool m_applying = false;

    QString m_tool = QStringLiteral("crop");
    QString m_ratio;
    int m_picked = -1;
    QColor m_pen = QColor(QStringLiteral("#ef4444"));
    int m_level = 1;

    enum Drag { Nothing, Crop, Move, EndA, EndB, Resize, Draw } m_drag = Nothing;
    bool m_moved = false;
    int m_handle = 0;
    QPointF m_from;
    QRectF m_startRect;
    PhotoEdit::Mark m_startMark;
    QSizeF m_shown;

    mutable QImage m_base; // 色まで当てた絵。文字を動かすたびに作り直さない
    mutable PhotoEdit m_baseOf;
    mutable QImage m_preview;
    mutable PhotoEdit m_previewOf;
};
