#include "FolderModel.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class FolderTest : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    void make(const QString &name, int size, int day)
    {
        const QString path = m_dir.filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(size, 'x'));
        file.flush();
        QVERIFY(file.setFileTime(QDateTime(QDate(2026, 1, day), QTime(12, 0)), QFileDevice::FileModificationTime));
    }
    static QStringList names(const FolderModel &model, int role = FolderModel::NameRole)
    {
        QStringList all;
        for (int i = 0; i < model.count(); ++i)
            all << model.data(model.index(i), role).toString();
        return all;
    }

private slots:
    void initTestCase()
    {
        make(QStringLiteral("曲10.mp3"), 30, 2);
        make(QStringLiteral("曲2.mp3"), 10, 3);
        make(QStringLiteral("a.png"), 20, 1);
        make(QStringLiteral("奥/海の歌.mp3"), 5, 9);
        make(QStringLiteral("奥/さらに/海 朝.png"), 50, 8);
        make(QStringLiteral("奥/さらに/海.txt"), 5, 8);
        make(QStringLiteral(".隠/海.mp3"), 5, 8);
        QFile::link(m_dir.path(), m_dir.filePath(QStringLiteral("輪")));
    }
    void cleanup() { FolderModel().setSort(QStringLiteral("name")); }

    void sorts()
    {
        FolderModel model;
        model.open(m_dir.path());
        const QStringList folders = names(model).mid(0, 2); // 奥 と 輪
        const auto files = [&](const char *sort) {
            model.setSort(QString::fromLatin1(sort));
            const QStringList all = names(model);
            [&] { QCOMPARE(QSet<QString>(all.cbegin(), all.cbegin() + 2), QSet<QString>(folders.cbegin(), folders.cend())); }();
            return all.mid(2).join(QLatin1Char(' '));
        };
        QCOMPARE(files("name"), QStringLiteral("a.png 曲2.mp3 曲10.mp3"));
        QCOMPARE(files("nameDown"), QStringLiteral("曲10.mp3 曲2.mp3 a.png"));
        QCOMPARE(files("new"), QStringLiteral("曲2.mp3 曲10.mp3 a.png"));
        QCOMPARE(files("old"), QStringLiteral("a.png 曲10.mp3 曲2.mp3"));
        QCOMPARE(files("big"), QStringLiteral("曲10.mp3 a.png 曲2.mp3"));
        QCOMPARE(files("small"), QStringLiteral("曲2.mp3 a.png 曲10.mp3"));
        QCOMPARE(model.neighbor(m_dir.filePath(QStringLiteral("曲2.mp3")), 1), m_dir.filePath(QStringLiteral("a.png"))); // 次へ移る順も同じ
        QVERIFY(FolderModel::files(m_dir.path(), MediaKind::Audio).first().endsWith(QStringLiteral("曲2.mp3")));
    }

    void searchesDeep()
    {
        FolderModel model;
        QAbstractItemModelTester tester(&model);
        model.open(m_dir.path());
        model.setFilter(QStringLiteral("海"));
        QCOMPARE(model.count(), 0); // ふつうの絞り込みは、このフォルダだけ
        model.setDeep(true);
        QTRY_VERIFY(!model.searching() && model.count() > 0);
        QCOMPARE(names(model), (QStringList{QStringLiteral("海 朝.png"), QStringLiteral("海の歌.mp3")}));
        QCOMPARE(names(model, FolderModel::WhereRole), (QStringList{QStringLiteral("奥/さらに"), QStringLiteral("奥")}));
        QVERIFY(model.found(m_dir.filePath(QStringLiteral("奥/海の歌.mp3"))));
        QVERIFY(!model.found(m_dir.filePath(QStringLiteral("a.png"))));
        model.setSort(QStringLiteral("small"));
        QCOMPARE(names(model).first(), QStringLiteral("海の歌.mp3"));
        model.setFilter(QStringLiteral("朝 海")); // 言葉は全部。順番は問わない
        QTRY_COMPARE(names(model), QStringList{QStringLiteral("海 朝.png")});
        model.setFilter(QStringLiteral("無い"));
        QTRY_COMPARE(model.count(), 0);
        model.setFilter({}); // 言葉が無ければ、ふつうの一覧
        QCOMPARE(model.count(), 5);
        model.setFilter(QStringLiteral("海"));
        QTRY_COMPARE(model.count(), 2);
        model.setDeep(false);
        QCOMPARE(model.count(), 0);
        model.setDeep(true);
        model.open(m_dir.filePath(QStringLiteral("奥"))); // 探している途中で移る
        QVERIFY(!model.searching());
        QCOMPARE(names(model), (QStringList{QStringLiteral("さらに"), QStringLiteral("海の歌.mp3")}));
    }
};

QTEST_GUILESS_MAIN(FolderTest)
#include "tst_Folder.moc"
