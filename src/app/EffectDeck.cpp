#include "EffectDeck.h"

#include "Preferences.h"

namespace {

struct Effect {
    const char *id; // src/shaders/effects/ のファイルの名前
    QString label;
};

const QList<Effect> &table()
{
    static const QList<Effect> all{
        {"bars", EffectDeck::tr("音の柱")},
        {"analyzer", EffectDeck::tr("スペクトラムアナライザー")},
        {"blurscope", EffectDeck::tr("ブラースコープ")},
        {"ring", EffectDeck::tr("音の輪")},
        {"waves", EffectDeck::tr("重なる波")},
        {"ridges", EffectDeck::tr("山なみ")},
        {"aurora", EffectDeck::tr("オーロラ")},
        {"nebula", EffectDeck::tr("星雲")},
        {"stars", EffectDeck::tr("星の中を進む")},
        {"tunnel", EffectDeck::tr("トンネル")},
        {"kaleido", EffectDeck::tr("万華鏡")},
        {"bokeh", EffectDeck::tr("玉ボケ")},
        {"ripples", EffectDeck::tr("水面の波紋")},
        {"fireworks", EffectDeck::tr("花火")},
        {"city", EffectDeck::tr("夜景")},
        {"rain", EffectDeck::tr("光の雨")},
        {"fireflies", EffectDeck::tr("蛍")},
        {"petals", EffectDeck::tr("花の線")},
        {"tiles", EffectDeck::tr("光る升目")},
    };
    return all;
}

} // namespace

EffectDeck::EffectDeck(Preferences *preferences, QObject *parent)
    : QObject(parent)
    , m_preferences(preferences)
{
    connect(preferences, &Preferences::changed, this, [this](const QString &key) {
        if (key.startsWith(QLatin1String("effect.")))
            emit changed();
    });
    m_order.start(now());
}

bool EffectDeck::on() const
{
    return m_preferences->value(QStringLiteral("effect.on")).toBool();
}

void EffectDeck::setOn(bool on)
{
    if (on && used().isEmpty())
        useAll(); // 入れたのに何も出ない、とならないように
    m_preferences->set(QStringLiteral("effect.on"), on);
}

bool EffectDeck::random() const
{
    return m_preferences->value(QStringLiteral("effect.random")).toBool();
}

void EffectDeck::setRandom(bool on)
{
    m_preferences->set(QStringLiteral("effect.random"), on);
}

QStringList EffectDeck::ids()
{
    QStringList all;
    for (const Effect &effect : table())
        all << QString::fromLatin1(effect.id);
    return all;
}

QStringList EffectDeck::used() const
{
    // 外したものの方を覚える。後の版で増えたものは、入になる
    const QStringList off = m_preferences->value(QStringLiteral("effect.off")).toString().split(QLatin1Char(','));
    QStringList all = ids();
    all.removeIf([&](const QString &id) { return off.contains(id); });
    return all;
}

QVariantList EffectDeck::effects() const
{
    const QStringList in = used();
    QVariantList all;
    for (const Effect &effect : table()) {
        const QString id = QString::fromLatin1(effect.id);
        all << QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("label"), effect.label}, {QStringLiteral("used"), in.contains(id)}};
    }
    return all;
}

QString EffectDeck::now() const
{
    const QStringList in = used();
    const QString chosen = m_preferences->value(QStringLiteral("effect.now")).toString();
    return !on() || in.isEmpty() ? QString() : in.contains(chosen) ? chosen : in.first();
}

QString EffectDeck::label() const
{
    const QString id = now();
    for (const Effect &effect : table()) {
        if (id == QLatin1String(effect.id))
            return effect.label;
    }
    return {};
}

void EffectDeck::setNow(const QString &id)
{
    m_preferences->set(QStringLiteral("effect.now"), id);
}

void EffectDeck::use(const QString &id, bool wanted)
{
    if (!ids().contains(id))
        return;
    // 出ているものを外すと、次のものへ移る
    if (!wanted && id == now() && used().size() > 1)
        step(1);
    QStringList off = ids();
    const QStringList in = used();
    off.removeIf([&](const QString &one) { return one == id ? wanted : in.contains(one); });
    m_preferences->set(QStringLiteral("effect.off"), off.join(QLatin1Char(',')));
}

void EffectDeck::useAll()
{
    m_preferences->set(QStringLiteral("effect.off"), QString());
}

void EffectDeck::show(const QString &id)
{
    if (!ids().contains(id))
        return;
    use(id, true);
    setNow(id);
    m_order.start(id);
    setOn(true);
}

void EffectDeck::step(int count)
{
    const QStringList in = used();
    if (in.isEmpty())
        return;
    const qsizetype at = in.indexOf(now());
    const QString next = in[((at + count) % in.size() + in.size()) % in.size()];
    setNow(next);
    m_order.start(next);
}

void EffectDeck::turn()
{
    const QStringList in = used();
    if (in.size() < 2 || !on())
        return;
    QString next = m_order.step(in, 1);
    if (next.isEmpty()) {
        m_order.start(now()); // 混ぜ直す。今のものを 1 つ目にして、続けて出ないようにする
        next = m_order.step(in, 1);
    }
    setNow(next);
}
