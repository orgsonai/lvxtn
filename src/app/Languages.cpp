#include "Languages.h"

#include <QLocale>

namespace Languages {

const QList<Language> &all()
{
    const auto cjk = [](const char *place) {
        return QStringList{QStringLiteral("Noto Sans %1").arg(QLatin1String(place)), QStringLiteral("Noto Sans CJK %1").arg(QLatin1String(place))};
    };
    static const QList<Language> languages{
        {QStringLiteral("ja"), QStringLiteral("日本語"), cjk("JP")},
        {QStringLiteral("en"), QStringLiteral("English"), cjk("JP")},
        {QStringLiteral("zh_CN"), QStringLiteral("简体中文"), cjk("SC")},
        {QStringLiteral("zh_TW"), QStringLiteral("繁體中文"), cjk("TC")},
        {QStringLiteral("ko"), QStringLiteral("한국어"), cjk("KR")},
        {QStringLiteral("es"), QStringLiteral("Español"), cjk("JP")},
        {QStringLiteral("pt_BR"), QStringLiteral("Português (Brasil)"), cjk("JP")},
        {QStringLiteral("fr"), QStringLiteral("Français"), cjk("JP")},
        {QStringLiteral("de"), QStringLiteral("Deutsch"), cjk("JP")},
        {QStringLiteral("it"), QStringLiteral("Italiano"), cjk("JP")},
        {QStringLiteral("ru"), QStringLiteral("Русский"), {QStringLiteral("Noto Sans")}},
        {QStringLiteral("id"), QStringLiteral("Bahasa Indonesia"), cjk("JP")},
    };
    return languages;
}

const Language &pick(const QString &chosen, const QStringList &system)
{
    for (const Language &language : all()) {
        if (language.code == chosen)
            return language;
    }
    for (const QString &name : system) {
        const QLocale wanted(name);
        for (const Language &language : all()) {
            const QLocale ours(language.code);
            // 中国語だけは、字の種類まで見る（香港なら繁体字）
            if (ours.language() == wanted.language() && (ours.language() != QLocale::Chinese || ours.script() == wanted.script()))
                return language;
        }
    }
    return all().at(1);
}

} // namespace Languages
