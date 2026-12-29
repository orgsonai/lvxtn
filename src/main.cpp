#include "Actions.h"
#include "BetterProvider.h"
#include "ColorState.h"
#include "CubeLut.h"
#include "ImageState.h"
#include "Languages.h"
#include "OneWindow.h"
#include "PictureCache.h"
#include "PictureProvider.h"
#include "Rhythm.h"
#include "ScreenProfile.h"
#include "Session.h"
#include "Shares.h"
#include "SmbStream.h"
#include "TabCarrier.h"
#include "ThumbProvider.h"
#include "WindowPlace.h"

#include <QCommandLineParser>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QLocale>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTranslator>

#include <algorithm>
#include <clocale>
#include <cstring>

namespace {

// 色の変換表を、シェーダーが読める絵にして渡す
class LutProvider : public QQuickImageProvider
{
public:
    LutProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        const QImage image = CubeLut::load(QUrl::fromPercentEncoding(id.toUtf8())).strip();
        *size = image.size();
        return image;
    }
};

// モニターの色の表
class ScreenProvider : public QQuickImageProvider
{
public:
    ScreenProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }
    QImage requestImage(const QString &id, QSize *size, const QSize &) override
    {
        const QImage image = ScreenProfile::strip(QUrl::fromPercentEncoding(id.toUtf8()));
        *size = image.size();
        return image;
    }
};

} // namespace

int main(int argc, char *argv[])
{
    const bool carriedWindow = std::any_of(argv + 1, argv + argc, [](const char *a) { return std::strncmp(a, "--tab", 5) == 0; });
    WindowPlace place(argc, argv, carriedWindow);
    QGuiApplication app(place.count(), place.arguments());
    // libmpv を窓の中に描くには OpenGL が要る。必ず QGuiApplication の後で決める。
    // KDE の部品は、その中で自分の設定（kdeglobals の SceneGraphBackend）に替えてしまう
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    // Qt が地域の設定を読んだ後に戻す。libmpv は小数点が「.」でないと動かない
    std::setlocale(LC_NUMERIC, "C");

    // 設定の置き場（~/.config/lvxtn/）になる。決めないと「Unknown Organization」に入る
    QGuiApplication::setOrganizationName(QStringLiteral("lvxtn"));
    QGuiApplication::setApplicationName(QStringLiteral("lvxtn"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("LVXTN"));
    QGuiApplication::setApplicationVersion(QStringLiteral(LVXTN_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral(LVXTN_APP_ID));
    // どの文よりも先に入れる。後から入れたものが先に使われるので、訳の無い文は英語になる
    const Languages::Language &language = Languages::pick(QSettings().value(QStringLiteral("look.language")).toString(), QLocale::system().uiLanguages());
    QTranslator english;
    QTranslator translator;
    if (language.code != QLatin1String("ja") && english.load(QStringLiteral(":/i18n/lvxtn_en.qm")))
        QCoreApplication::installTranslator(&english);
    if (language.code != QLatin1String("ja") && language.code != QLatin1String("en")
        && translator.load(QStringLiteral(":/i18n/lvxtn_%1.qm").arg(language.code)))
        QCoreApplication::installTranslator(&translator);
    // 日本語と英数字の太さが揃うよう、書体を明示する
    QFont font;
    font.setFamilies(language.fonts + QStringList{QStringLiteral("Noto Sans JP"), QStringLiteral("Noto Sans CJK JP"), QStringLiteral("sans-serif")});
    QGuiApplication::setFont(font);
    // デスクトップの見た目の部品に頼らず、どこでも同じ見た目にする
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QCoreApplication::translate("main", "動画・音楽・画像・プレイリスト・フォルダ・DVD"), QStringLiteral("[file...]"));
    // 窓の外へ出したタブを開く時に、自分で自分を起動する。中身は一時ファイルで渡す
    QCommandLineOption tabOption(QStringLiteral("tab"), {}, QStringLiteral("file"));
    tabOption.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOption(tabOption);
    parser.process(app);
    const QStringList paths = OneWindow::absolute(parser.positionalArguments());
    OneWindow one;
    const bool carried = parser.isSet(tabOption);
    if (carried)
        one.queue();
    else if (!one.claim(paths))
        return 0; // もう動いている方で開いた

    qmlRegisterType<Actions>("Lvxtn.Core", 1, 0, "Actions");
    qmlRegisterType<Session>("Lvxtn.Core", 1, 0, "Session");
    qmlRegisterType<ColorState>("Lvxtn.Core", 1, 0, "ColorState");
    qmlRegisterType<ImageState>("Lvxtn.Core", 1, 0, "ImageState");
    qmlRegisterType<Rhythm>("Lvxtn.Core", 1, 0, "Rhythm");

    Session::setConnector([](const QString &url, const Shares::Done &done) {
        SmbStream::learnFrom(url);
        Shares::reach(url, done);
    });

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("lut"), new LutProvider); // engine が片付ける
    engine.addImageProvider(QStringLiteral("screen"), new ScreenProvider);
    engine.addImageProvider(QStringLiteral("video"), new ThumbProvider);
    engine.addImageProvider(QStringLiteral("inside"), new InsideProvider);
    engine.addImageProvider(QStringLiteral("better"), new BetterProvider);
    engine.addImageProvider(QStringLiteral("frame"), new FrameProvider);
    engine.addImageProvider(QStringLiteral("picture"), new PictureProvider);
    engine.setInitialProperties({{QStringLiteral("startPaths"), paths},
                                 {QStringLiteral("startTab"), carried ? TabCarrier::take(parser.value(tabOption)) : QString()},
                                 {QStringLiteral("carried"), carried}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Lvxtn", "Main");
    if (!engine.rootObjects().isEmpty()) {
        QObject *window = engine.rootObjects().constFirst();
        place.show(qobject_cast<QWindow *>(window));
        QObject::connect(&one, &OneWindow::asked, window, [window](const QStringList &asked) {
            QMetaObject::invokeMethod(window, "openOutside", Q_ARG(QVariant, asked));
        });
    }
    const int code = app.exec();
    Enhancer::shared().stop();
    PictureCache::shared().clear(); // 先読みの続きを待たずに終わる
    return code;
}
