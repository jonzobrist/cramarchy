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
        bool clear=false;
        QByteArray archiveEdit;
        int moveId=0;
        QByteArray fromSpace;
    };
    explicit Store(const QString &directory);
    ~Store() override;
    QByteArray read();
    bool write(Change change, bool wait);
    static bool migrate(const QString &directory, bool rollback);
    enum class Inspection { Invalid, UnsupportedSchema, CleanupPending, Healthy };
    static Inspection inspect(const QString &directory);
    bool finishCleanup();
    bool waitForWrite();
    bool busy() const { return pending.load(); }
    static QByteArray importJson(const QByteArray &bytes);
    static bool blocksFallback(const QByteArray &bytes);
    static bool unsupported(const QByteArray &bytes);
    static bool valid(const QByteArray &bytes);
    static bool validMarker(const QString &directory);
    static bool active(const QString &directory);
signals:
    void writeDrained();
private:
    struct Worker;
    std::atomic<bool> pending{false};
    bool lastWriteOk=true;
    Worker *worker;
    QThread thread;
};
