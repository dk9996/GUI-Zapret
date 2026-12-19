#include <QApplication>
#include <QStyleFactory>
#include <QCommandLineParser>
#include "MainWindow.h"
#include "SingleInstance.h"
#include "Settings.h"
#include "ThemeManager.h"
#include "DebugLog.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("ZapretGUI");
    app.setApplicationVersion(ZAPRETGUI_VERSION);
    app.setOrganizationName("ZapretGUI");
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setQuitOnLastWindowClosed(false);

    // Логируем все аргументы, с которыми нас запустили — чтобы видеть,
    // что реально передаёт планировщик задач при автозапуске.
    DLOG("===== START =====");
    for (int i = 0; i < argc; i++)
        DLOG("argv[" << i << "] = " << QString::fromLocal8Bit(argv[i]));

    Settings preload;
    preload.load();
    ThemeManager::instance().apply(ThemeManager::fromString(preload.theme));

    SingleInstance instance("ZapretGUI-singleton-v1");
    if (!instance.tryAcquire())
        return 0;

    QCommandLineParser parser;
    QCommandLineOption optMin("minimized", "Запускать свёрнутым в трей");
    QCommandLineOption optBat("autostart-bat", "Стартовать с указанным .bat", "name");
    parser.addOption(optMin);
    parser.addOption(optBat);
    parser.process(app);

    DLOG("parsed: minimized=" << parser.isSet(optMin)
         << " autostart-bat='" << parser.value(optBat) << "'");

    MainWindow w;
    w.setStartMinimized(parser.isSet(optMin));
    if (parser.isSet(optBat))
        w.setAutostartBat(parser.value(optBat));

    QObject::connect(&instance, &SingleInstance::showRequested, &w, [&w]() {
        w.showNormal();
        w.raise();
        w.activateWindow();
    });

    w.show();
    return app.exec();
}
