#include "NasLogin.h"

#include "SmbStream.h"

#include <QMetaObject>

NasLogin::NasLogin(QObject *parent)
    : QObject(parent)
{
    // 読み手のスレッドから呼ばれるので、画面の側へ回す
    SmbStream::onDenied([this](const QString &host, const QString &user) {
        QMetaObject::invokeMethod(this, [this, host, user] {
            const bool again = m_answered.remove(host);
            if (m_asked.contains(host) && !again)
                return;
            m_asked.insert(host);
            emit wanted(host, user, again);
        }, Qt::QueuedConnection);
    });
}

NasLogin::~NasLogin()
{
    SmbStream::onDenied({});
}

void NasLogin::answer(const QString &host, const QString &user, const QString &password)
{
    m_answered.insert(host);
    SmbStream::learn(host, user, password);
}
