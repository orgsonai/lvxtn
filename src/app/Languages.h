#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// 画面の言語。元の文は日本語。ほかの言語で訳の無い文は、英語で出す
namespace Languages {

struct Language {
    QString code; // src/i18n/lvxtn_<code>.ts
    QString name; // どの言語で使っていても読めるように、その言語での名前
    QStringList fonts; // 先に使う書体。同じ漢字でも、言語で形が違う
};

const QList<Language> &all(); // 先頭は日本語
// 設定（chosen）と、OS で選ばれている言語の順から決める。合うものが無ければ英語
const Language &pick(const QString &chosen, const QStringList &system);

} // namespace Languages
