#include "browserwindow.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QGuiApplication>
#include <QIcon>
#include <QQuickWindow>
#include <QtWebEngineQuick>

class Launcher : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.cra.Omarchy")
public:
    explicit Launcher(QQuickWindow *target) : window(target) {}

public slots:
    bool openUrls(const QStringList &urls)
    {
        window->show();
        window->requestActivate();
        for (const auto &input : urls) {
            const QUrl url(input, QUrl::StrictMode);
            if (!url.isValid() || url.host().isEmpty() ||
                (url.scheme() != "https" && url.scheme() != "http"))
                continue;
            QMetaObject::invokeMethod(window, "externalLink", Q_ARG(QVariant, url.toString(QUrl::FullyEncoded)));
        }
        return true;
    }

private:
    QQuickWindow *window;
};

int main(int argc, char **argv)
{
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    app.setApplicationVersion("1.3.1");
    // Qt uses the application name for both WebEngine and sidebar storage.
    // Keep existing profiles in place, including their cookies and cache.
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    const bool legacy = data.exists("cra-omarchy") && !data.exists("cramarchy");
    app.setApplicationName(legacy ? "cra-omarchy" : "cramarchy");
    app.setApplicationDisplayName("Cramarchy");
    app.setDesktopFileName("cramarchy");
    app.setWindowIcon(QIcon(":/cramarchy.svg"));

    // Share the bus name with older versions to avoid concurrent profile writers.
    const QString service = "org.cra.Omarchy";
    auto urls = app.arguments().mid(1);
    const bool privateMode = urls.removeAll("--private") > 0;
    auto bus = QDBusConnection::sessionBus();
    if (!privateMode && bus.isConnected() && !bus.registerService(service)) {
        QDBusInterface running(service, "/Browser", service, bus);
        QDBusReply<bool> result = running.call("openUrls", urls);
        if (!result.isValid())
            qWarning() << result.error().message();
        return result.isValid() && result.value() ? 0 : 1;
    }

    BrowserWindow browser(privateMode);
    auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
    if (!window)
        return 1;
    Launcher launcher(window);
    if (!privateMode && bus.isConnected() && !bus.registerObject("/Browser", &launcher, QDBusConnection::ExportAllSlots))
        return 1;
    if (!urls.isEmpty())
        launcher.openUrls(urls);
    return app.exec();
}

#include "main.moc"
