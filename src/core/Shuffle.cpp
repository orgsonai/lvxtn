#include "Shuffle.h"

#include <QRandomGenerator>
#include <QSet>

#include <algorithm>

void Shuffle::start(const QString &key)
{
    m_heard = key.isEmpty() ? QStringList() : QStringList{key};
    m_at = int(m_heard.size()) - 1;
}

void Shuffle::forget(const QStringList &all, bool forward)
{
    // 外された曲・見つからない曲を除く
    const QSet<QString> known(all.cbegin(), all.cend());
    for (int i = int(m_heard.size()) - 1; i >= 0; --i) {
        if (known.contains(m_heard[i]))
            continue;
        // 今の曲が消えた時、「前」はその手前、「次」はその後ろになるようにする
        if (i < m_at || (i == m_at && forward))
            --m_at;
        m_heard.removeAt(i);
    }
}

QString Shuffle::step(const QStringList &all, int step)
{
    if (step < 0) {
        forget(all, false);
        const int before = std::min(m_at, int(m_heard.size())) - 1;
        if (before < 0)
            return {};
        m_at = before;
        return m_heard[m_at];
    }
    const QString next = peek(all);
    if (!next.isEmpty())
        ++m_at;
    return next;
}

QString Shuffle::peek(const QStringList &all)
{
    forget(all, true);
    if (m_at + 1 < m_heard.size())
        return m_heard[m_at + 1];
    const QSet<QString> heard(m_heard.cbegin(), m_heard.cend());
    QStringList rest;
    for (const QString &key : all) {
        if (!heard.contains(key))
            rest << key;
    }
    if (rest.isEmpty())
        return {};
    m_heard << rest[QRandomGenerator::global()->bounded(int(rest.size()))];
    return m_heard.last();
}
