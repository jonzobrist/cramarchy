#pragma once
#include <QJsonObject>
#include <QStringList>

// Headless process commands. Window-scoped actions live in TabCommands.qml.
class Commands final {
public:
    enum Action { Launch, Doctor, Memory, Migrate, Rollback };
    static Action parse(const QStringList &args);
    static int execute(Action action, const QString &directory, bool asJson);
    static int availableMiB();
};
