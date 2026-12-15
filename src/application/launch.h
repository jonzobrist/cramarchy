#pragma once
#include <QStringList>
#include <QUrl>

struct Launch {
    enum Action { Open, Help, Version, Invalid };
    Action action = Open;
    bool ephemeral = false;
    QStringList urls;

    static bool web(const QString &text) {
        const QUrl url(text, QUrl::StrictMode);
        return url.isValid() && !url.host().isEmpty() &&
               (url.scheme() == "https" || url.scheme() == "http");
    }
    static Launch parse(const QStringList &args) {
        Launch result;
        bool options = true;
        for (const auto &arg : args) {
            if (options && arg == "--") { options = false; continue; }
            if (options && (arg == "--help" || arg == "-h")) result.action = Help;
            else if (options && (arg == "--version" || arg == "-v")) result.action = Version;
            else if (options && (arg == "--private" || arg == "--private-window" ||
                     arg == "--incognito" || arg == "--inprivate" || arg == "--temporary-profile"))
                result.ephemeral = true;
            else if (web(arg)) result.urls.append(arg);
            else { result.action = Invalid; break; }
        }
        return result;
    }
};
