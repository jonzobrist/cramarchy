#pragma once
#include <QObject>
#include <QJsonObject>
#include <QJSValue>
#include <QStringList>

class Commands final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    enum Action { Launch, Doctor, Memory, Migrate, Rollback, Archive, Restore };
    Q_ENUM(Action)
    static Action parse(const QStringList &args);
    static int execute(Action action, const QString &directory, bool asJson);
    static int availableMiB();
    Q_INVOKABLE bool archive(qint64 id) { return dispatch(Archive,id); }
    Q_INVOKABLE bool restore(qint64 id) { return dispatch(Restore,id); }
    Q_INVOKABLE bool dispatch(Action action, qint64 id);
signals:
    void archiveRequested(qint64 id);
    void restoreRequested(qint64 id);
};
