#include "commands.h"
#include "../storage/store.h"
#include "../memory/measurements.h"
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
        report["memoryPressure"]=Measurements::memoryPressure(contents("/proc/pressure/memory"));
        report["swapActivity"]=Measurements::swapActivity(contents("/proc/vmstat"));
        ok=report["availableMiB"].toInt()>=0;
    } else if (action==Doctor) {
        const bool db=Store::active(directory);
        const auto path=directory+"/sidebar.json";
        const bool exists=QFile::exists(path);
        report["storage"]=db ? "sqlite" : "json";
        report["locked"]=QFile::exists(path+".lock");
        report["legacyRoot"]=directory.endsWith("/cra-omarchy");
        report["backupPresent"]=QFile::exists(path+".bak");
        const auto present=[](const QString &file) {
            return QFile::exists(file) || QFileInfo(file).isSymLink();
        };
        const auto residual=[&](const QString &base) {
            return present(base+"-journal") || present(base+"-wal") || present(base+"-shm");
        };
        report["candidatePresent"]=present(directory+"/browser.db.candidate") ||
                                   residual(directory+"/browser.db.candidate");
        report["databasePresent"]=present(directory+"/browser.db");
        const bool backup=report["backupPresent"].toBool();
        report["sessionCheck"]=db ? "sqlite-structure" : exists ? "json-structure" :
                               backup ? "backup-only" : "fresh";
        if (db) {
            const auto inspection=Store::inspect(directory);
            const bool pending=inspection==Store::Inspection::CleanupPending;
            ok=pending || inspection==Store::Inspection::Healthy;
            if (ok) {
                report["cleanupPending"]=pending;
                if (pending) report["nextStep"]="Close other windows and reopen normally to retry privacy cleanup. Do not restore retained JSON or backups.";
            } else if (inspection==Store::Inspection::UnsupportedSchema) {
                report["error"]="unsupported_database";
                report["nextStep"]="Preserve the entire directory and use a version that supports this database. Do not change its schema number or restore stale JSON.";
            } else {
                report["error"]=!Store::validMarker(directory) ? "invalid_marker" :
                                !report["databasePresent"].toBool() ? "missing_database" : "invalid_database";
                report["nextStep"]="Close the browser and preserve the full data directory, including the marker and journals. Check a separate copy with a compatible version. Do not remove the marker or restore stale JSON.";
            }
        } else if (exists || backup) {
            const auto primary=Store::importJson(contents(path));
            ok=exists && Store::valid(primary);
            if (!ok) {
                const bool newer=Store::unsupported(primary);
                const bool conflict=!newer && Store::blocksFallback(primary);
                const bool usable=backup && Store::valid(Store::importJson(contents(path+".bak")));
                report["backupValid"]=usable;
                report["error"]=newer ? "unsupported_session" : conflict ? "invalid_ownership" : exists ? "invalid_session" : "missing_session";
                report["nextStep"]=newer ? "Use a compatible browser version. Do not replace this session with its backup." :
                    conflict ? "Preserve both files and verify tab, archive, space, profile and history mappings before recovery." :
                    usable ? "Preserve both files before recovery. The backup passed structural checks but may omit recent edits." :
                             "Preserve the data directory and check file permissions or a separate backup.";
            }
        }
        if (!db && (report["databasePresent"].toBool() || report["candidatePresent"].toBool() ||
                    residual(directory+"/browser.db"))) {
            report["migrationDebris"]=true;
            if (ok) {
                ok=false;
                report["error"]="incomplete_migration";
                report["sessionCheck"]="incomplete-migration";
                report["nextStep"]=exists ?
                    "No activation marker. JSON is selected. Close the browser and preserve the entire directory before comparing copies. Do not activate leftover databases." :
                    "No marker or JSON session. Preserve the entire directory before launching. Verify database and journal copies separately.";
            }
        }
    } else if (action==Migrate || action==Rollback) {
        ok=Store::migrate(directory,action==Rollback);
        report["storage"]=Store::active(directory) ? "sqlite" : "json";
        if (!ok) report["nextStep"]="Close all regular windows and run cramarchy doctor --json. Preserve the full directory before retrying. Leave the marker and journals in place.";
    } else return 2;
    report["ok"]=ok;
    if (!ok && !report.contains("error")) report["error"]="check_failed";
    auto output=QJsonDocument(report).toJson(asJson ? QJsonDocument::Compact : QJsonDocument::Indented);
    puts(output.constData());
    if (!ok) fputs("Check failed. For storage changes close all browser windows and verify the session and file permissions.\n",stderr);
    return ok ? 0 : 1;
}
