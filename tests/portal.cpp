#include "transfer.h"
#include "import.h"
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestPicker : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.FileChooser")
public:
    QString path;

    QDBusObjectPath reply(const QVariantMap &options)
    {
        const auto sender = message().service().mid(1).replace('.', '_');
        const auto request = "/org/freedesktop/portal/desktop/request/" + sender + "/" +
                             options["handle_token"].toString();
        QTimer::singleShot(0, this, [this, request] {
            auto signal = QDBusMessage::createSignal(request, "org.freedesktop.portal.Request", "Response");
            signal << uint(path.isEmpty()) << QVariantMap{{"uris", QStringList{QUrl::fromLocalFile(path).toString()}}};
            QDBusConnection::sessionBus().send(signal);
        });
        return QDBusObjectPath(request);
    }
public slots:
    QDBusObjectPath OpenFile(const QString &, const QString &, const QVariantMap &options)
    {
        return reply(options);
    }
    QDBusObjectPath SaveFile(const QString &, const QString &, const QVariantMap &options)
    {
        return reply(options);
    }
};

class TransferTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto bus = QDBusConnection::sessionBus();
        TestPicker picker;
        QVERIFY(bus.registerService("org.freedesktop.portal.Desktop"));
        QVERIFY(bus.registerObject("/org/freedesktop/portal/desktop", &picker, QDBusConnection::ExportAllSlots));
        Transfer transfer;
        QSignalSpy saved(&transfer, &Transfer::exported);
        QSignalSpy read(&transfer, &Transfer::imported);
        QSignalSpy failed(&transfer, &Transfer::failed);
        picker.path = directory.filePath("My Sidebar.json");
        transfer.choose("export", "{\"version\":1,\"spaces\":[\"One\"],\"tabs\":[{\"space\":0,\"url\":\"https://example.org/\"}]}");
        QTRY_VERIFY_WITH_TIMEOUT(!transfer.busy(), 2000);
        QCOMPARE(failed.count(), 0);
        QCOMPARE(saved.count(), 1);
        transfer.choose("import");
        QTRY_VERIFY_WITH_TIMEOUT(!transfer.busy(), 2000);
        QCOMPARE(read.count(), 1);
        QCOMPARE(read.first().first().toList().first().toMap()["url"].toString(), "https://example.org/");
        const QString snapshot = "{\"version\":1,\"spaces\":[\"Studio\"],\"tabs\":[\n            {\"space\":0,\"folder\":\"R&D\",\"title\":\"<Title>\",\"url\":\"https://example.org/?a=1&b=2\"},\n            {\"space\":0,\"title\":\"bad\",\"url\":\"javascript:bad\"}]}";
        for (const auto &format : {"exportMarkdown", "exportHTML"}) {
            picker.path = directory.filePath(format);
            transfer.choose(format, snapshot);
            QTRY_VERIFY_WITH_TIMEOUT(!transfer.busy(), 2000);
            const auto rows = readSidebar(picker.path).tabs;
            QCOMPARE(rows.size(), 1);
            const auto row = rows.first().toMap();
            QCOMPARE(row["url"].toString(), "https://example.org/?a=1&b=2");
            if (QString(format) == "exportHTML") {
                QCOMPARE(row["folder"].toString(), "Studio / R&D");
                QCOMPARE(row["title"].toString(), "<Title>");
            } else {
                QCOMPARE(row["spaceName"].toString(), "Studio");
                QCOMPARE(row["folder"].toString(), "R&D");
            }
        }
        QFile chromium(directory.filePath("Bookmarks"));
        QVERIFY(chromium.open(QIODevice::WriteOnly));
        chromium.write("{\"roots\":{\"bar\":{\"name\":\"Browser\",\"type\":\"folder\",\"children\":[\n            {\"type\":\"url\",\"name\":\"site\",\"url\":\"https://example.org/\"}]}}}");
        chromium.close();
        const auto rows = readSidebar(chromium.fileName()).tabs;
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap()["folder"].toString(), "Browser");
        picker.path.clear();
        transfer.choose("import");
        QTRY_VERIFY_WITH_TIMEOUT(!transfer.busy(), 2000);
        QCOMPARE(read.count(), 1);
        QCOMPARE(failed.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TransferTest)
#include "portal.moc"
