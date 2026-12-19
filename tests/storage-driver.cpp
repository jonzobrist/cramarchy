// Test entry point for machines without Swift, Qt WebEngine or a compositor.
// Only offline tests supply the disposable root. Never infer a user path.
#include "application/commands.h"
#include <QDir>
#include <sqlite3.h>
#include <cstdio>

int main(int argc, char **argv)
{
    const QString root = qEnvironmentVariable("XDG_DATA_HOME");
    if (!QDir::isAbsolutePath(root) || qEnvironmentVariable("QT_QPA_PLATFORM") != "invalid")
        return 2;
    if (qEnvironmentVariableIsSet("CRAMARCHY_TEST_PAGE_LIMIT")) {
        // Confirm the actual SQLite error without printing its diagnostic text.
        auto log=+[](void *, int code, const char *) {
            if ((code & 0xff)==SQLITE_FULL) std::fputs("SQLITE_FULL\n",stderr);
        };
        if (sqlite3_config(SQLITE_CONFIG_LOG,log,nullptr)!=SQLITE_OK) return 2;
    }
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args.append(QString::fromLocal8Bit(argv[i]));
    const auto action = Commands::parse(args);
    if (action == Commands::Launch || !args.contains("--json")) return 2;
    return Commands::execute(action, QDir(root).filePath("cramarchy"), true);
}
