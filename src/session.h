#pragma once

#include "cracore.h"
#include "storage/store.h"
#include "application/commands.h"
#include <memory>
#include <QUuid>
#include <QClipboard>
#include <QImage>
#include <QQuickWebEngineProfile>
#include <QWebEngineCookieStore>
#include <QHash>
#include <QSettings>
#include <QWebEngineExtensionInfo>
#include <QWebEngineExtensionManager>
#include <QGuiApplication>
#include <QDir>
#include <QVariantMap>
#include <QCoreApplication>
#include <QProcess>
#include <QLockFile>
#include <QObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrlQuery>

class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(bool privateMode = false) : ephemeral(privateMode)
    {
        if (ephemeral)
            return;
        QDir().mkpath(directory);
        writable = lock.tryLock();
        sqliteRequired = Store::active(directory);
        if (sqliteRequired) {
            // Even a broken marker forbids fallback to pre-migration copies.
            if (!writable) return;
            if (!Store::validMarker(directory)) { writable=false; return; }
            database=std::make_unique<Store>(directory);
            connect(database.get(), &Store::writeDrained, this, [this] {
                acknowledgeWrite();
                awaitingDrain=false;
                emit writeDrained();
            }, Qt::QueuedConnection);
        }
    }

    Q_INVOKABLE QString newIdentity() const { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
    Q_PROPERTY(bool sqlite READ sqlite CONSTANT)
    bool sqlite() const { return bool(database); }
    // Keep the slot reserved until the UI receives the result. A synchronous
    // checkpoint or shutdown can require it before the queued signal arrives.
    Q_INVOKABLE bool writePending() const { return awaitingDrain; }
    Q_INVOKABLE void acknowledgeWrite() {
        if (!awaitingDrain || acknowledged) return;
        acknowledged=true;
        if (!database->waitForWrite()) emit writeFailed();
    }
    Q_SIGNAL void writeFailed();
    Q_SIGNAL void writeDrained();
    Q_INVOKABLE bool persist(const QString &metadata, const QString &tabs, const QString &archive,
                             const QString &history, const QString &updates, bool wait, bool clear=false,
                             const QString &archiveEdit=QString(), int moveId=0,
                             const QString &fromSpace=QString()) {
        if (!database || !writable) return false;
        if (!wait && awaitingDrain) return false;
        const bool ok=database->write({metadata.toUtf8(), tabs.toUtf8(), archive.toUtf8(),
                                history.toUtf8(), updates.toUtf8(),clear,archiveEdit.toUtf8(),moveId,fromSpace.toUtf8()},wait);
        if (ok && !wait) {
            awaitingDrain=true;
            acknowledged=false;
        }
        return ok;
    }
    bool usable() const { return ephemeral || writable; }

    // Numeric storage names are stable across display-name changes. Profiles
    // outlive all views and are created only when a space is actually used.
    Q_INVOKABLE QQuickWebEngineProfile *namedProfile(int index)
    {
        if (index <= 0) return nullptr;
        if (!profiles.contains(index)) {
            auto *profile = ephemeral ? new QQuickWebEngineProfile(this)
                : new QQuickWebEngineProfile(QStringLiteral("profile-%1").arg(index), this);
            profile->setPersistentPermissionsPolicy(QQuickWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
            watchExtensions(profile);
            profiles.insert(index, profile);
        }
        return profiles.value(index);
    }

    Q_INVOKABLE void enableExtension(QQuickWebEngineProfile *profile, const QWebEngineExtensionInfo &info, bool enabled)
    {
        if (!profile || !info.isInstalled() || !writable || ephemeral) return;
        auto *manager = profile->extensionManager();
        if (!info.path().startsWith(manager->installPath() + "/")) return;
        QSettings(directory + "/extensions.ini", QSettings::IniFormat)
            .setValue(profile->storageName() + "/" + info.id(), enabled);
        manager->setExtensionEnabled(info, enabled);
    }

    void watchExtensions(QQuickWebEngineProfile *profile)
    {
        if (ephemeral || !writable) return;
        auto *manager = profile->extensionManager();
        const auto prefix = profile->storageName() + "/";
        const auto path = directory + "/extensions.ini";
        const auto restore = [manager, prefix, path](const QWebEngineExtensionInfo &info) {
            if (!info.isInstalled() || !info.path().startsWith(manager->installPath() + "/")) return;
            const bool enabled = QSettings(path, QSettings::IniFormat).value(prefix + info.id(), false).toBool();
            if (info.isEnabled() != enabled) manager->setExtensionEnabled(info, enabled);
        };
        connect(manager, &QWebEngineExtensionManager::loadFinished, manager, restore);
        connect(manager, &QWebEngineExtensionManager::installFinished, this, [this, profile](const auto &info) {
            if (info.error().isEmpty()) enableExtension(profile, info, true);
        });
        connect(manager, &QWebEngineExtensionManager::uninstallFinished, manager, [path, prefix](const auto &info) {
            if (info.error().isEmpty() && !info.id().isEmpty())
                QSettings(path, QSettings::IniFormat).remove(prefix + info.id());
        });
        for (const auto &entry : manager->extensions()) restore(entry);
    }

    Q_INVOKABLE void clearCookies(QQuickWebEngineProfile *profile)
    {
        if (profile) profile->cookieStore()->deleteAllCookies();
    }

    Q_INVOKABLE bool clearBackup()
    {
        if (ephemeral)
            return true;
        if (!writable)
            return false;
        if (database) return database->finishCleanup();
        const auto backup = path + ".bak";
        if (QFile::exists(backup) && !QFile::remove(backup)) return false;
        snapshot.clear();
        return true;
    }

    Q_INVOKABLE bool openPrivateWindow()
    {
        return QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--private"});
    }

    Q_INVOKABLE int availableMemoryMiB() const { return Commands::availableMiB(); }

    Q_INVOKABLE QString load(bool backup = false)
    {
        if (ephemeral)
            return {};
        if (database) {
            if (backup) return {};
            const auto bytes=database->read();
            if (!Store::valid(bytes)) { writable=false; return QStringLiteral("{unreadable"); }
            return QString::fromUtf8(bytes);
        }
        if (sqliteRequired)
            return backup ? QString() : QStringLiteral("{unreadable");
        if (backup && fallbackBlocked) return {};
        QFile file(backup ? path + ".bak" : path);
        if (!file.exists())
            return {};
        if (!file.open(QIODevice::ReadOnly)) {
            writable = false;
            return {};
        }
        const auto bytes = Store::importJson(file.readAll());
        if (Store::blocksFallback(bytes)) {
            if (!backup) fallbackBlocked = true;
            writable = false;
            return QStringLiteral("{unreadable");
        }
        if (file.error() != QFileDevice::NoError || !(file.permissions() & QFileDevice::WriteUser)) {
            writable = false;
            qWarning("Session cannot be safely updated. Writes disabled.");
        }
        return QString::fromUtf8(bytes);
    }

    Q_INVOKABLE bool save(const QString &json, bool clear=false)
    {
        if (ephemeral)
            return true;
        if (!writable)
            return false;
        if (database) return false;
        // A privacy save must never rotate the pre-clear snapshot into
        // fallback storage. Remove stale fallback before replacing the primary.
        if (clear) return writeFile(path,json.toUtf8(),true);
        if (!snapshot.isEmpty()) {
            if (!writeFile(path + ".bak", snapshot))
                return false;
            snapshot.clear();
        }
        return writeFile(path, json.toUtf8());
    }

    // Preserve the previous validated session through the entire next run.
    Q_INVOKABLE void rememberSession(const QString &json)
    {
        if (!database && !ephemeral)
            snapshot = json.toUtf8();
    }

private:
    bool writeFile(const QString &target, const QByteArray &data, bool clear=false)
    {
        QSaveFile file(target);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        if (file.write(data)!=data.size() || !file.flush()) return false;
        if (clear && !clearBackup()) return false;
        return file.commit();
    }

public:
    Q_PROPERTY(QVariantMap tabMetrics READ tabMetrics CONSTANT)
    QVariantMap tabMetrics() const
    {
        double v[4];
        cra_tab_metrics(v);
        return {{"height", v[0]}, {"spacing", v[1]}, {"corner", v[2]}, {"text", v[3]}};
    }
    Q_INVOKABLE double sidebarWidth(double width) const { return cra_sidebar_width(width); }
    Q_INVOKABLE QVariantMap favoriteFrame(int count, double width, int index) const
    {
        double v[5]{};
        if (width > 0 && index >= 0 && index < count)
            cra_favorite_frame(count, width, index, v);
        return {{"x", v[0]}, {"y", v[1]}, {"width", v[2]}, {"height", v[3]}, {"gridHeight", v[4]}};
    }
    Q_INVOKABLE bool copyRegion(const QImage &image, const QRectF &selection, const QSizeF &viewport) const
    {
        if (image.isNull() || viewport.isEmpty()) return false;
        const auto area = selection.intersected(QRectF(QPointF(), viewport));
        if (area.isEmpty()) return false;
        const qreal sx = image.width() / viewport.width(), sy = image.height() / viewport.height();
        const QRect pixels(qRound(area.x() * sx), qRound(area.y() * sy),
                           qRound(area.width() * sx), qRound(area.height() * sy));
        if (pixels.isEmpty()) return false;
        QGuiApplication::clipboard()->setImage(image.copy(pixels));
        return true;
    }

    Q_INVOKABLE QVariantMap parseProviders(const QString &source) const
    {
        QVariantMap providers;
        int line = 0;
        for (const auto &entry : source.split('\n')) {
            ++line;
            const auto row = entry.simplified();
            if (row.isEmpty()) continue;
            const auto key = row.section(' ', 0, 0).toLower();
            const auto pattern = row.section(' ', 1);
            auto check = pattern;
            check.replace("{searchTerms}", "term");
            QUrl test(check, QUrl::StrictMode);
            if (key.contains('/') || key.size() > 64 || providers.contains(key) ||
                pattern.count("{searchTerms}") != 1 ||
                pattern.indexOf("{searchTerms}") <= pattern.indexOf('/', pattern.indexOf("://") + 3) ||
                pattern.indexOf('/', pattern.indexOf("://") + 3) < 0 ||
                !test.userInfo().isEmpty() || webOrigin(test).isEmpty())
                return {{"error", line}};
            providers.insert(key, pattern);
        }
        return {{"items", providers}};
    }

    Q_INVOKABLE QString siteSearch(const QString &key, const QString &terms, bool hint,
                                   const QVariantMap &providers, bool chat) const
    {
        if (key.isEmpty() || key.size() > 256 || key.contains(QChar::Null) || terms.contains(QChar::Null))
            return {};
        const auto pattern = providers.value(key.toLower()).toString().toUtf8();
        const auto text = terms.toUtf8();
        const auto result = takeCoreString(cra_site_search(key.toUtf8(), hint ? nullptr : text.constData(), pattern, chat));
        if (hint) return result;
        const QUrl target(result);
        return webOrigin(target).isEmpty() ? QString() : target.toString(QUrl::FullyEncoded);
    }

    Q_INVOKABLE QString routeHost(const QString &text) const
    {
        if (text.contains('/') || text.contains(':') || text.contains('@') || text.contains('?') || text.contains('#'))
            return {};
        const QUrl url("https://" + text, QUrl::StrictMode);
        return url.isValid() ? url.host(QUrl::FullyEncoded).toLower() : QString();
    }
    Q_INVOKABLE QString hostKey(const QUrl &url) const
    {
        return url.host(QUrl::FullyEncoded).toLower();
    }
    Q_INVOKABLE QString webOrigin(QUrl url) const
    {
        if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http")) return {};
        if ((url.scheme() == "https" && url.port() == 443) || (url.scheme() == "http" && url.port() == 80))
            url.setPort(-1);
        return url.toString(QUrl::RemoveUserInfo | QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::FullyEncoded);
    }
    Q_INVOKABLE QString siteName(const QUrl &url) const
    {
        if (url.host().isEmpty()) return {};
        return takeCoreString(cra_display_url(url.toEncoded(QUrl::RemoveUserInfo | QUrl::RemovePath |
            QUrl::RemoveQuery | QUrl::RemoveFragment))).section("://", 1);
    }

    Q_PROPERTY(int archiveLimit READ archiveLimit CONSTANT)
    int archiveLimit() const { return cra_archive_limit(); }

    Q_INVOKABLE double nextZoom(double factor, int step) const
    {
        return cra_next_zoom(factor, step);
    }

    Q_INVOKABLE bool pinOpensTab(const QString &target, const QString &current) const
    {
        return cra_pin_opens_tab(target.toUtf8(), current.toUtf8());
    }

    Q_INVOKABLE QString displayUrl(const QUrl &url) const
    {
        if (url.scheme() != "http" && url.scheme() != "https")
            return url.toString() == "about:blank" ? QString() : url.toString();
        return takeCoreString(cra_display_url(url.toEncoded()));
    }

    Q_INVOKABLE QString pastedAddress(int engine) const
    {
        return destination(QGuiApplication::clipboard()->text(), engine);
    }

    Q_INVOKABLE bool copyMarkdown(const QUrl &url, QString title) const
    {
        auto clean = cleanLink(url);
        if (clean.isEmpty()) return false;
        if (title.trimmed().isEmpty()) title = url.host();
        title = title.simplified().replace("\\", "\\\\").replace("[", "\\[").replace("]", "\\]");
        clean.replace("(", "%28").replace(")", "%29");
        QGuiApplication::clipboard()->setText("[" + title + "](" + clean + ")");
        return true;
    }

    Q_INVOKABLE bool copyQuote(const QUrl &url, const QString &selection) const
    {
        const auto clean = cleanLink(url);
        if (clean.isEmpty() || selection.trimmed().isEmpty()) return false;
        const auto quote = takeCoreString(cra_quote(selection.toUtf8(), clean.toUtf8()));
        if (quote.isEmpty()) return false;
        QGuiApplication::clipboard()->setText(quote);
        return true;
    }

    QString cleanLink(const QUrl &url) const
    {
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "http" && url.scheme() != "https"))
            return {};
        return takeCoreString(cra_clean_url(url.toEncoded()));
    }

    Q_INVOKABLE QString validPin(QString text) const
    {
        const QUrl url(text.trimmed(), QUrl::StrictMode);
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "http" && url.scheme() != "https")) return {};
        return url.toString(QUrl::FullyEncoded);
    }

    Q_INVOKABLE bool copyLinks(const QStringList &links) const
    {
        QStringList cleaned;
        for (const auto &link : links) {
            const auto url = cleanLink(QUrl(link));
            if (!url.isEmpty()) cleaned << url;
        }
        if (cleaned.isEmpty()) return false;
        QGuiApplication::clipboard()->setText(cleaned.join('\n'));
        return true;
    }

    Q_INVOKABLE QUrl outputFolder(const QString &path) const
    {
        return QUrl::fromLocalFile(QFileInfo(path).absolutePath());
    }
    Q_INVOKABLE bool copyCleanUrl(const QUrl &url) const
    {
        const QString clean = cleanLink(url);
        if (clean.isEmpty())
            return false;
        QGuiApplication::clipboard()->setText(clean);
        return true;
    }

    Q_INVOKABLE QString destination(QString input, int searchEngine = 0) const
    {
        input = input.trimmed();
        if (input.isEmpty() || input == "about:blank")
            return input;
        if (input.contains(QChar::Null))
            return {};
        QString address = takeCoreString(cra_typed_address(input.toUtf8()));
        // Cra requires a path or port before a query. Keep bare domain queries
        // and fragments local to their host instead of sending them to search.
        if (address.isEmpty() && !input.contains(' ')) {
            const auto host = input.section('?', 0, 0).section('#', 0, 0);
            if (host.size() < input.size() && host.contains('.') && !host.contains('/')) {
                const auto base = takeCoreString(cra_typed_address(host.toUtf8()));
                if (!base.isEmpty())
                    address = base + input.mid(host.size());
            }
        }
        // Preserve bracketed IPv6 and explicit web URLs with spaces in their path.
        if (address.isEmpty() && input.startsWith('['))
            address = "https://" + input;
        if (address.isEmpty() && input.contains("://"))
            address = input;
        if (address.isEmpty()) {
            const QStringList engines{"https://duckduckgo.com/", "https://www.google.com/search",
                                      "https://search.brave.com/search"};
            QUrl search(engines.value(searchEngine, engines.first()));
            QUrlQuery query;
            query.addQueryItem("q", QString::fromLatin1(QUrl::toPercentEncoding(input)));
            search.setQuery(query);
            return search.toString(QUrl::FullyEncoded);
        }
        const QUrl url(address);
        if (!url.isValid() || url.host().isEmpty() ||
            (url.scheme() != "https" && url.scheme() != "http"))
            return {};
        return url.toString(QUrl::FullyEncoded);
    }

private:
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString path = directory + "/sidebar.json";
    QHash<int, QQuickWebEngineProfile *> profiles;
    QLockFile lock{path + ".lock"};
    bool awaitingDrain=false, acknowledged=false;
    bool writable = false;
    bool sqliteRequired = false;
    bool fallbackBlocked = false;
    const bool ephemeral;
    QByteArray snapshot;
    std::unique_ptr<Store> database;
};
