#include "UpscalePlan.h"

#include <QFile>
#include <QTest>

class UpscalePlanTest : public QObject
{
    Q_OBJECT

private slots:
    void everyShaderIsThere()
    {
        for (const QString &kind : {QStringLiteral("film"), QStringLiteral("anime")}) {
            for (int level = 0; level < UpscalePlan::levels; ++level) {
                const QStringList names = UpscalePlan::shaders(kind, level);
                QVERIFY(!names.isEmpty());
                for (const QString &name : names)
                    QVERIFY2(QFile::exists(QStringLiteral(SHADERS "/") + name), qPrintable(name));
            }
            QVERIFY(UpscalePlan::shaders(kind, UpscalePlan::levels).isEmpty());
        }
        QVERIFY(UpscalePlan::shaders(QString(), 0).isEmpty());
        QVERIFY(UpscalePlan::shaders(QStringLiteral("anime"), 0).first().contains(QLatin1String("Restore")));
    }

    void noticesDroppedFrames()
    {
        // 24 コマの動画を 3 秒 = 72 コマ。1 割は 7.2 コマ
        QVERIFY(!UpscalePlan::tooSlow(7, 24, 1, 3));
        QVERIFY(UpscalePlan::tooSlow(8, 24, 1, 3));
        QVERIFY(!UpscalePlan::tooSlow(8, 24, 2, 3)); // 2 倍速なら 144 コマ
        QVERIFY(UpscalePlan::tooSlow(8, 0, 1, 3));   // 分からなければ 24
        QVERIFY(!UpscalePlan::tooSlow(3, 1, 1, 3));  // もともと少ない時は、数コマでは騒がない
    }
};

QTEST_APPLESS_MAIN(UpscalePlanTest)
#include "tst_UpscalePlan.moc"
