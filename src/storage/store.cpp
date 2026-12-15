#include "store.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QUrl>
#include <sqlite3.h>
#include <memory>
#include <QScopeGuard>
#include <fcntl.h>
#include <unistd.h>

namespace {
QByteArray json(const QJsonValue &value) {
    return (value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject())).toJson(QJsonDocument::Compact);
}
QByteArray readFile(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto data = file.readAll();
    return file.error() == QFileDevice::NoError ? data : QByteArray();
}
// Persist directory entry changes before switching the authoritative file.
bool syncDirectory(const QString &directory) {
    int fd = ::open(QFile::encodeName(directory).constData(), O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = ::fsync(fd) == 0;
    ::close(fd);
    return ok;
}
bool atomicFile(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner|QFile::WriteOwner)
        && file.write(bytes) == bytes.size() && file.flush()
        && ::fsync(file.handle()) == 0 && file.commit();
}
bool run(sqlite3 *db, const char *sql) {
    return sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}
class Statement {
    sqlite3_stmt *stmt = nullptr;
public:
    Statement(sqlite3 *db, const char *sql) { sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr); }
    ~Statement() { sqlite3_finalize(stmt); }
    Statement(const Statement &) = delete;
    bool put(qint64 id, const QByteArray &value) {
        if (!stmt) return false;
        sqlite3_reset(stmt);
        return sqlite3_bind_int64(stmt,1,id)==SQLITE_OK &&
            sqlite3_bind_blob(stmt,2,value.constData(),value.size(),SQLITE_TRANSIENT)==SQLITE_OK &&
            sqlite3_step(stmt)==SQLITE_DONE;
    }
    int step() { return stmt ? sqlite3_step(stmt) : SQLITE_ERROR; }
    QByteArray blob(int column=0) const {
        return QByteArray(static_cast<const char*>(sqlite3_column_blob(stmt,column)),sqlite3_column_bytes(stmt,column));
    }
    qint64 number() const { return sqlite3_column_int64(stmt,0); }
};
bool safeAddress(const QString &address) {
    if (address=="about:blank") return true;
    const QUrl url(address);
    return !url.host().isEmpty() && (url.scheme()=="http" || url.scheme()=="https") && url.isValid();
}
}

struct Store::Worker : QObject {
    explicit Worker(const QString &dir) : file(dir + "/browser.db") {}
    ~Worker() override { if (db) sqlite3_close(db); }
    QString file;
    sqlite3 *db = nullptr;
    bool failed = false;
    bool needsSnapshot = false;
    bool live = false;
    bool configured = false;

    bool journal(bool wal) {
        Statement mode(db,wal ? "PRAGMA journal_mode=WAL" : "PRAGMA journal_mode=DELETE");
        return mode.step()==SQLITE_ROW && mode.blob()==(wal ? "wal" : "delete") &&
               mode.step()==SQLITE_DONE;
    }
    bool truncate() {
        return db && sqlite3_wal_checkpoint_v2(db,"main",SQLITE_CHECKPOINT_TRUNCATE,
                                               nullptr,nullptr)==SQLITE_OK;
    }
    bool configureWriter() {
        // Keep offline migration single-file. Only active browsing uses WAL.
        if (!live || configured) return true;
        if (!journal(true) || !run(db,"PRAGMA synchronous=FULL; PRAGMA wal_autocheckpoint=512;"
                                     "PRAGMA journal_size_limit=2097152;")) return false;
        configured=true;
        return true;
    }
    bool open(bool create, bool inspect = false) {
        if (db) return !failed;
        const int mode = inspect ? SQLITE_OPEN_READONLY : SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
        if (sqlite3_open_v2(QFile::encodeName(file).constData(), &db, mode, nullptr) != SQLITE_OK) return false;
        if (create && !QFile::setPermissions(file, QFile::ReadOwner|QFile::WriteOwner)) return false;
        if (!inspect && sqlite3_db_readonly(db,"main")!=0) return false;
        if (create && !run(db,
            "BEGIN IMMEDIATE;"
            "CREATE TABLE sections(kind INTEGER PRIMARY KEY, data BLOB NOT NULL);"
            "CREATE TABLE tabs(id INTEGER PRIMARY KEY, data BLOB NOT NULL);"
            "PRAGMA user_version=1; COMMIT;")) return false;
        Statement version(db, "PRAGMA user_version");
        if (version.step()!=SQLITE_ROW || version.number()!=1 || version.step()!=SQLITE_DONE) return false;
        return inspect || run(db,"PRAGMA synchronous=FULL; PRAGMA secure_delete=ON;");
    }
    QByteArray load() {
        if (!open(false)) { failed=true; return {}; }
        Statement check(db,"PRAGMA quick_check");
        if (check.step()!=SQLITE_ROW || check.blob()!="ok") return {};
        QJsonObject state;
        QJsonArray order, archive, history;
        Statement parts(db,"SELECT kind,data FROM sections ORDER BY kind");
        for (int key=0;key<4;++key) {
            if (parts.step()!=SQLITE_ROW || parts.number()!=key) return {};
            auto doc=QJsonDocument::fromJson(parts.blob(1));
            if (key==0) {
                if (!doc.isObject()) return {};
                state=doc.object();
            } else {
                if (!doc.isArray()) return {};
                (key==1 ? order : key==2 ? archive : history)=doc.array();
            }
        }
        if (parts.step()!=SQLITE_DONE) return {};
        Statement items(db,"SELECT id,data FROM tabs");
        QHash<qint64,QJsonObject> byId;
        int result;
        while ((result=items.step())==SQLITE_ROW) {
            auto item=QJsonDocument::fromJson(items.blob(1)).object();
            if (item.value("id").toInteger()!=items.number()) return {};
            byId.insert(items.number(),item);
        }
        if (result!=SQLITE_DONE || byId.size()!=order.size()) return {};
        QJsonArray tabs;
        for (auto id:order) {
            auto item=byId.take(id.toInteger());
            if (item.isEmpty()) return {};
            tabs.append(item);
        }
        state["tabs"]=tabs;
        state["archive"]=archive;
        state["history"]=history;
        return json(state);
    }
    bool apply(const Change &change) {
        Statement section(db, "INSERT INTO sections VALUES(?,?) ON CONFLICT(kind) DO UPDATE SET data=excluded.data WHERE data<>excluded.data");
        if (!section.put(0,change.metadata)) return false;
        if (!change.archive.isEmpty() && !section.put(2,change.archive)) return false;
        if (!change.history.isEmpty() && !section.put(3,change.history)) return false;
        const bool full = !change.tabs.isEmpty();
        if (!full && change.updates.isEmpty()) return true;
        const auto doc=QJsonDocument::fromJson(full ? change.tabs : change.updates);
        if (!doc.isArray()) return false;
        Statement update(db,full ?
            "INSERT INTO tabs VALUES(?,?) ON CONFLICT(id) DO UPDATE SET data=excluded.data WHERE data<>excluded.data" :
            "UPDATE tabs SET data=?2 WHERE id=?1");
        QJsonArray order;
        QSet<qint64> ids;
        for (auto item:doc.array()) {
            const auto id=item.toObject().value("id").toInteger();
            if (id<=0 || ids.contains(id) || !update.put(id,json(item)) || (!full && sqlite3_changes(db)!=1)) return false;
            ids.insert(id);
            order.append(id);
        }
        if (!full) return true;
        if (order.isEmpty() || !section.put(1,json(order))) return false;
        return run(db,"DELETE FROM tabs WHERE id NOT IN (SELECT value FROM json_each(CAST((SELECT data FROM sections WHERE kind=1) AS TEXT)))");
    }
    bool save(const Change &change) {
        // After a lost delta, queued deltas cannot safely advance selection or order.
        if (needsSnapshot && (change.tabs.isEmpty() || change.archive.isEmpty() ||
                              change.history.isEmpty())) return false;
        needsSnapshot = !commit(change);
        return !needsSnapshot;
    }
    bool commit(const Change &change) {
        if (failed || !db || !configureWriter() || !run(db,"BEGIN IMMEDIATE")) return false;
        if (apply(change) && run(db,"COMMIT")) return true;
        run(db,"ROLLBACK");
        return false;
    }
};

Store::Store(const QString &directory) : worker(new Worker(directory)) {
    worker->live=true;
    worker->moveToThread(&thread);
    connect(&thread,&QThread::finished,worker,&QObject::deleteLater);
    thread.start();
}
Store::~Store() {
    QMetaObject::invokeMethod(worker, [this]{
        // Return to a single file on clean shutdown when no other reader is active.
        if (worker->configured && worker->truncate()) worker->journal(false);
    }, Qt::BlockingQueuedConnection);
    thread.quit();
    thread.wait();
}
QByteArray Store::read() {
    QByteArray bytes;
    QMetaObject::invokeMethod(worker,[&]{bytes=worker->load();},Qt::BlockingQueuedConnection);
    return bytes;
}
bool Store::truncateJournal() {
    bool ok=false;
    QMetaObject::invokeMethod(worker,[&]{ok=worker->truncate();},Qt::BlockingQueuedConnection);
    return ok;
}
bool Store::write(Change change,bool wait) {
    if (wait) {
        bool ok=false;
        QMetaObject::invokeMethod(worker,[&]{ok=worker->save(change);},Qt::BlockingQueuedConnection);
        return ok;
    }
    if (pending.exchange(true)) return false;
    const bool queued=QMetaObject::invokeMethod(worker,[this,change=std::move(change)]{
        const bool ok=worker->save(change);
        pending=false;
        if (!ok) emit writeFailed();
    },Qt::QueuedConnection);
    if (!queued) pending=false;
    return queued;
}
bool Store::active(const QString &dir) { return QFile::exists(dir+"/storage.sqlite"); }

bool Store::inspect(const QString &directory) {
    Worker worker(directory);
    return readFile(directory+"/storage.sqlite")=="1\n" &&
           worker.open(false,true) && valid(worker.load());
}

bool Store::unsupported(const QByteArray &bytes) {
    const auto state=QJsonDocument::fromJson(bytes).object();
    return state.contains("version") && state.value("version").toInt(-1)!=1;
}

bool Store::valid(const QByteArray &bytes) {
    const auto state=QJsonDocument::fromJson(bytes).object();
    auto spaces=state.value("spaces").toArray();
    auto profiles=state.value("profiles").toArray();
    if (state.value("version").toInt()!=1 || spaces.isEmpty() || !state.value("split").isBool() ||
        !state.value("tabs").isArray() || !state.value("archive").isArray() ||
        (state.contains("profiles") && profiles.isEmpty()) ||
        (state.contains("profileIds") && !state.value("profileIds").isArray()) ||
        (state.contains("history") && !state.value("history").isArray())) return false;
    for (auto name:spaces) if (name.toString().isEmpty()) return false;
    for (auto name:profiles) if (name.toString().trimmed().isEmpty()) return false;
    for (auto key:state.value("profileIds").toArray())
        if (!key.isNull() && (key.toInt(-1)<0 || key.toInt()>=qMax<qsizetype>(1,profiles.size()))) return false;
    QSet<qint64> seen;
    const auto next=state.value("nextId").toInteger();
    if (next>2147483647LL) return false;
    bool selected=false;
    for (auto key:{"tabs","archive"}) {
        for (auto entry:state.value(key).toArray()) {
            const auto item=entry.toObject();
            const auto id=item.value("id").toInteger();
            const int space=item.value("space").toInt(-1);
            if (id<=0 || id>=next || seen.contains(id) || space<0 || space>=spaces.size() ||
                !item.value("title").isString() || !item.value("folder").isString() ||
                !item.value("favorite").isBool() || !item.value("visited").isDouble() ||
                !safeAddress(item.value("url").toString()) || !item.value("home").isString() ||
                (!item.value("home").toString().isEmpty() && !safeAddress(item.value("home").toString()))) return false;
            seen.insert(id);
        }
        if (QByteArray(key)=="tabs") selected=seen.contains(state.value("selectedId").toInteger());
    }
    return selected;
}

// Only the offline CLI can activate or roll back a database. The marker is
// written last. A failed or interrupted migration leaves JSON authoritative.
bool Store::migrate(const QString &directory, bool rollback) {
    const auto path=directory+"/sidebar.json", marker=directory+"/storage.sqlite";
    QLockFile lock(path+".lock");
    if (!lock.tryLock()) return false;
    if (active(directory)) {
        if (readFile(marker)!="1\n") return false;
        QByteArray data;
        {
            Worker worker(directory);
            data=worker.load();
            if (!valid(data)) return false;
            if (!rollback) return true;
            // Do not switch authority while a WAL reader pins committed pages.
            if (!worker.truncate() || !worker.journal(false)) return false;
        }
        if (!atomicFile(path,data) || readFile(path)!=data) return false;
        if (!syncDirectory(directory) || !QFile::remove(marker) || !syncDirectory(directory)) return false;
        return QFile::remove(directory+"/browser.db") && syncDirectory(directory);
    }
    if (rollback) return false;
    auto data=readFile(path);
    // A versioned primary from a newer build must never be replaced by a stale backup.
    if (unsupported(data)) return false;
    if (!valid(data)) data=readFile(path+".bak");
    if (!valid(data)) return false;
    auto source=QJsonDocument::fromJson(data).object();
    if (!source.contains("history")) source["history"]=QJsonArray{};
    auto metadata=source;
    Change change;
    change.tabs=json(metadata.take("tabs"));
    change.archive=json(metadata.take("archive"));
    change.history=json(metadata.take("history"));
    change.metadata=json(metadata);
    const auto candidate=directory+"/browser.db.candidate";
    const auto target=directory+"/browser.db";
    for (const auto &base : {target,candidate})
        for (const auto &suffix : {"","-journal","-wal","-shm"})
            if (QFile::exists(base+suffix)) return false;
    QFile fresh(candidate);
    if (!fresh.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    fresh.close();
    // Remove only the candidate this invocation created, after SQLite has closed.
    auto cleanup=qScopeGuard([&]{
        QFile::remove(candidate+"-journal");
        QFile::remove(candidate);
    });
    {
        Worker worker(directory);
        worker.file=candidate;
        if (!worker.open(true) || !worker.save(change) ||
            QJsonDocument::fromJson(worker.load()).object()!=source) return false;
    }
    if (!QFile::rename(candidate,target)) return false;
    cleanup.dismiss();
    return syncDirectory(directory) && atomicFile(marker,"1\n") && syncDirectory(directory);
}
