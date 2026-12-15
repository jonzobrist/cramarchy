#pragma once
#include <QByteArray>
#include <atomic>
#include <QThread>
#include <QObject>
#include <QString>

// The active database lives entirely on one thread. A null section means
// "unchanged". An explicit [] clears that collection.
class Store : public QObject {
    Q_OBJECT
public:
    struct Change {
        QByteArray metadata, tabs, archive, history, updates;
    };
    explicit Store(const QString &directory);
    ~Store() override;
    QByteArray read();
    bool write(Change change, bool wait);
    static bool migrate(const QString &directory, bool rollback);
    static bool inspect(const QString &directory);
    bool truncateJournal();
    bool busy() const { return pending.load(); }
    static bool unsupported(const QByteArray &bytes);
    static bool valid(const QByteArray &bytes);
    static bool active(const QString &directory);
signals:
    void writeFailed();
private:
    struct Worker;
    std::atomic<bool> pending{false};
    Worker *worker;
    QThread thread;
};
