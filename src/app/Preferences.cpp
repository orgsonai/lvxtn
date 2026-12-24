#include "Preferences.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>

#include <algorithm>

namespace {

struct Option {
    QVariant value;
    const char *label;
};

struct Item {
    const char *key;
    const char *section; // 空なら、設定の画面には出さない（動かした所を覚えるだけ）
    const char *label;
    const char *help;
    QVariant initial;
    QList<Option> options;
};

const QList<Item> &table()
{
    static const QList<Item> items{
        {"look.theme", "見た目", "明るさ", "", QStringLiteral("dark"),
         {{QStringLiteral("dark"), "暗い"}, {QStringLiteral("light"), "明るい"},
          {QStringLiteral("system"), "OS に合わせる"}}},
        {"look.place", "見た目", "一覧の置き方", "重ねると、画像と動画が窓いっぱいになります。マウスを止めると一覧と帯が消えます。",
         QStringLiteral("beside"),
         {{QStringLiteral("beside"), "横に置く"}, {QStringLiteral("over"), "上に重ねる"}}},
        {"look.scale", "見た目", "文字と間隔", "", 1.0,
         {{0.9, "小さい"}, {1.0, "ふつう"}, {1.15, "大きい"}, {1.3, "とても大きい"}}},
        {"look.hideAfter", "見た目", "一覧と帯が消えるまで", "全画面と、一覧を重ねている時に効きます。", 2,
         {{1, "1 秒"}, {2, "2 秒"}, {4, "4 秒"}, {8, "8 秒"}}},
        {"color.next", "見た目", "次のファイルの色", "色の調整を、ファイルが替わった時にどうするか。", QStringLiteral("reset"),
         {{QStringLiteral("reset"), "元に戻す"}, {QStringLiteral("keep"), "同じ色を続ける"},
          {QStringLiteral("file"), "ファイルごとに覚える"}}},

        {"image.enhance", "画像", "小さい画像を大きく見る時に、輪郭を整える", "GPU で計算します。元の画像は変えません。", true, {}},
        {"image.ahead", "画像", "先に読んでおく枚数", "めくった時に、待たずに出ます。メモリの空きの 4 分の 1（最大 2 GB）まで使います。", 5,
         {{0, "先に読まない"}, {2, "2 枚"}, {5, "5 枚"}, {10, "10 枚"}, {20, "20 枚"}}},
        {"slideshow.seconds", "画像", "スライドショーの間隔", "", 5,
         {{2, "2 秒"}, {3, "3 秒"}, {5, "5 秒"}, {10, "10 秒"}, {20, "20 秒"}, {60, "1 分"}}},
        {"slideshow.order", "画像", "スライドショーの順番", "", QStringLiteral("name"),
         {{QStringLiteral("name"), "一覧の順"}, {QStringLiteral("shuffle"), "混ぜる"}}},
        {"slideshow.repeat", "画像", "最後まで来たら、最初から繰り返す", "", true, {}},

        {"video.afterEnd", "動画", "動画が終わったら", "", QStringLiteral("stop"),
         {{QStringLiteral("stop"), "止まる"}, {QStringLiteral("next"), "同じフォルダの次の動画へ"},
          {QStringLiteral("repeat"), "繰り返す"}}},
        {"video.resume", "動画", "前に止めた所から始める", "どこまで見たかを、この PC の中に覚えます。切ると、覚えた分も消します。", true, {}},
        {"video.keepInBackground", "動画", "見ていないタブの動画も続ける", "切なら、タブを離れると止まり、戻ると続きから再生します。",
         false, {}},
        {"video.step", "動画", "戻る・進む の長さ", "", 5, {{3, "3 秒"}, {5, "5 秒"}, {10, "10 秒"}, {30, "30 秒"}}},
        {"video.jump", "動画", "ホイール 1 回で動く量", "動画全体の長さに対する割合です。", 2,
         {{1, "1%"}, {2, "2%"}, {5, "5%"}, {10, "10%"}}},
        {"video.keepPitch", "動画", "速さを変えても、声の高さを変えない", "切なら、テープの早回しのように高さも変わります。", true, {}},
        {"video.hardware", "動画", "GPU で再生する", "軽くなります。絵が乱れる時は切ってください。", true, {}},
        {"video.enhance", "動画", "小さい動画を大きく見る時に、輪郭を整える", "GPU の仕事が増えます。動きが引っかかる時は切ってください。", false, {}},
        {"section.search", "動画", "区切りの無い動画は、自動で探す",
         "動画を開いた時に、裏で全体を調べます。1 分より短い動画は調べません。切でも、区切りの欄から探せます。", false, {}},
        {"subtitle.scale", "動画", "字幕の大きさ", "", 1.0,
         {{0.7, "小さい"}, {0.85, "少し小さい"}, {1.0, "ふつう"}, {1.2, "大きい"}, {1.5, "特大"}}},
        {"subtitle.position", "動画", "字幕の位置", "", 100,
         {{100, "下"}, {92, "少し上"}, {80, "もっと上"}, {10, "画面の上"}}},

        {"music.playNext", "音楽", "曲が終わったら次の曲へ", "", true, {}},
        {"music.crossfade", "音楽", "曲と曲を重ねてつなぐ", "前の曲を小さくしながら、次の曲を大きくします。1 つのファイルを分けた曲（CUE シート）は、重ねずにそのままつなぎます。", 0,
         {{0, "重ねない"}, {2, "2 秒"}, {4, "4 秒"}, {6, "6 秒"}, {8, "8 秒"}, {12, "12 秒"}}},
        {"music.shuffle", "音楽", "シャッフル", "順番を混ぜて、全部の曲を 1 度ずつ鳴らします。", false, {}},
        {"music.resumeAfterVideo", "音楽", "動画が終わったら音楽に戻る", "動画のために止まった曲だけが、続きから鳴ります。", true, {}},
        {"volume.step", "音楽", "音量を 1 回で動かす量", "", 5, {{1, "1"}, {2, "2"}, {5, "5"}, {10, "10"}}},

        {"open.outside", "タブ", "ほかのアプリからファイルを開いた時", "ファイルの一覧でダブルクリックした時など。何も開いていないタブがあれば、そこに開きます。", QStringLiteral("tab"),
         {{QStringLiteral("tab"), "新しいタブ"}, {QStringLiteral("here"), "今のタブ"}}},
        {"tabs.restore", "タブ", "前のタブを開いた状態で始める", "動画は止まった状態で戻ります。", true, {}},

        {"encode.parallel", "変換", "同時に変換する曲数", "少なくすると、変換している間もほかの作業が重くなりません。", 0,
         {{0, "CPU に合わせる"}, {1, "1 曲"}, {2, "2 曲"}, {4, "4 曲"}}},

        {"lyrics.besideList", "", "", "", true, {}},   // プレイリストの横
        {"lyrics.besideImage", "", "", "", false, {}}, // 画像の横
        {"subtitle.font", "", "", "", QString(), {}}, // 空なら、おまかせ
        {"list.shown", "", "", "", true, {}},
        {"volume", "", "", "", 100.0, {}},
        {"eq.on", "", "", "", false, {}},
        {"eq.gains", "", "", "", QString(), {}}, // 帯ごとの量。中身は Equalizer が読む
    };
    return items;
}

const Item *find(const QString &key)
{
    for (const Item &item : table()) {
        if (key == QLatin1String(item.key))
            return &item;
    }
    return nullptr;
}

// 設定ファイルや JSON からは、文字や小数で返ってくることがある。型をそろえ、使えなければ空を返す
QVariant accept(const Item &item, QVariant value)
{
    if (!value.isValid() || !value.convert(item.initial.metaType()))
        return {};
    if (item.options.isEmpty())
        return value;
    const bool known = std::any_of(item.options.cbegin(), item.options.cend(),
                                   [&](const Option &option) { return option.value == value; });
    return known ? value : QVariant();
}

} // namespace

Preferences::Preferences(QObject *parent)
    : QObject(parent)
{
    const QSettings saved;
    for (const Item &item : table()) {
        const QString key = QString::fromLatin1(item.key);
        const QVariant value = accept(item, saved.value(key));
        m_values.insert(key, value.isValid() ? value : item.initial);
    }
    // 前の版では、続けるかどうかだけだった
    if (!saved.contains(QStringLiteral("color.next")) && saved.value(QStringLiteral("color.keep")).toBool())
        m_values.insert(QStringLiteral("color.next"), QStringLiteral("keep"));
}

QVariantList Preferences::items() const
{
    QVariantList list;
    for (const Item &item : table()) {
        if (!*item.section)
            continue;
        QVariantList options;
        for (const Option &option : item.options) {
            options << QVariantMap{{QStringLiteral("value"), option.value},
                                   {QStringLiteral("label"), QString::fromUtf8(option.label)}};
        }
        list << QVariantMap{{QStringLiteral("key"), QString::fromLatin1(item.key)},
                            {QStringLiteral("section"), QString::fromUtf8(item.section)},
                            {QStringLiteral("label"), QString::fromUtf8(item.label)},
                            {QStringLiteral("help"), QString::fromUtf8(item.help)},
                            {QStringLiteral("options"), options}};
    }
    return list;
}

bool Preferences::set(const QString &key, const QVariant &wanted)
{
    const Item *item = find(key);
    const QVariant value = item ? accept(*item, wanted) : QVariant();
    if (!value.isValid()) {
        qWarning("受け付けない設定: %s", qPrintable(key));
        return false;
    }
    if (m_values.value(key) == value)
        return true;
    m_values.insert(key, value);
    QSettings().setValue(key, value);
    emit valuesChanged();
    emit changed(key);
    return true;
}

bool Preferences::isDefault(const QString &key) const
{
    const Item *item = find(key);
    return item && m_values.value(key) == item->initial;
}

void Preferences::reset(const QString &key)
{
    if (const Item *item = find(key))
        set(key, item->initial);
}

void Preferences::resetAll()
{
    for (const Item &item : table()) {
        if (*item.section)
            set(QString::fromLatin1(item.key), item.initial);
    }
}

QVariantMap Preferences::bindings() const
{
    return QSettings().value(QStringLiteral("bindings")).toMap();
}

void Preferences::setBindings(const QVariantMap &bindings)
{
    QSettings().setValue(QStringLiteral("bindings"), bindings);
}

QString Preferences::exportTo(const QUrl &url) const
{
    QVariantMap values;
    for (const Item &item : table()) {
        const QString key = QString::fromLatin1(item.key);
        if (*item.section)
            values.insert(key, m_values.value(key));
    }
    const QVariantMap all{{QStringLiteral("app"), QStringLiteral("lvxtn")},
                          {QStringLiteral("settings"), values},
                          {QStringLiteral("bindings"), bindings()}};
    QSaveFile out(url.toLocalFile());
    if (!out.open(QIODevice::WriteOnly)
        || out.write(QJsonDocument(QJsonObject::fromVariantMap(all)).toJson()) < 0 || !out.commit())
        return tr("書き出せませんでした: %1").arg(out.fileName());
    return {};
}

QString Preferences::importFrom(const QUrl &url)
{
    QFile in(url.toLocalFile());
    if (!in.open(QIODevice::ReadOnly))
        return tr("読めませんでした: %1").arg(in.fileName());
    const QVariantMap all = QJsonDocument::fromJson(in.readAll()).object().toVariantMap();
    if (all.value(QStringLiteral("app")).toString() != QLatin1String("lvxtn"))
        return tr("lvxtn の設定ファイルではありません: %1").arg(in.fileName());
    const QVariantMap values = all.value(QStringLiteral("settings")).toMap();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        set(it.key(), it.value()); // 新しい版で増えた項目は、読み飛ばす
    setBindings(all.value(QStringLiteral("bindings")).toMap());
    emit bindingsImported();
    return {};
}
