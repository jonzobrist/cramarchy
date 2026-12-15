#include "application/launch.h"
#include "browserwindow.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGuiApplication>
#include <QIcon>
#include <QQuickWindow>
#include <QtWebEngineQuick>
#include <cstdio>

class Launcher : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.cra.Omarchy")
public:
    void attach(QQuickWindow *target) {
        window = target;
        if (!queued.isEmpty()) openUrls(queued);
        queued.clear();
    }
public slots:
    bool openUrls(const QStringList &urls)
    {
        for (const auto &input : urls)
            if (!Launch::web(input)) return false;
        if (!window) { queued += urls; return true; }
        window->show();
        window->requestActivate();
        for (const auto &input : urls)
            QMetaObject::invokeMethod(window, "externalLink",
                Q_ARG(QVariant, QUrl(input).toString(QUrl::FullyEncoded)));
        return true;
    }
private:
    QQuickWindow *window = nullptr;
    QStringList queued;
};

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i) args.append(QString::fromLocal8Bit(argv[i]));
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    const bool legacy = data.exists("cra-omarchy") && !data.exists("cramarchy");
    const auto command = Commands::parse(args);
    if (command != Commands::Launch)
        return Commands::execute(command, data.filePath(legacy ? "cra-omarchy" : "cramarchy"), args.contains("--json"));
    const auto launch = Launch::parse(args);
    switch (launch.action) {
    case Launch::Help:
        puts("Usage: cramarchy [--private] [--] [HTTP(S)-URL ...]\n"
             "  --private, --incognito, --private-window, --inprivate, --temporary-profile\n"
             "      Open a separate off-the-record window.\n"
             "  doctor [--json]                Check session structure and storage mode\n"
             "  memory status [--json]         Report system RAM and free swap\n"
             "  storage migrate [--json]       Offline switch to experimental SQLite\n"
             "  storage rollback [--json]      Offline return to JSON with current edits\n"
             "  -h, --help       Show help\n"
             "  -v, --version    Show version");
        return 0;
    case Launch::Version: puts("Cramarchy " CRAMARCHY_VERSION); return 0;
    case Launch::Invalid:
        fputs("Invalid option or address. Use cramarchy --help.\n", stderr);
        return 2;
    case Launch::Open: break;
    }

    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    app.setApplicationVersion(CRAMARCHY_VERSION);
    app.setApplicationName(legacy ? "cra-omarchy" : "cramarchy");
    app.setApplicationDisplayName("Cramarchy");
    app.setDesktopFileName("cramarchy");
    app.setWindowIcon(QIcon(":/cramarchy.svg"));

    // Publish the object before claiming the name. A concurrent caller can
    // reach us during engine startup, before the window is ready.
    const QString service = "org.cra.Omarchy";
    Launcher launcher;
    auto bus = QDBusConnection::sessionBus();
    if (!launch.ephemeral && bus.isConnected()) {
        if (!bus.registerObject("/Browser", &launcher, QDBusConnection::ExportAllSlots)) return 1;
        if (!bus.registerService(service)) {
            auto call = QDBusMessage::createMethodCall(service, "/Browser", service, "openUrls");
            call << launch.urls;
            QDBusReply<bool> result = bus.call(call);
            if (!result.isValid()) qWarning() << result.error().message();
            return result.isValid() && result.value() ? 0 : 1;
        }
    }
    BrowserWindow browser(launch.ephemeral);
    auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
    if (!window) return 1;
    launcher.attach(window);
    if (!launch.urls.isEmpty()) launcher.openUrls(launch.urls);
    return app.exec();
}

#include "main.moc"
