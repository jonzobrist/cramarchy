#include "import.h"
#include <libxml/HTMLparser.h>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUrl>

namespace {
using Object = QJsonObject;

struct Reader {
    QVariantList tabs;
    QHash<QString, Object> items;
    QSet<QString> visited;
    QString space;

    void append(const QString &address, const QString &title, const QString &folder,
                bool pinned, bool favorite)
    {
        const QUrl url(address);
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "http" && url.scheme() != "https") || space.isEmpty())
            return;
        const auto encoded = url.toString(QUrl::FullyEncoded);
        tabs.append(QVariantMap{{"spaceName", space}, {"url", encoded}, {"title", title},
                                {"home", pinned ? encoded : QString()}, {"folder", folder},
                                {"favorite", favorite}});
    }

    void children(const QString &id, QStringList path, bool pinned, bool favorite, int depth = 0)
    {
        if (id.isEmpty() || visited.contains(id) || depth > 64)
            return;
        visited.insert(id);
        const auto item = items.value(id);
        const auto data = item["data"].toObject();
        const auto title = item["title"].toString();
        if (data.contains("tab")) {
            const auto tab = data["tab"].toObject();
            append(tab["savedURL"].toString(), title.isEmpty() ? tab["savedTitle"].toString() : title,
                   path.join(" / "), pinned || !path.isEmpty(), favorite && path.isEmpty());
            return;
        }
        if (data.contains("list"))
            path << (title.isEmpty() ? QStringLiteral("Folder") : title);
        for (const auto child : item["childrenIds"].toArray())
            children(child.toString(), path, pinned, favorite, depth + 1);
    }

    // Arc encodes ordered dictionaries as alternating keys and values.
    void arc(const Object &root)
    {
        Object main;
        for (auto value : root["sidebar"].toObject()["containers"].toArray()) {
            const auto container = value.toObject();
            if (container.contains("spaces") && container["items"].toArray().size() > main["items"].toArray().size())
                main = container;
        }
        const auto entries = main["items"].toArray();
        QStringList favorites;
        for (int i = 0; i + 1 < entries.size(); i += 2) {
            const auto key = entries[i].toString();
            const auto item = entries[i+1].toObject();
            items.insert(key, item);
            const auto type = item["data"].toObject()["itemContainer"].toObject()["containerType"].toObject();
            if (type.contains("topApps")) favorites << key;
        }
        const auto spaces = main["spaces"].toArray();
        for (int i = 1; i < spaces.size(); i += 2) {
            const auto entry = spaces[i].toObject();
            space = entry["title"].toString().trimmed();
            if (space.isEmpty()) space = QString("Space %1").arg(i/2 + 1);
            visited.clear();
            QStringList matching;
            for (const auto &id : favorites) {
                const auto type = items.value(id)["data"].toObject()["itemContainer"].toObject()["containerType"].toObject();
                if (type["topApps"].toObject()["_0"] == entry["profile"]) matching << id;
            }
            for (const auto &id : matching.isEmpty() ? favorites : matching)
                children(id, {}, true, true);
            const auto ids = entry["containerIDs"].toArray();
            for (int j = 0; j + 1 < ids.size(); j += 2) {
                const auto kind = ids[j].toString();
                if (kind == "pinned" || kind == "unpinned")
                    children(ids[j+1].toString(), {}, kind == "pinned", false);
            }
        }
    }

    void bookmarks(const QByteArray &bytes)
    {
        auto doc = htmlReadMemory(bytes.constData(), int(bytes.size()), nullptr, "UTF-8",
                                  HTML_PARSE_NONET | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
        if (!doc) return;
        space = QStringLiteral("Bookmarks");
        QStringList folders;
        QString next;
        auto take = [](xmlChar *value) {
            const QString text = value ? QString::fromUtf8(reinterpret_cast<char *>(value)) : QString();
            xmlFree(value);
            return text.trimmed();
        };
        auto visit = [&](auto &&walk, xmlNode *node) -> void {
            for (; node; node = node->next) {
                if (node->type != XML_ELEMENT_NODE) continue;
                const auto tag = QByteArrayView(reinterpret_cast<const char *>(node->name));
                if (tag == "h3") next = take(xmlNodeGetContent(node)).left(256);
                else if (tag == "a") {
                    const auto url = take(xmlGetProp(node, BAD_CAST "href"));
                    if (!url.isEmpty()) append(url, take(xmlNodeGetContent(node)), folders.join(" / "), true, false);
                } else {
                    const bool push = tag == "dl" && !next.isEmpty();
                    if (push) { folders.append(next); next.clear(); }
                    walk(walk, node->children);
                    if (push) folders.removeLast();
                }
            }
        };
        visit(visit, xmlDocGetRootElement(doc));
        xmlFreeDoc(doc);
    }

    void chromium(const Object &root)
    {
        space = QStringLiteral("Bookmarks");
        auto visit = [&](auto &&walk, const Object &item, QStringList path) -> void {
            const auto name = item["name"].toString();
            if (item["type"].toString() == "url") {
                append(item["url"].toString(), name, path.join(" / "), true, false);
            } else if (path.size() < 64 && item["type"].toString() == "folder") {
                path << name.left(256);
                for (const auto &child : item["children"].toArray())
                    walk(walk, child.toObject(), path);
            }
        };
        for (const auto &entry : root["roots"].toObject())
            visit(visit, entry.toObject(), {});
    }

    void markdown(const QString &text)
    {
        QStringList folders;
        bool favorite = false;
        for (const auto &raw : text.split('\n')) {
            const auto line = raw.trimmed();
            if (line.startsWith("# ")) {
                space = line.mid(2).trimmed();
                folders.clear();
                favorite = false;
            } else if (line.startsWith("##")) {
                int level = 0;
                while (level < line.size() && line[level] == '#') ++level;
                if (level > 64 || level >= line.size() || line[level] != ' ') continue;
                const auto name = line.mid(level).trimmed();
                while (folders.size() > level - 2) folders.removeLast();
                favorite = level == 2 && name == "Favorites";
                if (!favorite) folders << name;
            } else if (line.startsWith("- ")) {
                append(line.mid(2).trimmed(), {}, folders.join(" / "), true, favorite);
            }
        }
    }

    void portable(const Object &root)
    {
        const auto names = root["spaces"].toArray();
        for (auto value : root["tabs"].toArray()) {
            const auto tab = value.toObject();
            const int index = tab["space"].toInt(-1);
            if (index < 0 || index >= names.size()) continue;
            space = names[index].toString();
            const auto home = tab["home"].toString();
            append(home.isEmpty() ? tab["url"].toString() : home, tab["title"].toString(),
                   tab["folder"].toString(), !home.isEmpty(), tab["favorite"].toBool());
        }
    }
};
}

ImportResult readSidebar(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {{}, file.errorString()};
    const auto bytes = file.read(32 * 1024 * 1024 + 1);
    if (bytes.size() > 32 * 1024 * 1024)
        return {{}, QCoreApplication::translate("Import", "Choose a sidebar smaller than 32 MB.")};
    Reader reader;
    const auto root = QJsonDocument::fromJson(bytes).object();
    if (root.contains("sidebar")) reader.arc(root);
    else if (root["version"].toInt() == 1) reader.portable(root);
    else if (root.contains("roots")) reader.chromium(root);
    else if (root.isEmpty() && bytes.left(4096).toLower().contains("<dl")) reader.bookmarks(bytes);
    else if (root.isEmpty()) reader.markdown(QString::fromUtf8(bytes));
    if (reader.tabs.isEmpty())
        return {{}, QCoreApplication::translate("Import", "No importable web pages found in this file.")};
    return {reader.tabs, {}};
}

// Use the same portable snapshot for all exports. Always escape untrusted
// labels and never write a non-web URL into a bookmarks file.
QString exportBookmarks(const QString &snapshot, bool markdown)
{
    const auto root = QJsonDocument::fromJson(snapshot.toUtf8()).object();
    const auto names = root["spaces"].toArray();
    const auto tabs = root["tabs"].toArray();
    auto line = [](QString s) { return s.replace('\r', ' ').replace('\n', ' '); };
    QString out;
    if (!markdown)
        out = "<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<META HTTP-EQUIV=\"Content-Type\" CONTENT=\"text/html; charset=UTF-8\">\n"
              "<TITLE>Bookmarks</TITLE>\n<H1>Bookmarks</H1>\n<DL><p>\n";
    for (int index = 0; index < names.size(); ++index) {
        const auto name = line(names.at(index).toString());
        if (markdown) out += (index ? "\n# " : "# ") + name + "\n";
        else out += "<DT><H3>" + name.toHtmlEscaped() + "</H3>\n<DL><p>\n";
        QStringList folders{QString()};
        QHash<QString, QStringList> links;
        for (const auto &value : tabs) {
            const auto tab = value.toObject();
            if (tab["space"].toInt(-1) != index) continue;
            const QUrl url(tab["url"].toString());
            if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
                (url.scheme() != "https" && url.scheme() != "http")) continue;
            const auto folder = line(tab["folder"].toString());
            if (!folder.isEmpty() && !links.contains(folder)) folders.append(folder);
            const auto address = url.toString(QUrl::FullyEncoded);
            const auto title = line(tab["title"].toString());
            links[folder].append(markdown ? "- " + address + "\n"
                : "<DT><A HREF=\"" + address.toHtmlEscaped() + "\">" +
                  (title.isEmpty() ? address : title).toHtmlEscaped() + "</A>\n");
        }
        for (const auto &folder : folders) {
            if (markdown) out += "\n## " + (folder.isEmpty() ? "Favorites" : folder) + "\n";
            else if (!folder.isEmpty()) out += "<DT><H3>" + folder.toHtmlEscaped() + "</H3>\n<DL><p>\n";
            out += links.value(folder).join("");
            if (!markdown && !folder.isEmpty()) out += "</DL><p>\n";
        }
        if (!markdown) out += "</DL><p>\n";
    }
    if (!markdown) out += "</DL><p>\n";
    return out;
}
