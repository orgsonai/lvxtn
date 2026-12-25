#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

// 画面の部品の間違いには、組み立てでは分からず、開いて初めて分かるものがある
class OpensTest : public QObject
{
    Q_OBJECT

private slots:
    void window()
    {
        QTemporaryDir home;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
            e.insert(QString::fromLatin1(name), home.path()); // 使っている lvxtn と設定に触らない
        e.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"), QStringLiteral("unix:path=/nonexistent"));
        e.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        e.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        QProcess app;
        app.setProcessEnvironment(e);
        app.setProcessChannelMode(QProcess::MergedChannels);
        app.start(QStringLiteral(APP), {});
        QVERIFY(app.waitForStarted());
        const bool ended = app.waitForFinished(2000); // 開けなければ、すぐ終わる
        app.kill();
        app.waitForFinished();
        const QByteArray said = app.readAll();
        QVERIFY2(!ended, said.constData());
        for (const char *bad : {"Binding loop", "TypeError", "ReferenceError", "is not defined", "Cannot assign"})
            QVERIFY2(!said.contains(bad), said.constData());
    }
};

QTEST_GUILESS_MAIN(OpensTest)
#include "tst_Opens.moc"
