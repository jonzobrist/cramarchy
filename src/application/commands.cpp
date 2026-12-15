#include "commands.h"
#include "../storage/store.h"
#include <QDir>
#include <QJsonDocument>
#include <QStorageInfo>
#include <cstdio>

namespace {
struct Command { Commands::Action action; const char *verb; bool readOnly; };
constexpr Command registry[] = {
    {Commands::Doctor,"doctor",true}, {Commands::Memory,"memory status",true},
    {Commands::Migrate,"storage migrate",false}, {Commands::Rollback,"storage rollback",false}
};
int kib(const QByteArray &text,const QByteArray &name) {
    for (const auto &line:text.split('\n')) {
        if (!line.startsWith(name+':')) continue;
        bool ok=false;
        auto value=line.simplified().split(' ').value(1).toLongLong(&ok);
        if (ok && value>=0) return int(value/1024);
    }
    return -1;
}
QByteArray contents(const QString &file) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}

Commands::Action Commands::parse(const QStringList &args) {
    for (auto command: registry) {
        auto words=QString::fromLatin1(command.verb).split(' ');
        if (words==args || (words << "--json")==args) return command.action;
    }
    return Launch;
}
int Commands::availableMiB() { return kib(contents("/proc/meminfo"),"MemAvailable"); }
int Commands::execute(Action action,const QString &directory,bool asJson) {
    QJsonObject report{{"schemaVersion",1},{"version",CRAMARCHY_VERSION}};
    bool ok=true;
    for (auto c:registry) if (action==c.action) {
        report["command"]=QString::fromLatin1(c.verb);
        report["readOnly"]=c.readOnly;
    }
    if (action==Memory) {
        const auto info=contents("/proc/meminfo");
        report["scope"]="system";
        report["availableMiB"]=kib(info,"MemAvailable");
        report["totalMiB"]=kib(info,"MemTotal");
        report["swapFreeMiB"]=kib(info,"SwapFree");
        ok=report["availableMiB"].toInt()>=0;
    } else if (action==Doctor) {
        const bool db=Store::active(directory);
        const auto path=directory+"/sidebar.json";
        const bool exists=QFile::exists(path);
        report["storage"]=db ? "sqlite" : "json";
        report["locked"]=QFile::exists(path+".lock");
        report["legacyRoot"]=directory.endsWith("/cra-omarchy");
        report["backupPresent"]=QFile::exists(path+".bak");
        const auto residual=[&](const QString &base) {
            return QFile::exists(base+"-journal") || QFile::exists(base+"-wal") || QFile::exists(base+"-shm");
        };
        report["candidatePresent"]=QFile::exists(directory+"/browser.db.candidate") ||
                                   residual(directory+"/browser.db.candidate");
        report["databasePresent"]=QFile::exists(directory+"/browser.db");
        if (db) ok=Store::inspect(directory);
        else if (exists) ok=Store::valid(contents(path));
        if (!db && (report["databasePresent"].toBool() || report["candidatePresent"].toBool() ||
                    residual(directory+"/browser.db"))) {
            ok=false;
            report["error"]="incomplete_migration";
        }
        report["sessionCheck"]=db ? "sqlite-structure" : exists ? "json-structure" : "fresh";
    } else if (action==Migrate || action==Rollback) {
        ok=Store::migrate(directory,action==Rollback);
        report["storage"]=Store::active(directory) ? "sqlite" : "json";
    } else return 2;
    report["ok"]=ok;
    if (!ok && !report.contains("error")) report["error"]="check_failed";
    auto output=QJsonDocument(report).toJson(asJson ? QJsonDocument::Compact : QJsonDocument::Indented);
    puts(output.constData());
    if (!ok) fputs("Check failed. For storage changes close all browser windows and verify the session and file permissions.\n",stderr);
    return ok ? 0 : 1;
}
