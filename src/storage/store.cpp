#include "store.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QUrl>
#include <QUuid>
#include <sqlite3.h>
#include <memory>
#include <limits>
#include <QScopeGuard>
#include <fcntl.h>
#include <unistd.h>

namespace {
// Only the disposable offline driver supports simulated process loss.
#ifdef CRAMARCHY_STORAGE_FAULT_TESTS
void checkpoint(const char *name) {
    if (qgetenv("CRAMARCHY_TEST_EXIT")==name) ::_exit(86);
    if (qgetenv("CRAMARCHY_TEST_PAUSE")==name) {
        char resume;
        if (::write(STDOUT_FILENO,"!",1)!=1 || ::read(STDIN_FILENO,&resume,1)!=1) ::_exit(87);
    }
}
#else
constexpr void checkpoint(const char *) {}
#endif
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
    bool put(qint64 id, const QByteArray &value, qint64 slot = -1) {
        if (!stmt) return false;
        sqlite3_reset(stmt);
        return (slot<0 || sqlite3_bind_int64(stmt,3,slot)==SQLITE_OK) &&
            sqlite3_bind_int64(stmt,1,id)==SQLITE_OK &&
            sqlite3_bind_blob(stmt,2,value.constData(),value.size(),SQLITE_TRANSIENT)==SQLITE_OK &&
            sqlite3_step(stmt)==SQLITE_DONE;
    }
    bool erase(qint64 id) {
        if (!stmt) return false;
        sqlite3_reset(stmt);
        return sqlite3_bind_int64(stmt,1,id)==SQLITE_OK && step()==SQLITE_DONE;
    }
    bool matches(qint64 id, const QByteArray &key) {
        if (!stmt) return false;
        sqlite3_reset(stmt);
        return sqlite3_bind_int64(stmt,1,id)==SQLITE_OK && step()==SQLITE_ROW && blob()==key;
    }
    int step() { return stmt ? sqlite3_step(stmt) : SQLITE_ERROR; }
    QByteArray blob(int column=0) const {
        return QByteArray(static_cast<const char*>(sqlite3_column_blob(stmt,column)),sqlite3_column_bytes(stmt,column));
    }
    qint64 number(int column=0) const { return sqlite3_column_int64(stmt,column); }
    bool integer(int column) const { return sqlite3_column_type(stmt,column)==SQLITE_INTEGER; }
};
// Numeric slots are permanent engine directories (left, profile-1, ...).
// The ordered keys and legacy indices must agree with the keyed links.
struct Owners {
    QJsonArray profiles, spaces, indices;

    QJsonObject mapping() const {
        QJsonArray links;
        for (qsizetype i=0; i<spaces.size(); ++i)
            links.append(QJsonArray{spaces.at(i), profiles.at(indices.at(i).toInt())});
        return {{"version",1},{"storageKeys",profiles},{"links",links}};
    }

    bool parse(const QJsonObject &state) {
        const auto count=state.value("spaces").toArray().size();
        const auto accounts=qMax<qsizetype>(1,state.value("profiles").toArray().size());
        if (state.contains("historyOwnershipVersion") && state.value("historyOwnershipVersion").toInt()!=1)
            return false;
        if (state.contains("tabOwnershipVersion") && state.value("tabOwnershipVersion").toInt()!=1)
            return false;
        if (state.contains("profileIds") && !state.value("profileIds").isArray()) return false;
        const auto ids=state.value("profileIds").toArray();
        if (ids.size()>count) return false;
        for (qsizetype i=0; i<count; ++i) {
            const auto slot=i>=ids.size() || ids.at(i).isNull() ? 0 : ids.at(i).toInt(-1);
            if (slot<0 || slot>=accounts) return false;
            indices.append(slot);
        }
        const auto keys = [&](const char *field, qsizetype size, QJsonArray &out) {
            if (!state.contains(field)) return true;
            if (!state.value(field).isArray()) return false;
            out=state.value(field).toArray();
            if (out.size()!=size) return false;
            QSet<QString> distinct;
            for (const auto key:out) {
                const auto value=key.toString();
                if (value.trimmed().isEmpty() || distinct.contains(value)) return false;
                distinct.insert(value);
            }
            return true;
        };
        if (!keys("spaceKeys",count,spaces) || !keys("profileKeys",accounts,profiles)) return false;
        if (!state.contains("profileOwnership")) return true;
        const auto map=state.value("profileOwnership").toObject();
        if (map.value("version").toInt()!=1 || spaces.isEmpty() || profiles.isEmpty() ||
            map.value("storageKeys")!=profiles || ids!=indices) return false;
        const auto links=map.value("links").toArray();
        if (links.size()!=count) return false;
        QHash<QString,QString> owners;
        for (const auto value:links) {
            const auto pair=value.toArray();
            if (pair.size()!=2) return false;
            owners.insert(pair.at(0).toString(),pair.at(1).toString());
        }
        for (qsizetype i=0; i<count; ++i)
            if (owners.value(spaces.at(i).toString())!=profiles.at(indices.at(i).toInt()).toString())
                return false;
        return true;
    }

};

int visitSlot(const QJsonObject &visit) {
    return visit.contains("account") ? visit.value("account").toInt(-1) : 0;
}

QString visitKey(const QJsonObject &visit, const QJsonArray &profiles) {
    const auto key=profiles.at(visitSlot(visit)).toString();
    if (visit.contains("profileKey") && visit.value("profileKey")!=key) return {};
    return key;
}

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
    bool cleanupPending = false;
    bool needsSnapshot = false;
    bool live = false;
    bool configured = false;

    int schema = 0;
    Owners persisted;

    bool loadOwners(QJsonObject &state) {
        Owners expected;
        if (!expected.parse(state)) return false;
        if (schema==1) return true;
        Owners rows;
        Statement profiles(db,"SELECT slot,profile_key FROM profile_slots ORDER BY slot");
        int rc;
        while ((rc=profiles.step())==SQLITE_ROW) {
            if (profiles.number()!=rows.profiles.size()) return false;
            const auto key=profiles.blob(1);
            if (!key.isValidUtf8()) return false;
            rows.profiles.append(QString::fromUtf8(key));
        }
        if (rc!=SQLITE_DONE || rows.profiles.size()!=qMax<qsizetype>(1,state.value("profiles").toArray().size()))
            return false;
        Statement spaces(db,"SELECT s.position,s.space_key,p.slot FROM space_profiles s "
                            "LEFT JOIN profile_slots p ON s.profile_key=p.profile_key ORDER BY s.position");
        while ((rc=spaces.step())==SQLITE_ROW) {
            if (spaces.number()!=rows.spaces.size() || !spaces.integer(2)) return false;
            const auto key=spaces.blob(1);
            if (!key.isValidUtf8()) return false;
            rows.spaces.append(QString::fromUtf8(key));
            rows.indices.append(spaces.number(2));
        }
        if (rc!=SQLITE_DONE || rows.indices!=expected.indices ||
            (!expected.spaces.isEmpty() && expected.spaces!=rows.spaces) ||
            (!expected.profiles.isEmpty() && expected.profiles!=rows.profiles)) return false;
        // Untouched legacy metadata is retained exactly for offline rollback.
        // The live browser always gets the same generated keys on every read.
        auto projected=state;
        projected["profileKeys"]=rows.profiles;
        projected["spaceKeys"]=rows.spaces;
        projected["profileIds"]=rows.indices;
        projected["profileOwnership"]=rows.mapping();
        Owners check;
        if (!check.parse(projected)) return false;
        if (live) state=projected;
        persisted=rows;
        return true;
    }

    bool writeOwners(const QJsonObject &state, Owners &next) {
        if (!next.parse(state) || next.indices.isEmpty()) return false;
        if (schema==1) {
            if (!run(db,
                "CREATE TABLE profile_slots(slot INTEGER PRIMARY KEY CHECK(slot>=0),"
                "profile_key BLOB NOT NULL UNIQUE);"
                "CREATE TABLE space_profiles(position INTEGER PRIMARY KEY CHECK(position>=0),"
                "space_key BLOB NOT NULL UNIQUE,profile_key BLOB NOT NULL REFERENCES profile_slots(profile_key));"
                "PRAGMA user_version=2;")) return false;
            // A legacy source may have no IDs at all. Generate once inside
            // this transaction, without altering the original JSON files.
            const auto generate = [](QJsonArray &keys, qsizetype size) {
                if (!keys.isEmpty()) return;
                for (qsizetype i=0; i<size; ++i)
                    keys.append(QUuid::createUuid().toString(QUuid::WithoutBraces));
            };
            generate(next.profiles,qMax<qsizetype>(1,state.value("profiles").toArray().size()));
            generate(next.spaces,next.indices.size());
        }
        // An offline schema 2 or 3 upgrade may still have untouched legacy metadata.
        if (!live && schema>=2) {
            if (next.profiles.isEmpty()) next.profiles=persisted.profiles;
            if (next.spaces.isEmpty()) next.spaces=persisted.spaces;
        }
        if (next.profiles.size()<persisted.profiles.size() || next.spaces.size()!=next.indices.size())
            return false;
        // Never move or recycle an existing cookie directory.
        for (qsizetype i=0; i<persisted.profiles.size(); ++i)
            if (next.profiles.at(i)!=persisted.profiles.at(i)) return false;
        if (next.profiles.size()>persisted.profiles.size()) {
            Statement add(db,"INSERT INTO profile_slots VALUES(?,?)");
            for (qsizetype i=persisted.profiles.size(); i<next.profiles.size(); ++i)
                if (!add.put(i,next.profiles.at(i).toString().toUtf8())) return false;
        }
        if (next.spaces==persisted.spaces && next.indices==persisted.indices) return true;
        if (!run(db,"DELETE FROM space_profiles")) return false;
        Statement link(db,"INSERT INTO space_profiles VALUES(?1,?2,"
                          "(SELECT profile_key FROM profile_slots WHERE slot=?3))");
        for (qsizetype i=0; i<next.spaces.size(); ++i)
            if (!link.put(i,next.spaces.at(i).toString().toUtf8(),next.indices.at(i).toInt())) return false;
        return true;
    }

    bool journal(bool wal) {
        Statement mode(db,wal ? "PRAGMA journal_mode=WAL" : "PRAGMA journal_mode=DELETE");
        return mode.step()==SQLITE_ROW && mode.blob()==(wal ? "wal" : "delete") &&
               mode.step()==SQLITE_DONE;
    }
    bool truncate() {
        return db && sqlite3_wal_checkpoint_v2(db,"main",SQLITE_CHECKPOINT_TRUNCATE,
                                               nullptr,nullptr)==SQLITE_OK;
    }
    // The clear and the cleanup obligation commit together. A pinned reader
    // may keep the old WAL alive after the logical deletion has succeeded.
    bool finishCleanup() {
        if (!db || failed) return false;
        if (schema<6) return true;
        Statement pending(db,"SELECT id FROM privacy_cleanup");
        const auto rc=pending.step();
        if (rc==SQLITE_DONE) return true;
        if (rc!=SQLITE_ROW || pending.number()!=1 || pending.step()!=SQLITE_DONE) return false;
        const auto directory=QFileInfo(file).absolutePath();
        const auto path=directory+"/sidebar.json";
        bool removed=true;
        for (const auto &copy:{path,path+".bak"}) {
            if ((QFile::exists(copy) || QFileInfo(copy).isSymLink()) && !QFile::remove(copy)) removed=false;
            checkpoint(copy==path ? "cleanup-primary" : "cleanup-backup");
        }
        if (!truncate() || !removed || !syncDirectory(directory)) return false;
        if (!run(db,"DELETE FROM privacy_cleanup")) return false;
        // Only the marker changed since the successful privacy checkpoint.
        truncate();
        return true;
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
        const QFileInfo database(file);
        if (database.isSymLink() || !database.isFile()) return false;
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
        if (version.step()!=SQLITE_ROW) return false;
        schema=int(version.number());
        if (schema<1 || schema>6) return false;
        if (version.step()!=SQLITE_DONE || !run(db,"PRAGMA foreign_keys=ON")) return false;
        return inspect || run(db,"PRAGMA synchronous=FULL; PRAGMA secure_delete=ON;");
    }
    // The numeric space is a checked compatibility mirror. One ID may
    // belong to exactly one collection, including during restore and close.
    bool loadItemOwners(QJsonObject &state, QJsonArray &tabs, QJsonArray &archive) {
        if (schema<3) return true;
        const bool project=live || state.contains("tabOwnershipVersion");
        Statement rows(db,"SELECT id,archived,space_key FROM item_spaces");
        QHash<qint64,QPair<int,QByteArray>> links;
        int rc;
        while ((rc=rows.step())==SQLITE_ROW) {
            if (!rows.integer(1) || rows.number(1)<0 || rows.number(1)>1) return false;
            links.insert(rows.number(),{int(rows.number(1)),rows.blob(2)});
        }
        if (rc!=SQLITE_DONE || links.size()!=tabs.size()+archive.size()) return false;
        for (auto collection : {&tabs,&archive}) {
            for (qsizetype i=0; i<collection->size(); ++i) {
                auto item=collection->at(i).toObject();
                const auto link=links.take(item.value("id").toInteger());
                const auto key=persisted.spaces.at(item.value("space").toInt(-1)).toString();
                if (key.isEmpty() || link.first!=(collection==&archive) || link.second!=key.toUtf8() ||
                    (item.contains("spaceKey") && item.value("spaceKey")!=key)) return false;
                if (project) {
                    item["spaceKey"]=key;
                    collection->replace(i,item);
                }
            }
        }
        if (live) state["tabOwnershipVersion"]=1;
        return links.isEmpty();
    }

    bool writeItemOwners(const Change &change, const Owners &next,
                         const QJsonArray &tabs, const QJsonArray &archive) {
        if (schema<3) {
            if (change.tabs.isEmpty() || change.archive.isEmpty() || !run(db,
                "CREATE TABLE item_spaces(id INTEGER PRIMARY KEY CHECK(id>0),"
                "archived INTEGER NOT NULL CHECK(archived IN (0,1)),"
                "space_key BLOB NOT NULL REFERENCES space_profiles(space_key) DEFERRABLE INITIALLY DEFERRED);"
                "CREATE INDEX item_collection ON item_spaces(archived,id);"
                "PRAGMA user_version=3;")) return false;
        }
        // A merge can omit the archive only if every stored archived
        // owner keeps its position. Verify this independently of the UI.
        if (persisted.spaces!=next.spaces && (change.tabs.isEmpty() || change.archive.isEmpty())) {
            QSet<QByteArray> stable;
            for (qsizetype i=0; i<persisted.spaces.size(); ++i)
                if (persisted.spaces.at(i)==next.spaces.at(i))
                    stable.insert(persisted.spaces.at(i).toString().toUtf8());
            if (stable.size()!=persisted.spaces.size()) {
                if (change.tabs.isEmpty()) return false;
                Statement owners(db,"SELECT DISTINCT space_key FROM item_spaces WHERE archived=1");
                int rc;
                while ((rc=owners.step())==SQLITE_ROW)
                    if (!stable.contains(owners.blob())) return false;
                if (rc!=SQLITE_DONE) return false;
            }
        }
        const auto keyFor = [&](const QJsonObject &item) {
            const auto key=next.spaces.at(item.value("space").toInt(-1)).toString();
            if (item.contains("spaceKey") && item.value("spaceKey")!=key) return QByteArray{};
            return key.toUtf8();
        };
        if (change.moveId && (change.updates.isEmpty() || change.fromSpace.isEmpty() ||
            !change.archive.isEmpty() || change.clear)) return false;
        if (!change.updates.isEmpty()) {
            // Only the explicit move target may cross spaces. Verify its
            // original key in this transaction before changing its owner.
            if (!change.tabs.isEmpty()) return false;
            bool moved=false;
            Statement check(db,"SELECT space_key FROM item_spaces WHERE id=? AND archived=0");
            for (const auto value:tabs) {
                const auto item=value.toObject();
                const auto key=keyFor(item);
                const auto id=item.value("id").toInteger();
                if (key.isEmpty() || id<=0) return false;
                if (id==change.moveId) {
                    if (!check.matches(id,change.fromSpace)) return false;
                    Statement relink(db,"UPDATE item_spaces SET space_key=?2 WHERE id=?1 AND archived=0");
                    if (!relink.put(id,key) || sqlite3_changes(db)!=1) return false;
                    moved=true;
                } else if (!check.matches(id,key)) return false;
            }
            if (change.moveId && !moved) return false;
        }
        if (change.tabs.isEmpty() && change.archive.isEmpty()) return true;

        // Compare only supplied collections. Reordering spaces changes the
        // mirror but need not rewrite thousands of unchanged ownership rows.
        QHash<qint64,QPair<int,QByteArray>> desired;
        for (auto data : {&tabs,&archive}) {
            if (data==&tabs && change.tabs.isEmpty()) continue;
            for (const auto value:*data) {
                const auto item=value.toObject();
                const auto id=item.value("id").toInteger();
                const auto key=keyFor(item);
                if (id<=0 || key.isEmpty() || desired.contains(id)) return false;
                desired.insert(id,{int(data==&archive),key});
            }
        }
        Statement rows(db,change.tabs.isEmpty() ?
            "SELECT id,archived,space_key FROM item_spaces WHERE archived=1" : change.archive.isEmpty() ?
            "SELECT id,archived,space_key FROM item_spaces WHERE archived=0" :
            "SELECT id,archived,space_key FROM item_spaces");
        QList<qint64> removed;
        int rc;
        while ((rc=rows.step())==SQLITE_ROW) {
            const auto found=desired.constFind(rows.number());
            if (found!=desired.cend() && found->first==rows.number(1) && found->second==rows.blob(2))
                desired.erase(found);
            else removed.append(rows.number());
        }
        if (rc!=SQLITE_DONE) return false;
        Statement removeLink(db,"DELETE FROM item_spaces WHERE id=?");
        for (const auto id:removed) if (!removeLink.erase(id)) return false;
        Statement insert(db,"INSERT INTO item_spaces(id,space_key,archived) VALUES(?,?,?)");
        for (auto it=desired.cbegin(); it!=desired.cend(); ++it)
            if (!insert.put(it.key(),it->second,it->first)) return false;
        return true;
    }

    // History belongs to the account that visited the page, even when
    // that account no longer owns a space. URLs are not account identifiers.
    bool loadHistoryOwners(QJsonObject &state, QJsonArray &history) {
        if (schema<4) return true;
        const bool project=live || state.contains("historyOwnershipVersion");
        Statement rows(db,"SELECT position,profile_key FROM history_profiles ORDER BY position");
        for (qsizetype i=0; i<history.size(); ++i) {
            auto visit=history.at(i).toObject();
            const auto key=visitKey(visit,persisted.profiles);
            if (key.isEmpty() || rows.step()!=SQLITE_ROW || rows.number()!=i ||
                rows.blob(1)!=key.toUtf8()) return false;
            if (project) {
                visit["profileKey"]=key;
                history.replace(i,visit);
            }
        }
        if (live) state["historyOwnershipVersion"]=1;
        return rows.step()==SQLITE_DONE;
    }

    bool loadHistory(QJsonArray &history) {
        // An unreadable cleanup obligation must not look like a clean database.
        Statement pending(db,"SELECT id FROM privacy_cleanup");
        const int status=pending.step();
        if (status!=SQLITE_DONE && (status!=SQLITE_ROW || pending.number()!=1 ||
            pending.step()!=SQLITE_DONE)) return false;
        cleanupPending=status==SQLITE_ROW;
        Statement rows(db,"SELECT position,data FROM history_entries ORDER BY position");
        int rc;
        while ((rc=rows.step())==SQLITE_ROW) {
            if (rows.number()!=history.size()) return false;
            const auto visit=QJsonDocument::fromJson(rows.blob(1));
            if (!visit.isObject()) return false;
            history.append(visit.object());
        }
        return rc==SQLITE_DONE;
    }

    bool writeHistory(const QByteArray &data, const Owners &next) {
        if (schema<4) {
            if (data.isEmpty() || !run(db,
                "CREATE TABLE history_profiles(position INTEGER PRIMARY KEY CHECK(position>=0),"
                "profile_key BLOB NOT NULL REFERENCES profile_slots(profile_key));"
                "CREATE INDEX history_by_profile ON history_profiles(profile_key,position);"
                "PRAGMA user_version=4;")) return false;
        }
        if (schema<6 && (data.isEmpty() || !run(db,
            "CREATE TABLE history_entries(position INTEGER PRIMARY KEY REFERENCES "
            "history_profiles(position) ON DELETE CASCADE,data BLOB NOT NULL);"
            "CREATE TABLE privacy_cleanup(id INTEGER PRIMARY KEY CHECK(id=1));"
            "DELETE FROM sections WHERE kind=3; PRAGMA user_version=6;"))) return false;
        if (data.isEmpty()) return true;
        const auto doc=QJsonDocument::fromJson(data);
        if (!doc.isArray()) return false;
        const auto history=doc.array();
        Statement put(db,"INSERT INTO history_profiles VALUES(?,?) ON CONFLICT(position) "
                         "DO UPDATE SET profile_key=excluded.profile_key WHERE profile_key<>excluded.profile_key");
        Statement entry(db,"INSERT INTO history_entries VALUES(?,?) ON CONFLICT(position) "
                           "DO UPDATE SET data=excluded.data WHERE data<>excluded.data");
        for (qsizetype i=0; i<history.size(); ++i) {
            const auto visit=history.at(i).toObject();
            const auto key=visitKey(visit,next.profiles);
            if (key.isEmpty() || !visit.value("title").isString() || !safeAddress(visit.value("url").toString()) ||
                !put.put(i,key.toUtf8()) || !entry.put(i,json(visit))) return false;
        }
        Statement trim(db,"DELETE FROM history_profiles WHERE position>=?");
        return trim.erase(history.size());
    }

    bool loadArchive(QJsonArray &archive) {
        Statement rows(db,"SELECT id,data,rank FROM archived_tabs ORDER BY rank DESC");
        int rc;
        while ((rc=rows.step())==SQLITE_ROW) {
            const auto item=QJsonDocument::fromJson(rows.blob(1)).object();
            if (!rows.integer(2) || rows.number(2)<=0 ||
                item.value("id").toInteger()!=rows.number()) return false;
            archive.append(item);
        }
        return rc==SQLITE_DONE;
    }

    // Remove restored or evicted IDs before reconciling open owners. A
    // stale edit must fail the entire checkpoint, including renderer release.
    bool removeArchived(const QJsonObject &edit) {
        if (!edit.value("remove").isArray() || !edit.value("prepend").isArray()) return false;
        Statement size(db,"SELECT count(*) FROM archived_tabs");
        if (size.step()!=SQLITE_ROW || size.number()!=edit.value("count").toInteger(-1)) return false;
        Statement item(db,"DELETE FROM archived_tabs WHERE id=?");
        Statement link(db,"DELETE FROM item_spaces WHERE id=? AND archived=1");
        for (const auto value:edit.value("remove").toArray()) {
            const auto id=value.toInteger();
            if (id<=0 || !item.erase(id) || sqlite3_changes(db)!=1 ||
                !link.erase(id) || sqlite3_changes(db)!=1) return false;
        }
        return true;
    }

    bool prependArchived(const QJsonArray &items, const Owners &next) {
        if (items.isEmpty()) return true;
        Statement top(db,"SELECT coalesce(max(rank),0) FROM archived_tabs");
        if (top.step()!=SQLITE_ROW || top.number()>std::numeric_limits<qint64>::max()-items.size())
            return false;
        auto rank=top.number()+items.size();
        Statement link(db,"INSERT INTO item_spaces(id,space_key,archived) VALUES(?,?,1)");
        Statement insert(db,"INSERT INTO archived_tabs(id,data,rank) VALUES(?,?,?)");
        for (const auto value:items) {
            const auto item=value.toObject();
            const auto id=item.value("id").toInteger();
            const auto key=next.spaces.at(item.value("space").toInt(-1)).toString();
            if (id<=0 || key.isEmpty() || (item.contains("spaceKey") && item.value("spaceKey")!=key) ||
                !link.put(id,key.toUtf8()) || !insert.put(id,json(item),rank--)) return false;
        }
        return true;
    }

    bool writeArchive(const QJsonArray &items, bool keyed) {
        if (schema<5) {
            if (!run(db,
                "CREATE TABLE archived_tabs(id INTEGER PRIMARY KEY REFERENCES item_spaces(id) "
                "DEFERRABLE INITIALLY DEFERRED,data BLOB NOT NULL,"
                "rank INTEGER NOT NULL UNIQUE CHECK(rank>0));"
                "DELETE FROM sections WHERE kind=2; PRAGMA user_version=5;")) return false;
        }
        if (items.isEmpty()) return run(db,"DELETE FROM archived_tabs");

        // New entries prepend. Preserve gaps after restore and expiry so
        // unaffected entries keep their ranks, even in a large archive.
        struct Entry { qint64 rank; QByteArray payload; };
        QHash<qint64,Entry> old;
        Statement rows(db,"SELECT id,data,rank FROM archived_tabs");
        qint64 highest=0;
        int rc;
        while ((rc=rows.step())==SQLITE_ROW) {
            highest=qMax(highest,rows.number(2));
            old.insert(rows.number(),{rows.number(2),rows.blob(1)});
        }
        if (rc!=SQLITE_DONE) return false;
        bool rebuild=highest>std::numeric_limits<qint64>::max()-items.size();
        qint64 previous=0;
        qsizetype added=0;
        QSet<qint64> keep;
        for (const auto value:items) {
            const auto id=value.toObject().value("id").toInteger();
            if (id<=0 || keep.contains(id)) return false;
            keep.insert(id);
            const auto found=old.constFind(id);
            if (found==old.cend()) {
                if (previous) rebuild=true;
                ++added;
            } else {
                if (previous && previous<=found->rank) rebuild=true;
                previous=found->rank;
            }
        }
        // An arbitrary imported reorder or exhausted rank space needs a
        // fresh ordering. The enclosing transaction protects the old list.
        if (rebuild) {
            if (!run(db,"DELETE FROM archived_tabs")) return false;
            old.clear();
            highest=0;
            added=items.size();
        } else {
            Statement remove(db,"DELETE FROM archived_tabs WHERE id=?");
            for (auto it=old.cbegin(); it!=old.cend(); ++it)
                if (!keep.contains(it.key()) && !remove.erase(it.key())) return false;
        }
        Statement insert(db,"INSERT INTO archived_tabs(id,data,rank) VALUES(?,?,?)");
        Statement update(db,"UPDATE archived_tabs SET data=?2 WHERE id=?1");
        for (const auto value:items) {
            const auto id=value.toObject().value("id").toInteger();
            auto item=value.toObject();
            // The checked key is already in item_spaces. Reconstruct it on
            // export so the first browser edit need not rewrite imported rows.
            if (keyed) item.remove("spaceKey");
            const auto payload=json(item);
            const auto found=old.constFind(id);
            if (found==old.cend()) {
                if (!insert.put(id,payload,highest+added--)) return false;
            } else if (found->payload!=payload && !update.put(id,payload)) return false;
        }
        return true;
    }

    QByteArray load() {
        if (!open(false)) { failed=true; return {}; }
        Statement check(db,"PRAGMA quick_check");
        if (check.step()!=SQLITE_ROW || check.blob()!="ok") return {};
        QJsonObject state;
        QJsonArray order, archive, history;
        Statement parts(db,"SELECT kind,data FROM sections ORDER BY kind");
        for (int key=0;key<4;++key) {
            if (schema>=6 && key==3) {
                if (!loadHistory(history)) return {};
                continue;
            }
            if (schema>=5 && key==2) {
                if (!loadArchive(archive)) return {};
                continue;
            }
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
        if (parts.step()!=SQLITE_DONE || !loadOwners(state)) return {};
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
        if (!loadItemOwners(state,tabs,archive) || !loadHistoryOwners(state,history)) return {};
        state["tabs"]=tabs;
        state["archive"]=archive;
        state["history"]=history;
        return json(state);
    }
    bool apply(const Change &change, const QJsonArray &tabs) {
        Statement section(db, "INSERT INTO sections VALUES(?,?) ON CONFLICT(kind) DO UPDATE SET data=excluded.data WHERE data<>excluded.data");
        if (!section.put(0,change.metadata)) return false;
        if (change.clear && !run(db,"INSERT OR IGNORE INTO privacy_cleanup VALUES(1)")) return false;
        const bool full = !change.tabs.isEmpty();
        if (!full && change.updates.isEmpty()) return true;
        Statement update(db,full ?
            "INSERT INTO tabs VALUES(?,?) ON CONFLICT(id) DO UPDATE SET data=excluded.data WHERE data<>excluded.data" :
            "UPDATE tabs SET data=?2 WHERE id=?1");
        QJsonArray order;
        QSet<qint64> ids;
        for (auto item:tabs) {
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
        if (failed || !db || (schema<5 && change.archive.isEmpty())) return false;
        // Decode once before taking the writer lock. An omitted collection
        // is unchanged, while an explicit empty array is a clear operation.
        const auto metadata=QJsonDocument::fromJson(change.metadata).object();
        const auto decode=[](const QByteArray &data, QJsonArray &out) {
            if (data.isEmpty()) return true;
            const auto doc=QJsonDocument::fromJson(data);
            if (!doc.isArray()) return false;
            out=doc.array();
            return true;
        };
        QJsonArray tabs,archive;
        if (!decode(change.tabs.isEmpty() ? change.updates : change.tabs,tabs) ||
            !decode(change.archive,archive) || !configureWriter() || !run(db,"BEGIN IMMEDIATE")) return false;
        const bool incremental=!change.archiveEdit.isEmpty();
        const auto edit=incremental ? QJsonDocument::fromJson(change.archiveEdit).object() : QJsonObject{};
        Owners next;
        if (writeOwners(metadata,next) &&
            (!incremental || (schema>=6 && !change.clear && !change.tabs.isEmpty() &&
                change.archive.isEmpty() && removeArchived(edit))) &&
            writeItemOwners(change,next,tabs,archive) &&
            (!incremental || prependArchived(edit.value("prepend").toArray(),next)) &&
            (change.archive.isEmpty() || writeArchive(archive,metadata.contains("tabOwnershipVersion"))) &&
            writeHistory(change.history,next) && apply(change,tabs) && run(db,"COMMIT")) {
            persisted=next;
            schema=6;
            return true;
        }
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
bool Store::finishCleanup() {
    bool ok=false;
    QMetaObject::invokeMethod(worker,[&]{ok=worker->finishCleanup();},Qt::BlockingQueuedConnection);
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
        lastWriteOk=worker->save(change);
        pending=false;
        emit writeDrained();
    },Qt::QueuedConnection);
    if (!queued) pending=false;
    return queued;
}
bool Store::waitForWrite() {
    // The owner serializes submissions. The worker publishes its result
    // before clearing pending, or the barrier waits for it to finish.
    if (busy()) QMetaObject::invokeMethod(worker, []{}, Qt::BlockingQueuedConnection);
    return lastWriteOk;
}
bool Store::active(const QString &dir) {
    const QFileInfo marker(dir+"/storage.sqlite");
    return marker.exists() || marker.isSymLink();
}

bool Store::validMarker(const QString &directory) {
    const QFileInfo marker(directory+"/storage.sqlite");
    return !marker.isSymLink() && marker.isFile() && marker.size()==2 &&
           readFile(marker.filePath())=="1\n";
}

Store::Inspection Store::inspect(const QString &directory) {
    Worker worker(directory);
    if (!validMarker(directory)) return Inspection::Invalid;
    if (!worker.open(false,true))
        return worker.schema>6 ? Inspection::UnsupportedSchema : Inspection::Invalid;
    if (!valid(worker.load())) return Inspection::Invalid;
    return worker.cleanupPending ? Inspection::CleanupPending : Inspection::Healthy;
}

namespace {
bool validOwnership(const QJsonObject &state, bool checkPayload=false) {
    Owners owners;
    if (!owners.parse(state)) return false;
    const bool keyed=state.contains("tabOwnershipVersion");
    if (keyed && owners.spaces.isEmpty()) return false;
    if (state.contains("profiles") && state.value("profiles").toArray().isEmpty()) return false;
    if (state.contains("history") && !state.value("history").isArray()) return false;
    if (state.contains("space")) {
        const auto active=state.value("space").toInt(-1);
        if (active<0 || active>=owners.indices.size()) return false;
    }
    const auto next=state.value("nextId").toInteger();
    if (next>2147483647LL) return false;
    QSet<qint64> ids;
    for (auto field:{"tabs","archive"}) {
        for (auto value:state.value(field).toArray()) {
            const auto item=value.toObject();
            const auto id=item.value("id").toInteger();
            const int pos=item.value("space").toInt(-1);
            if (pos<0 || pos>=owners.indices.size() || id<=0 || id>=next || ids.contains(id)) return false;
            if (checkPayload && (!item.value("title").isString() || !item.value("folder").isString() ||
                !item.value("favorite").isBool() || !item.value("visited").isDouble() ||
                !safeAddress(item.value("url").toString()) || !item.value("home").isString() ||
                (!item.value("home").toString().isEmpty() && !safeAddress(item.value("home").toString()))))
                return false;
            if ((keyed || item.contains("spaceKey")) &&
                (owners.spaces.isEmpty() || item.value("spaceKey")!=owners.spaces.at(pos))) return false;
            ids.insert(id);
        }
        if (QByteArrayView(field)=="tabs" && state.contains("tabs") &&
            !ids.contains(state.value("selectedId").toInteger())) return false;
    }
    const auto accounts=qMax<qsizetype>(1,state.value("profiles").toArray().size());
    const bool keyedHistory=state.contains("historyOwnershipVersion");
    if (keyedHistory && (owners.profiles.isEmpty() || !state.value("history").isArray())) return false;
    for (const auto entry:state.value("history").toArray()) {
        const auto visit=entry.toObject();
        const int account=visitSlot(visit);
        if (keyedHistory && !visit.contains("profileKey")) return false;
        if (visit.contains("profileKey") && visitKey(visit,owners.profiles).isEmpty()) return false;
        if (account<0 || account>=accounts || !visit.value("title").isString() ||
            !safeAddress(visit.value("url").toString())) return false;
    }
    return true;
}
}

// 1.3.2 rewrites the root from a fixed field list, but retains unknown fields
// on individual tabs and visits. After downgrade those orphaned keys can be
// stale. Only a wholly positional v1 file may discard them, never SQLite rows
// or a session with even a partial declaration of keyed ownership.
QByteArray Store::importJson(const QByteArray &bytes) {
    if (!bytes.contains("spaceKey") && !bytes.contains("profileKey")) return bytes;
    auto state=QJsonDocument::fromJson(bytes).object();
    if (state.value("version").toInt()!=1) return bytes;
    for (auto field:{"spaceKeys","profileKeys","profileOwnership","tabOwnershipVersion","historyOwnershipVersion"})
        if (state.contains(field)) return bytes;
    bool changed=false;
    for (auto field:{"tabs","archive","history"}) {
        const auto key=QByteArrayView(field)=="history" ? "profileKey" : "spaceKey";
        auto rows=state.value(field).toArray();
        for (qsizetype i=0; i<rows.size(); ++i) {
            auto row=rows.at(i).toObject();
            if (!row.contains(key)) continue;
            if (row.value(key).toString().trimmed().isEmpty()) return bytes;
            row.remove(key);
            rows[i]=row;
            changed=true;
        }
        if (state.value(field).isArray()) state[field]=rows;
    }
    if (!changed) return bytes;
    const auto normalized=json(state);
    return valid(normalized) ? normalized : bytes;
}

// A conflicting account mapping is not a torn write. Never activate an
// older backup automatically when ownership in a parseable file is unclear.
bool Store::blocksFallback(const QByteArray &bytes) {
    const auto state=QJsonDocument::fromJson(bytes).object();
    return (state.contains("version") && state.value("version").toInt(-1)!=1) ||
           !validOwnership(state);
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
        (state.contains("history") && !state.value("history").isArray())) return false;
    for (auto name:spaces) if (name.toString().isEmpty()) return false;
    for (auto name:profiles) if (name.toString().trimmed().isEmpty()) return false;
    return validOwnership(state,true);
}

// Only the offline CLI can activate or roll back a database. The marker is
// written last. A failed or interrupted migration leaves JSON authoritative.
bool Store::migrate(const QString &directory, bool rollback) {
    const auto path=directory+"/sidebar.json", marker=directory+"/storage.sqlite";
    QLockFile lock(path+".lock");
    if (!lock.tryLock()) return false;
    if (active(directory)) {
        if (!validMarker(directory)) return false;
        QByteArray data;
        {
            Worker worker(directory);
            data=worker.load();
            if (!valid(data)) return false;
            if (!rollback) {
                if (worker.schema==6) return true;
                auto metadata=QJsonDocument::fromJson(data).object();
                Change upgrade;
                upgrade.tabs=json(metadata.take("tabs"));
                upgrade.archive=json(metadata.take("archive"));
                upgrade.history=json(metadata.take("history"));
                upgrade.metadata=json(metadata);
                return worker.save(upgrade);
            }
            // Do not switch authority while a WAL reader pins committed pages.
            if (!worker.finishCleanup() || !worker.truncate() || !worker.journal(false)) return false;
        }
        // QSaveFile follows symlinks. Check both destinations before replacing either.
        const QFileInfo primary(path), backup(path+".bak");
        for (const auto &copy:{primary,backup})
            if (copy.isSymLink() || (copy.exists() && !copy.isFile())) return false;
        if (!atomicFile(path,data) || readFile(path)!=data) return false;
        checkpoint("export-primary");
        // Never reactivate a fallback that predates changes made in SQLite.
        if (backup.exists() && (!atomicFile(backup.filePath(),data) || readFile(backup.filePath())!=data)) return false;
        checkpoint("export-backup");
        if (!syncDirectory(directory) || !QFile::remove(marker) || !syncDirectory(directory)) return false;
        checkpoint("marker-removed");
        return QFile::remove(directory+"/browser.db") && syncDirectory(directory);
    }
    if (rollback) return false;
    auto data=importJson(readFile(path));
    // A versioned primary from a newer build must never be replaced by a stale backup.
    if (blocksFallback(data)) return false;
    if (!valid(data)) data=importJson(readFile(path+".bak"));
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
            if (QFile::exists(base+suffix) || QFileInfo(base+suffix).isSymLink()) return false;
    QFile fresh(candidate);
    if (!fresh.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
    fresh.close();
    checkpoint("created");
    // Remove only the candidate this invocation created, after SQLite has closed.
    auto cleanup=qScopeGuard([&]{
        QFile::remove(candidate+"-journal");
        QFile::remove(candidate);
    });
    {
        Worker worker(directory);
        worker.file=candidate;
        if (!worker.open(true)) return false;
#ifdef CRAMARCHY_STORAGE_FAULT_TESTS
        // SQLite clamps this to the current page count. The next table allocation
        // fails with SQLITE_FULL without consuming any free space on the host.
        if (qEnvironmentVariableIsSet("CRAMARCHY_TEST_PAGE_LIMIT") &&
            !run(worker.db,"PRAGMA max_page_count=1")) return false;
#endif
        if (!worker.save(change) || QJsonDocument::fromJson(worker.load()).object()!=source) return false;
    }
    checkpoint("verified");
    if (!QFile::rename(candidate,target)) return false;
    cleanup.dismiss();
    if (!syncDirectory(directory)) return false;
    checkpoint("renamed");
    if (!atomicFile(marker,"1\n") || !syncDirectory(directory)) return false;
    checkpoint("activated");
    return true;
}
