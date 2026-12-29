#pragma once

#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

// すべての操作の名前と、キー・マウスの割り当て。
// 画面側はキーを直接見ず、押されたものをここで操作の名前に変えてから実行する。
class Actions : public QObject
{
    Q_OBJECT

public:
    enum Context { Common, Video, Image, ImageEdit, Music, DiscMenu, LyricMaking, Song, SongEditing };
    Q_ENUM(Context)

    explicit Actions(QObject *parent = nullptr);

    // 押されたものを "Ctrl+T"・"WheelUp"・"Shift+MouseLeft" のような名前にする。
    // 修飾キーだけなら空
    Q_INVOKABLE static QString fromKey(int key, int modifiers);
    Q_INVOKABLE static QString fromMouse(int button, int modifiers, bool doubleClick = false);
    Q_INVOKABLE static QString fromDrag(int button, int modifiers); // 押したまま動かす
    Q_INVOKABLE static QString fromWheel(int delta, int modifiers);

    // ふつうのキーを押したままの、ホイール・クリック・ドラッグ（"Ctrl+Meta+{+WheelUp"）。
    // 押している間のキーを覚えておくと、lookup がその組み合わせを先に探す。0 で離した
    Q_INVOKABLE void hold(int key);
    Q_INVOKABLE QString holding(const QString &input) const; // 押しているキーを足した名前
    Q_INVOKABLE bool leads(const QString &input) const;      // このキーを押したままの組み合わせに、割り当てがある
    Q_INVOKABLE bool heldUsed() const { return m_heldUsed; } // 押してから、組み合わせとして使った

    // 場面の割り当て、無ければ共通の割り当て。どちらも無ければ空
    Q_INVOKABLE QString lookup(int context, const QString &input) const;
    // 右から左へめくる時の、左右の矢印キーの読み替え。左が「次」になる
    Q_INVOKABLE static QString turned(const QString &action, const QString &input);

    Q_INVOKABLE QStringList ids() const;
    Q_INVOKABLE QString label(const QString &id) const;
    Q_INVOKABLE QStringList inputs(const QString &id) const;

    // 同じ場面でほかの操作と重なる時は、その名前を返して何もしない。
    // replace なら相手から外して割り当てる
    Q_INVOKABLE QStringList bind(const QString &id, const QString &input, bool replace = false);
    Q_INVOKABLE void unbind(const QString &id, const QString &input);
    Q_INVOKABLE void resetToDefaults();
    Q_INVOKABLE bool isDefault(const QString &id) const;
    // 1 つだけ最初の割り当てに戻す。ほかの操作と重なる時は bind と同じ
    Q_INVOKABLE QStringList reset(const QString &id, bool replace = false);

    // 画面に出す言葉
    Q_INVOKABLE static QString describe(const QString &input); // "Ctrl+MouseLeft" → "Ctrl + 左クリック"
    Q_INVOKABLE static QString sceneName(Context context);
    Q_INVOKABLE QString scene(const QString &id) const;        // "共通"・"動画" など
    // 設定の画面で、どのタブに並べるか。Video・Music・Image・Common のどれか
    Q_INVOKABLE Context shelf(const QString &id) const;
    // どこでも効く操作のうち、場面の操作が先に取るもの。その場面では効かない
    Q_INVOKABLE QStringList hiddenBy(const QString &id, const QString &input) const;

    // 最初の割り当てから変えたものだけ。保存に使う
    Q_INVOKABLE QVariantMap changes() const;
    Q_INVOKABLE void applyChanges(const QVariantMap &changes);

signals:
    void bindingsChanged();

private:
    struct Action {
        QString id;
        QString label;
        Context context;
        QStringList inputs;
    };
    static QList<Action> defaults();
    const Action *find(const QString &id) const;
    QString search(int context, const QString &input) const;
    static const Action &original(const QString &id);

    QList<Action> m_actions;
    QString m_held;
    mutable bool m_heldUsed = false;
};
