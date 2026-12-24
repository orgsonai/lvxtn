#include "Shuffle.h"

#include <QRandomGenerator>
#include <QSet>

#include <algorithm>

void Shuffle::start(const QString &key)
{
    m_heard = key.isEmpty() ? QStringList() : QStringList{key};
    m_at = int(m_heard.size()) - 1;
}

QString Shuffle::step(const QStringList &all, int step)
{
    // 外された曲・見つからない曲を除く
    const QSet<QString> known(all.cbegin(), all.cend());
    for (int i = int(m_heard.size()) - 1; i >= 0; --i) {
        if (known.contains(m_heard[i]))
            continue;
        // 今の曲が消えた時、「前」はその手前、「次」はその後ろになるようにする
        if (i < m_at || (i == m_at && step > 0))
            --m_at;
        m_heard.removeAt(i);
    }

    if (step < 0) {
        const int before = std::min(m_at, int(m_heard.size())) - 1;
        if (before < 0)
            return {};
        m_at = before;
        return m_heard[m_at];
    }
    if (m_at + 1 < m_heard.size())
        return m_heard[++m_at];
    const QSet<QString> heard(m_heard.cbegin(), m_heard.cend());
    QStringList rest;
    for (const QString &key : all) {
        if (!heard.contains(key))
            rest << key;
    }
    if (rest.isEmpty())
        return {};
    m_heard << rest[QRandomGenerator::global()->bounded(int(rest.size()))];
    m_at = int(m_heard.size()) - 1;
    return m_heard[m_at];
}
