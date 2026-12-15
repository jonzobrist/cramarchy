#include "transfer.h"
#include "import.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFutureWatcher>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>
#include <QtConcurrentRun>

namespace {
const QString portal = "org.freedesktop.portal.Desktop";
const QString request = "org.freedesktop.portal.Request";
}

Transfer::Transfer()
{
    timeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, this, [this] {
        finish(tr("The desktop file picker did not respond."));
    });
}

void Transfer::disconnectRequest()
{
    if (requestPath.isEmpty()) return;
    QDBusConnection::sessionBus().disconnect(portal, requestPath, request, "Response", this,
                                             SLOT(response(uint,QVariantMap)));
    requestPath.clear();
}

void Transfer::finish(const QString &error)
{
    timeout.stop();
    disconnectRequest();
    operation.clear();
    payload.clear();
    emit busyChanged();
    if (!error.isEmpty()) emit failed(error);
}

void Transfer::choose(const QString &action, const QString &contents)
{
    if (busy()) return;
    operation = action;
    payload = contents;
    emit busyChanged();
    auto bus = QDBusConnection::sessionBus();
    const auto token = "cra" + QUuid::createUuid().toString(QUuid::Id128);
    const auto sender = bus.baseService().mid(1).replace('.', '_');
    requestPath = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    if (!bus.connect(portal, requestPath, request, "Response", this, SLOT(response(uint,QVariantMap)))) {
        finish(tr("The desktop file picker is unavailable."));
        return;
    }
    QVariantMap options{{"handle_token", token}, {"modal", true}};
    QString title = tr("Import sidebar or bookmarks");
    const bool saveFile = action == "pdf" || action == "page" || action.startsWith("export");
    if (action == "pdf" || action == "page") {
        title = action == "pdf" ? tr("Print to PDF") : tr("Save page");
        options.insert("current_name", action == "pdf" ? "Page.pdf" : "Page.html");
    } else if (action.startsWith("export")) {
        title = tr("Export sidebar");
        options.insert("current_name", action == "exportHTML" ? "Bookmarks.html" :
                       action == "exportMarkdown" ? "Cramarchy Data Export.md" : "Cramarchy Sidebar.json");
    } else if (action == "crx") {
        title = tr("Install an extension package");
    } else if (action == "downloadFolder") {
        title = tr("Choose a downloads folder");
        options.insert("directory", true);
    } else if (action == "extension" || action == "install") {
        title = tr("Choose an unpacked extension folder");
        options.insert("directory", true);
    }
    auto message = QDBusMessage::createMethodCall(portal, "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.FileChooser", saveFile ? "SaveFile" : "OpenFile");
    message << QString() << title << options;
    auto call = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
    timeout.start(30000);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, path = requestPath](auto watcher) {
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (requestPath != path) return;
        if (reply.isError()) finish(reply.error().message());
        else if (reply.value().path() != path) finish(tr("Unexpected file picker response."));
        else timeout.start(300000);
    });
}

void Transfer::response(uint code, const QVariantMap &results)
{
    timeout.stop();
    disconnectRequest();
    if (code != 0) {
        finish(code == 1 ? QString() : tr("The file picker failed."));
        return;
    }
    const auto path = QUrl(results.value("uris").toStringList().value(0)).toLocalFile();
    if (path.isEmpty()) {
        finish(tr("Select a local file or folder."));
        return;
    }
    if (operation == "install" || operation == "crx") {
        finish();
        emit installChosen(path);
        return;
    }
    if (operation == "pdf" || operation == "page" || operation == "downloadFolder") {
        const auto choice = operation;
        finish();
        emit fileChosen(choice, path);
        return;
    }
    if (operation == "extension") {
        finish();
        emit extensionChosen(path);
        return;
    }
    auto watcher = new QFutureWatcher<ImportResult>(this);
    connect(watcher, &QFutureWatcher<ImportResult>::finished, this, [this, watcher] {
        const auto result = watcher->result();
        watcher->deleteLater();
        const bool saving = operation.startsWith("export");
        finish(result.error);
        if (!result.error.isEmpty()) return;
        if (saving) emit exported();
        else emit imported(result.tabs);
    });
    watcher->setFuture(QtConcurrent::run([path, data = payload, format = operation] {
        if (!format.startsWith("export")) return readSidebar(path);
        QSaveFile file(path);
        const auto bytes = (format == "export" ? data : exportBookmarks(data, format == "exportMarkdown")).toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            return ImportResult{{}, file.errorString()};
        return ImportResult{};
    }));
}
