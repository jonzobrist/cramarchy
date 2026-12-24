#include "browserwindow.h"
#include <sqlite3.h>
#include "import.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QFile>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QSemaphore>
#include <QtConcurrentRun>
#include <QTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QSignalSpy>
#include <QWebEngineExtensionInfo>
#include <QWebEngineExtensionManager>
#include <QTemporaryDir>
#include <QtWebEngineQuick>
#include <sys/syscall.h>
#include <unistd.h>
#include <csignal>

class BrowserTest : public QObject {
    Q_OBJECT
    static QQuickItem *visibleItem(QQuickItem *parent, const QString &name)
    {
        if (!parent->isVisible()) return nullptr;
        if (parent->objectName()==name) return parent;
        for (auto child : parent->childItems())
            if (auto item=visibleItem(child,name)) return item;
        return nullptr;
    }

    static bool readyForKeys(QQuickWindow *window)
    {
        if (!QTest::qWaitForWindowExposed(window))
            return false;
        window->requestActivate();
        return QTest::qWaitFor([window] { return window->isActive() && window->activeFocusItem(); });
    }

    static QVariant evaluate(QObject *window, const QString &code)
    {
        QQmlExpression expression(qmlContext(window), window, code);
        const auto result = expression.evaluate();
        if (expression.hasError())
            QTest::qFail(qPrintable(expression.error().toString()), __FILE__, __LINE__);
        return result;
    }

private slots:
    void init()
    {
        Session session;
        QVERIFY(session.clearBackup());
        QVERIFY(session.save(""));
    }

    void browserMenuNavigation()
    {
        BrowserWindow browser;
        auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(window && readyForKeys(window));
        evaluate(window, "mainMenu.popup(20,20)");
        QTRY_VERIFY(evaluate(window, "mainMenu.opened").toBool());
        QCOMPARE(evaluate(window, "mainMenu.itemAt(0).keys").toString(), "Ctrl+T");
        QVERIFY(evaluate(window, "mainMenu.height <= height").toBool());
        evaluate(window, "mainMenu.currentIndex = 7");
        QTest::keyClick(window, Qt::Key_Right);
        QTRY_VERIFY(evaluate(window, "mainMenu.menuAt(7).opened").toBool());
        QTest::keyClick(window, Qt::Key_Left);
        QTRY_VERIFY(!evaluate(window, "mainMenu.menuAt(7).visible").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!evaluate(window, "mainMenu.visible").toBool());
    }

    void messageSurfaces()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        if (qEnvironmentVariableIsSet("CRAMARCHY_MESSAGE_DESKTOP"))
            browser.theme.setCyberpunk(false);
        w->resize(720, 570);
        evaluate(w, "left.editAddress()");
        QTRY_VERIFY(evaluate(w, "left.editingAddress").toBool());
        QPointer<QQuickItem> before = w->activeFocusItem();
        evaluate(w, "pdfFinished('/tmp/test.pdf', true)");
        QTRY_VERIFY(evaluate(w, "notice.opened && !!notice.callback").toBool());
        QCOMPARE(w->activeFocusItem(), before.data());
        QVERIFY(evaluate(w, "notice.x >= 0 && notice.x + notice.width <= width").toBool());
        const auto prefix = qEnvironmentVariable("CRAMARCHY_MESSAGE_SHOTS");
        if (!prefix.isEmpty()) QVERIFY(w->grabWindow().save(prefix + "-toast.png"));
        evaluate(w, "notice.post('Copy failed',true); notice.post('Copy failed',true)");
        QVERIFY(evaluate(w, "notice.failure && !notice.callback && notice.message === 'Copy failed'").toBool());
        evaluate(w, "notice.close(); saveFailed = true");
        QTRY_VERIFY(evaluate(w, "!notice.visible && sessionBanner.visible").toBool());
        evaluate(w, "erase.open()");
        QTRY_VERIFY(evaluate(w, "erase.opened && erase.activeFocus").toBool());
        QTRY_COMPARE(w->activeFocusItem()->property("text").toString(), "Cancel");
        if (!prefix.isEmpty()) {
            QTest::qWait(150);
            QVERIFY(w->grabWindow().save(prefix + "-dialog.png"));
        }
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!evaluate(w, "erase.visible").toBool());
        QVERIFY(before);
        QTRY_COMPARE(w->activeFocusItem(), before.data());
        evaluate(w, "saveFailed = false");
        QVERIFY(!evaluate(w, "sessionBanner.visible").toBool());
        evaluate(w, "newTab('http://127.0.0.1:1/undo')");
        const auto tab = w->property("selectedId");
        QVERIFY(evaluate(w, "closeTab(current).ok && !!notice.callback").toBool());
        evaluate(w, "notice.callback()");
        QCOMPARE(w->property("selectedId"), tab);
        QVERIFY(evaluate(w, "archive.length === 0").toBool());
    }

    void skinRoundTrip()
    {
        {
            BrowserWindow browser;
            auto window = browser.engine.rootObjects().value(0);
            QVERIFY(window);
            QVERIFY(browser.theme.cyberpunk());
            auto picker = window->findChild<QObject *>("skinPicker");
            QVERIFY(picker);
            QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 1)));
            QVERIFY(!browser.theme.cyberpunk());
            QVERIFY(window->property("desktopColors").toBool());
            QVERIFY(QMetaObject::invokeMethod(picker, "activated", Q_ARG(int, 2)));
            QVERIFY(!window->property("desktopColors").toBool());
            QVERIFY(!window->property("saveFailed").toBool());
        }
        BrowserWindow restored;
        auto window = restored.engine.rootObjects().value(0);
        QVERIFY(window);
        QCOMPARE(window->property("skin").toString(), QStringLiteral("spaces"));
        QVERIFY(!restored.theme.cyberpunk());
    }

    void sidebarRoundTrip()
    {
        {
            BrowserWindow browser;
            auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(window);
            QVERIFY(readyForKeys(window));
            QCOMPARE(browser.session.destination("two words & more"),
                     "https://duckduckgo.com/?q=two%20words%20%26%20more");
            QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
            auto query = window->findChild<QQuickItem *>("query");
            QVERIFY(query);
            QTRY_VERIFY(query->hasActiveFocus());
            query->setProperty("text", "http://127.0.0.1:1/home");
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_COMPARE(evaluate(window, "tabs.length").toInt(), 2);
            QTest::keyClick(window, Qt::Key_D, Qt::ControlModifier);
            QCOMPARE(evaluate(window, "current.home").toString(), "http://127.0.0.1:1/home");
            evaluate(window, "left.navigate('http://127.0.0.1:1/away')");
            QTRY_COMPARE(evaluate(window, "current.url").toString(), "http://127.0.0.1:1/away");
            evaluate(window, "naming.start(current)");
            evaluate(window, "nameField.text = 'Work'");
            evaluate(window, "naming.accept()");
            evaluate(window, "naming.start(null)");
            evaluate(window, "nameField.text = 'Research'");
            evaluate(window, "naming.accept()");
            QCOMPARE(evaluate(window, "space").toInt(), 1);
            evaluate(window, "newTab('http://127.0.0.1:1/recent')");
            evaluate(window, "closeTab(current)");
            QCOMPARE(evaluate(window, "archive.length").toInt(), 1);
            evaluate(window, "restoreTab()");
            evaluate(window, "tabs[0].visited = 0");
            evaluate(window, "save()");
            QVERIFY(!window->property("saveFailed").toBool());
        }
        BrowserWindow restored;
        auto window = restored.engine.rootObjects().value(0);
        QVERIFY(window);
        QCOMPARE(evaluate(window, "spaces[space]").toString(), "Research");
        QCOMPARE(evaluate(window, "current.url").toString(), "http://127.0.0.1:1/recent");
        QCOMPARE(evaluate(window, "tabs.length").toInt(), 3);
        evaluate(window, "switchSpace(0)");
        QCOMPARE(evaluate(window, "current.folder").toString(), "Work");
        QCOMPARE(evaluate(window, "current.url").toString(), "http://127.0.0.1:1/away");
        evaluate(window, "closeTab(current)");
        QTRY_COMPARE(evaluate(window, "current.url").toString(), "http://127.0.0.1:1/home");
    }

    void importAndSettings()
    {
        const auto arc = readSidebar(QFINDTESTDATA("../third_party/cra/Tests/Fixtures/Arc/StorableSidebar.json"));
        QVERIFY2(arc.error.isEmpty(), qPrintable(arc.error));
        QCOMPARE(arc.tabs.size(), 11);
        const auto stub = readSidebar(QFINDTESTDATA("../third_party/cra/Tests/Fixtures/ArcStubContainer/StorableSidebar.json"));
        QCOMPARE(stub.tabs, arc.tabs);
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QFile markdown(temp.filePath("Arc Data Export.md"));
        QVERIFY(markdown.open(QIODevice::WriteOnly));
        markdown.write("# Work\n\n## Favorites\n- https://example.org/mail\n\n## Reading\n"
                       "### Later\n- https://example.org/docs\n- javascript:bad\n- file:///tmp/test\n");
        markdown.close();
        auto md = readSidebar(markdown.fileName());
        QCOMPARE(md.tabs.size(), 2);
        QCOMPARE(md.tabs.last().toMap()["folder"].toString(), "Reading / Later");
        {
            BrowserWindow browser;
            auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(window);
            QVERIFY(readyForKeys(window));
            QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
            QTRY_VERIFY(evaluate(window, "preferences.visible").toBool());
            emit browser.transfer.imported(arc.tabs);
            QCOMPARE(evaluate(window, "preferences.candidates.length").toInt(), 11);
            QVERIFY(evaluate(window, "mergeSidebar(preferences.candidates)").toBool());
            QCOMPARE(evaluate(window, "tabs.filter(t => t.favorite).length").toInt(), 4);
            QCOMPARE(evaluate(window, "tabs.filter(t => t.folder === 'Reading').length").toInt(), 2);
            QCOMPARE(evaluate(window, "tabs.find(t => t.title === 'My blog').home").toString(),
                     "https://example.com/blog");
            emit browser.transfer.imported(arc.tabs);
            QCOMPARE(evaluate(window, "preferences.candidates.length").toInt(), 0);
            QFile output(temp.filePath("sidebar.json"));
            QVERIFY(output.open(QIODevice::WriteOnly));
            output.write(evaluate(window, "exportSidebar()").toString().toUtf8());
            output.close();
            QCOMPARE(readSidebar(output.fileName()).tabs, arc.tabs);
            evaluate(window, "searchEngine = 2");
            evaluate(window, "archiveHours = 0");
            evaluate(window, "resetPins = true");
            evaluate(window, "save()");
        }
        BrowserWindow restored;
        auto window = restored.engine.rootObjects().value(0);
        QVERIFY(window);
        QCOMPARE(window->property("archiveHours").toInt(), 0);
        QCOMPARE(window->property("searchEngine").toInt(), 2);
        QVERIFY(window->property("resetPins").toBool());
        QCOMPARE(evaluate(window, "tabs.length").toInt(), 12);
        QVERIFY(evaluate(window, R"JS((function(){
            const untouched=tabs.find(t => t.space < 2)
            return !!untouched && mergeSpace(2,1).ok && tabs.includes(untouched)
        })())JS").toBool());
        QCOMPARE(evaluate(window, "spaces.length").toInt(), 2);
        QCOMPARE(evaluate(window, "tabs.filter(t => t.space === 1).length").toInt(), 11);
        evaluate(window, "naming.start(null, 1)");
        evaluate(window, "nameField.text = 'Merged'");
        evaluate(window, "naming.accept()");
        QCOMPARE(evaluate(window, "spaces[1]").toString(), "Merged");
        QCOMPARE(restored.session.destination("two words", 2), "https://search.brave.com/search?q=two%20words");
    }

    void privateSession()
    {
        {
            Session normal;
            QVERIFY(normal.save("regular session"));
        }
        {
            BrowserWindow browser(true);
            QVERIFY(browser.left.isOffTheRecord());
            QVERIFY(browser.right.isOffTheRecord());
            QVERIFY(browser.session.load().isEmpty());
            auto window = browser.engine.rootObjects().value(0);
            QVERIFY(window);
            QVERIFY(!window->property("damaged").toBool());
            evaluate(window, "newTab('http://127.0.0.1:1/private')");
            evaluate(window, "save()");
            QVERIFY(browser.session.save("private data"));
        }
        Session normal;
        QCOMPARE(normal.load(), "regular session");
    }

    void damagedMarkerBlocksFallback()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            Session original;
            original.rememberSession("old backup");
            QVERIFY(original.save("retained primary"));
        }
        QFile marker(dir+"/storage.sqlite");
        QVERIFY(marker.open(QIODevice::NewOnly | QIODevice::WriteOnly));
        auto cleanup=qScopeGuard([&]{marker.remove();});
        QCOMPARE(marker.write("broken"),6);
        marker.close();
        for (int i=0;i<2;++i) {
            Session session;
            QVERIFY(!session.usable());
            QCOMPARE(session.load(),QStringLiteral("{unreadable"));
            QVERIFY(session.load(true).isEmpty());
            QVERIFY(!session.save("overwrite"));
            Session isolated(true);
            QVERIFY(isolated.load().isEmpty());
            QVERIFY(isolated.load(true).isEmpty());
        }
    }

    void recoverSession()
    {
        {
            BrowserWindow original;
            auto window = original.engine.rootObjects().value(0);
            QVERIFY(window);
            evaluate(window, "spaces = ['Preserved']");
            evaluate(window, "save()");
        }
        {
            BrowserWindow next;
            auto window = next.engine.rootObjects().value(0);
            QVERIFY(window);
            evaluate(window, "save()");
            QVERIFY(next.session.save("{damaged"));
        }
        BrowserWindow recovered;
        auto window = recovered.engine.rootObjects().value(0);
        QVERIFY(window);
        QVERIFY(window->property("recovered").toBool());
        QCOMPARE(evaluate(window, "spaces[0]").toString(), "Preserved");
        evaluate(window, "save()");
        QVERIFY(recovered.session.load().contains("Preserved"));
    }

    void queuedConfirmation()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w && evaluate(w,"spaces=['A','B'];save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w);
            QSignalSpy drained(&browser.session,&Session::writeDrained);
            QVERIFY(evaluate(w,R"JS((function(){
                current.title='Updated'
                touchTab(current)
                if (!save(false)) return false
                return confirmedMove(current,1)() && current.space===0
            })())JS").toBool());
            QTRY_COMPARE(drained.count(),1);
            QTRY_VERIFY(evaluate(w,"!deferredCommands.length && tabs.some(t=>t.space===1)").toBool());
            QVERIFY(!w->property("saveFailed").toBool());
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow restored;
        QVERIFY(evaluate(restored.engine.rootObjects().value(0),"tabs.some(t=>t.space===1)").toBool());
    }

    void failedQueuedMove_data()
    {
        QTest::addColumn<bool>("shutdown");
        QTest::newRow("event-loop") << false;
        QTest::newRow("close-before-delivery") << true;
    }

    void failedQueuedMove()
    {
        QFETCH(bool,shutdown);
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0),"spaces=['A','B'];save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(w && readyForKeys(w));
            sqlite3 *db=nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&db),SQLITE_OK);
            auto closeDb=qScopeGuard([&]{sqlite3_close(db);});
            QVERIFY(sqlite3_exec(db,"CREATE TRIGGER deny_edit BEFORE INSERT ON tabs "
                "BEGIN SELECT RAISE(ABORT,'routine edit'); END;",nullptr,nullptr,nullptr)==SQLITE_OK);
            QSignalSpy failures(&browser.session,&Session::writeFailed);
            QVERIFY(evaluate(w,"current.alias='Retained';touchTab(current);save(false)").toBool());
            // Finish the worker task without delivering its queued UI signal.
            // Allow subsequent writes, so a misdirected move would succeed.
            QVERIFY(!browser.session.load().contains("Retained"));
            QVERIFY(sqlite3_exec(db,"DROP TRIGGER deny_edit",nullptr,nullptr,nullptr)==SQLITE_OK);
            QVERIFY(evaluate(w,"confirmedMove(current,1)() && deferredCommands.length===1").toBool());
            if (shutdown) {
                QVERIFY(w->close());
            } else {
                QTRY_COMPARE(failures.count(),1);
                QVERIFY(evaluate(w,"saveFailed && current.space===0 && !deferredCommands.length").toBool());
                QVERIFY(evaluate(w,"save()").toBool());
            }
            QCOMPARE(failures.count(),1);
            QTRY_VERIFY(!browser.session.writePending());
            QCOMPARE(failures.count(),1);
            QVERIFY(browser.session.load().contains("Retained"));
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow restored;
        QVERIFY(evaluate(restored.engine.rootObjects().value(0),
                         "current.alias==='Retained' && current.space===0 && tabs.length===1").toBool());
    }

    void stableConfirmationTargets()
    {
        BrowserWindow browser;
        auto w=browser.engine.rootObjects().value(0);
        QVERIFY(w);
        QVERIFY(evaluate(w,R"JS((function(){
            spaces=['Original','Duplicate','Duplicate']
            const tab=current
            const target=spaceKeys[1]
            const move=confirmedMove(tab,1)
            if (!reorderSpace(1,2) || !move()) return false
            return spaceKeys[tabById.get(tab.id).space]===target
        })())JS").toBool());
        QVERIFY(evaluate(w,R"JS((function(){
            const item=current
            const old=confirmedMove(item,1)
            tabs=tabs.map(t=>t===item ? Object.assign({},t) : t)
            if (old()) return false
            deferredCommands=[()=>true]
            const action=confirmedMove(current,1)
            if (!action() || deferredCommands.length!==2) return false
            if (!assignProfile(1,1,{profiles:profiles.concat(['Work']),
                                    profileKeys:profileKeys.concat([session.newIdentity()])})) return false
            drainCommands()
            if (tabById.get(item.id).space!==0 || deferredCommands.length) return false
            mergeDialog.open()
            destinationSpace.currentIndex=1
            const removed=spaceKeys[0], kept=spaceKeys[2]
            mergeDialog.accept()
            return spaces.length===2 && !spaceKeys.includes(removed) && spaceKeys[space]===kept
        })())JS").toBool());
    }

    void spaceProfiles()
    {
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&] {
            auto socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                const auto request = socket->readAll();
                const auto owner = request.startsWith("GET /set") ? "localStorage.owner='original';" : "";
                socket->write(QByteArray("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n<script>") +
                    owner + "document.title=localStorage.owner||'isolated'</script>");
                socket->disconnectFromHost();
            });
        });
        const auto url = QString("http://127.0.0.1:%1").arg(site.serverPort());
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w, "newTab('" + url + "/set')");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "original");
            evaluate(w, "spaces = ['Personal','Work']; switchSpace(1); options.open()");
            QTRY_VERIFY(evaluate(w, "options.visible").toBool());
            evaluate(w, "options.close()");
            evaluate(w, "showPeek('" + url + "/read')");
            QTRY_COMPARE(evaluate(w, "peek.page.view.title").toString(), "original");
            evaluate(w, "peek.page.view.runJavaScript(\"document.title='retained'\")");
            QTRY_COMPARE(evaluate(w, "peek.page.view.title").toString(), "retained");
            evaluate(w, "promotePeek()");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "retained");
            QVERIFY(!evaluate(w, "peek.visible").toBool());
            QCOMPARE(evaluate(w, "createProfile('Office')").toInt(), 1);
            evaluate(w, "assignProfile(1,1); engines = [-1,2]; palettes = [0,2]");
            QCOMPARE(evaluate(w, "left.searchEngine").toInt(), 2);
            evaluate(w, "left.navigate('" + url + "/read')");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "isolated");
            QTRY_COMPARE(evaluate(w, "library.history.length").toInt(), 1);
            QVERIFY(!evaluate(w, "library.history[0].url.endsWith('/set')").toBool());
            evaluate(w, "assignProfile(1,0)");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "original");
            evaluate(w, "assignProfile(1,1)");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "isolated");
            evaluate(w, "save()");
        }
        BrowserWindow restored;
        auto w = restored.engine.rootObjects().value(0);
        QVERIFY(w);
        QCOMPARE(evaluate(w, "profiles[profileId]").toString(), "Office");
        QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "isolated");
        QCOMPARE(evaluate(w, "engineIndex").toInt(), 2);
        evaluate(w, "mergeSpace(1,0)");
        QCOMPARE(evaluate(w, "profileId").toInt(), 0);
        QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "original");
    }

    void organizationActions()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        QCOMPARE(browser.session.validPin("https://example.org/work"), "https://example.org/work");
        QVERIFY(browser.session.validPin("javascript:bad").isEmpty());
        evaluate(w, "newTab('http://127.0.0.1:1/start'); pin(current, false)");
        evaluate(w, "current.url = 'http://127.0.0.1:1/away'; resetPinsInSpace()");
        QCOMPARE(evaluate(w, "current.url").toString(), "http://127.0.0.1:1/start");
        evaluate(w, "current.folder = 'Work'; changed(); folderToSpace('Work')");
        QCOMPARE(evaluate(w, "spaces[space]").toString(), "Work");
        QCOMPARE(evaluate(w, "current.folder").toString(), "");
        evaluate(w, "newTab('http://127.0.0.1:1/one'); newTab('http://127.0.0.1:1/two')");
        evaluate(w, "archiveToday(selectedId)");
        QCOMPARE(evaluate(w, "archive.length").toInt(), 1);
        evaluate(w, "archiveToday()");
        QCOMPARE(evaluate(w, "archive.length").toInt(), 2);
        QCOMPARE(evaluate(w, "localTabs.length").toInt(), 1);
        QVERIFY(evaluate(w, "!!current.home").toBool());
        evaluate(w, "library.clearArchive()");
        QCOMPARE(evaluate(w, "archive.length").toInt(), 0);
        evaluate(w, "sidebarRight = true");
        QTRY_VERIFY(evaluate(w, "sidebarColumn.mapToItem(panes, 0, 0).x > 0").toBool());
        QTest::keyClick(w, Qt::Key_F1);
        QTRY_VERIFY(evaluate(w, "shortcuts.visible").toBool());
        evaluate(w, "shortcuts.close()");
        if (qEnvironmentVariableIsSet("CRAMARCHY_TEST_CLIPBOARD")) {
            QVERIFY(evaluate(w, "session.copyLinks(['https://example.org/?gclid=1','https://example.org/2'])").toBool());
            QCOMPARE(QGuiApplication::clipboard()->text(), "https://example.org/\nhttps://example.org/2");
        }
    }

    void developerToolsAndFiles()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        auto page = w->findChild<QQuickItem *>("left")->findChild<QQuickItem *>("page");
        page->setProperty("url", QUrl("data:text/html,<title>Tools</title><p>Sample document</p>"));
        QTRY_COMPARE(page->property("title").toString(), "Tools");
        QTRY_VERIFY(!page->property("loading").toBool());
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QTest::keyClick(w, Qt::Key_F9);
        QTRY_COMPARE(evaluate(w, "reader.article").toString(), "Sample document");
        evaluate(w, "reader.close()");
        if (qEnvironmentVariableIsSet("CRAMARCHY_TEST_CLIPBOARD")) {
            QGuiApplication::clipboard()->setText("unchanged");
            evaluate(w, "captureRegion(); left.cancelOperations(); capture.copy(Qt.rect(0,0,30,30))");
            QTest::qWait(80);
            QCOMPARE(QGuiApplication::clipboard()->text(),QString("unchanged"));
            evaluate(w, "captureRegion()");
            QTRY_VERIFY(evaluate(w, "capture.visible").toBool());
            const auto corner = evaluate(w, "left.view.mapToItem(null, 10, 10)").toPointF().toPoint();
            QTest::mousePress(w, Qt::LeftButton, {}, corner);
            QTest::mouseMove(w, corner + QPoint(104, 40), 50);
            QTest::mouseRelease(w, Qt::LeftButton, {}, corner + QPoint(104, 40));
            QTRY_COMPARE(QGuiApplication::clipboard()->image().size(), QSize(104, 40));
        }
        const QString path = temp.filePath("document.pdf");
        evaluate(w, "saveView = left.view");
        emit browser.transfer.fileChosen("pdf", path);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(path).size() > 100, 8000);
        QFile pdf(path);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QCOMPARE(pdf.read(5), QByteArray("%PDF-"));
        evaluate(w, "folderTarget = leftProfile");
        emit browser.transfer.fileChosen("downloadFolder", temp.path());
        QCOMPARE(browser.left.downloadPath(), temp.path());
        QTest::keyClick(w, Qt::Key_F12);
        auto loader = w->findChild<QQuickItem *>("left")->findChild<QQuickItem *>("inspector");
        QVERIFY(loader);
        QTRY_VERIFY(loader->property("active").toBool());
        QTRY_VERIFY(loader->property("item").value<QObject *>());
        auto inspector = loader->property("item").value<QObject *>();
        QTRY_COMPARE(inspector->property("inspectedView").value<QObject *>(), page);
        QTRY_VERIFY_WITH_TIMEOUT(inspector->property("url").toUrl().scheme().contains("devtools"), 5000);
        evaluate(w, "left.toggleTools()");
        QTRY_VERIFY(!loader->property("active").toBool());
    }

    void adaptiveSleep()
    {
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&] {
            auto socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
                              "<title>Heavy</title><body style='height:8000px'><textarea></textarea>"
                              "<script>window.payload=new Uint8Array(64*1024*1024);payload.fill(41)</script>");
                socket->disconnectFromHost();
            });
        });
        const auto url = QString("http://127.0.0.1:%1/test").arg(site.serverPort());
        int id = 0;
        {
            BrowserWindow browser;
            auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(w && readyForKeys(w));
            QVERIFY(browser.session.availableMemoryMiB() > 0);
            evaluate(w, "newTab('" + url + "')");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "Heavy");
            QTRY_VERIFY(!evaluate(w, "left.view.loading").toBool());
            evaluate(w,"left.view.runJavaScript('scrollTo(0,1200)')");
            QTRY_VERIFY(evaluate(w, "left.view.scrollPosition.y > 1100").toBool());
            id = evaluate(w, "current.id").toInt();
            const auto view = QString("pages[%1].view").arg(id);
            evaluate(w, "newTab('about:blank'); saverMode = 3; showTasks()");
            QTRY_VERIFY(evaluate(w, view+".recommendedState > 0").toBool());
            const auto pid = evaluate(w,view+".renderProcessPid").toLongLong();
            auto rendererKiB = [pid]() {
                QFile file(QString("/proc/%1/smaps_rollup").arg(pid));
                if (file.open(QIODevice::ReadOnly))
                    for (const auto &line : file.readAll().split('\n'))
                        if (line.startsWith("Pss:")) return line.simplified().split(' ').value(1).toInt();
                return -1;
            };
            const int before = rendererKiB();
            QElapsedTimer suspend;
            evaluate(w,"keepHosts=['127.0.0.1']; adaptive.sweep(true)");
            QVERIFY(!evaluate(w,QString("suspendIdle(%1).ok").arg(id)).toBool());
            QCOMPARE(evaluate(w, "adaptive.outstanding").toInt(), 0);
            evaluate(w,"keepHosts=[]; adaptive.sweep(false,Date.now()+130000,4096)");
            QCOMPARE(evaluate(w, "adaptive.outstanding").toInt(), 0);
            QVERIFY(evaluate(w,"save()").toBool());
            QTRY_VERIFY(evaluate(w,QString("tasks.loaded.some(t=>t.id===%1)").arg(id)).toBool());
            suspend.start();
            evaluate(w,"adaptive.sweep(false,Date.now()+11000,900)");
            QCOMPARE(evaluate(w,"adaptive.outstanding").toInt(),1);
            QTRY_COMPARE_WITH_TIMEOUT(evaluate(w,view+".lifecycleState").toInt(),2,1800);
            qInfo()<<"Suspend observed ms"<<suspend.elapsed();
            QTest::qWait(250);
            qInfo()<<"Renderer PSS KiB before and after (-1 if unavailable)"<<before<<rendererKiB()
                   <<"process exited"<<!QFile::exists(QString("/proc/%1").arg(pid));
            QCOMPARE(evaluate(w,"adaptive.lastCount").toInt(),1);
            QVERIFY(browser.session.load().contains("\"sleep\""));
            QElapsedTimer elapsed;
            elapsed.start();
            evaluate(w, QString("tasks.close();selectTab(%1)").arg(id));
            QTRY_VERIFY(!evaluate(w, "left.view.loading").toBool());
            QTRY_VERIFY(evaluate(w, "left.view.scrollPosition.y > 1100").toBool());
            qInfo()<<"Wake position ms"<<elapsed.elapsed();
            evaluate(w, "newTab('about:blank')");
            QTRY_VERIFY(evaluate(w,view+".recommendedState > 0").toBool());
            // Returning to a tab while its page inspection is in flight cancels discard.
            evaluate(w, QString("adaptive.sweep(true);selectTab(%1)").arg(id));
            QTRY_COMPARE(evaluate(w,"adaptive.outstanding").toInt(),0);
            QCOMPARE(evaluate(w,view+".lifecycleState").toInt(),0);
            evaluate(w, "newTab('about:blank')");
            QTRY_VERIFY(evaluate(w,view+".recommendedState > 0").toBool());
            evaluate(w,"showTasks()");
            QTRY_VERIFY(evaluate(w,"tasks.opened").toBool());
            const auto buttonName = QString("suspendTab-%1").arg(id);
            auto button = [&]{ return visibleItem(w->contentItem(),buttonName); };
            QTRY_VERIFY(button() && button()->isEnabled() && button()->width()>0);
            const auto center = button()->mapToScene(button()->boundingRect().center()).toPoint();
            QTest::mouseClick(w,Qt::LeftButton,Qt::NoModifier,center);
            QTRY_COMPARE(evaluate(w,view+".lifecycleState").toInt(),2);
        }
        BrowserWindow next;
        auto w = next.engine.rootObjects().value(0);
        QCOMPARE(evaluate(w, "saverMode").toInt(),3);
        evaluate(w,QString("selectTab(%1)").arg(id));
        QTRY_VERIFY(evaluate(w, "left.view.scrollPosition.y > 1100").toBool());
        evaluate(w, "left.view.runJavaScript(\"document.querySelector('textarea').value='draft'\");newTab('about:blank')");
        const auto view = QString("pages[%1].view").arg(id);
        QTRY_VERIFY(evaluate(w,view+".recommendedState > 0").toBool());
        evaluate(w,"adaptive.sweep(true)");
        QTRY_COMPARE(evaluate(w,"adaptive.outstanding").toInt(),0);
        QCOMPARE(evaluate(w,view+".lifecycleState").toInt(),0);
        evaluate(w,"save()");
        QVERIFY(!next.session.load().contains("draft"));
    }

    void sqliteAdaptiveSleep()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0), "save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        adaptiveSleep();
        QVERIFY(Store::migrate(dir,true));
    }

    void backgroundTabs()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        evaluate(w, "left.view.url = 'data:text/html,<title>Background</title>'");
        QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "Background");
        QTRY_VERIFY(!evaluate(w, "left.view.loading").toBool());
        const auto id = evaluate(w, "current.id").toInt();
        evaluate(w, "newTab('about:blank'); saverMode = 1; showTasks()");
        QTRY_COMPARE(evaluate(w, "tasks.loaded.length").toInt(), 2);
        auto view = QString("pages[%1].view").arg(id);
        QTRY_VERIFY_WITH_TIMEOUT(evaluate(w, view + ".recommendedState > 0").toBool(), 5000);
        evaluate(w, "manageBackground(Date.now() + 310000)");
        QCOMPARE(evaluate(w, view + ".lifecycleState").toInt(), 1);
        QCOMPARE(evaluate(w, "left.view.lifecycleState").toInt(), 0);
        evaluate(w, QString("tasks.close(); selectTab(%1)").arg(id));
        QTRY_COMPARE(evaluate(w, "left.view.lifecycleState").toInt(), 0);
        QCOMPARE(evaluate(w, "left.view.title").toString(), "Background");
    }

    void spaceDock()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        evaluate(w, "spaces = ['Personal','Office']; engines = [1,2]; setRoutes(0,['example.org']); newTab('http://127.0.0.1:1/keep')");
        QTRY_VERIFY(evaluate(w, "spaceDock.itemAtIndex(0) != null && spaceDock.itemAtIndex(1) != null").toBool());
        const auto center = evaluate(w, "spaceDock.itemAtIndex(0).mapToItem(null, 17, 17)").toPointF().toPoint();
        QTest::mousePress(w, Qt::LeftButton, {}, center);
        for (int dx = 4; dx <= 36; dx += 4)
            QTest::mouseMove(w, center + QPoint(dx, 0), 10);
        QTest::mouseRelease(w, Qt::LeftButton, {}, center + QPoint(36, 0));
        QTRY_COMPARE(evaluate(w, "spaces[1]").toString(), "Personal");
        QCOMPARE(evaluate(w, "space").toInt(), 1);
        QCOMPARE(evaluate(w, "engineIndex").toInt(), 1);
        QCOMPARE(evaluate(w, "routes[1][0]").toString(), "example.org");
        evaluate(w, "removeSpace(1)");
        QCOMPARE(evaluate(w, "spaces.length").toInt(), 1);
        QCOMPARE(evaluate(w, "spaces[0]").toString(), "Office");
        QCOMPARE(evaluate(w, "archive[0].url").toString(), "http://127.0.0.1:1/keep");
        evaluate(w, "restoreTab(); sidebar = false");
        QCOMPARE(evaluate(w, "current.space").toInt(), 0);
        QTest::mouseMove(w, QPoint(2, 135));
        QTRY_VERIFY(evaluate(w, "floatingBar.visible").toBool());
        QTest::mouseMove(w, QPoint(w->width()/2, 135));
        QTRY_VERIFY(!evaluate(w, "floatingBar.visible").toBool());
    }

    void searchShortcuts()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        QCOMPARE(browser.session.siteSearch("youtu", "", true, {}, false), "Search YouTube");
        QVERIFY(browser.session.siteSearch("chatgpt", "", true, {}, false).isEmpty());
        QCOMPARE(browser.session.siteSearch("chatgpt", "", true, {}, true), "Ask ChatGPT");
        QVERIFY(browser.session.parseProviders("bad javascript:{searchTerms}").contains("error"));
        QVERIFY(browser.session.parseProviders("bad https://{searchTerms}.org/").contains("error"));
        evaluate(w, "providers = 'loc http://127.0.0.1:1/search?q={searchTerms}'; openCommand()");
        auto field = w->findChild<QQuickItem *>("query");
        QVERIFY(field);
        QTRY_VERIFY(field->hasActiveFocus());
        field->setProperty("text", "loc");
        QTest::keyClick(w, Qt::Key_Tab);
        QCOMPARE(field->property("scope").toString(), "loc");
        QTest::keyClick(w, Qt::Key_Backspace);
        QCOMPARE(field->property("text").toString(), "loc");
        QTest::keyClick(w, Qt::Key_Tab);
        field->setProperty("text", "a&b");
        QTest::keyClick(w, Qt::Key_Return);
        QTRY_COMPARE(evaluate(w, "current.url").toString(), "http://127.0.0.1:1/search?q=a%26b");
    }

    void linkRouting()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        QVERIFY(browser.session.routeHost("example.org/path").isEmpty());
        QCOMPARE(browser.session.routeHost("EXAMPLE.org"), "example.org");
        evaluate(w, "spaces = ['Personal','Office']; setRoutes(1,['127.0.0.1'])");
        evaluate(w, "externalLink('http://127.0.0.1:1/routed')");
        QCOMPARE(evaluate(w, "space").toInt(), 1);
        QCOMPARE(evaluate(w, "current.url").toString(), "http://127.0.0.1:1/routed");
        evaluate(w, "quickLinks = true; externalLink('http://localhost:1/little')");
        QTRY_COMPARE(evaluate(w, "littleWindows.length").toInt(), 1);
        QTRY_VERIFY(evaluate(w, "littleWindows[0].view.url.toString().endsWith('/little')").toBool());
        evaluate(w, "littleWindows[0].promote(0)");
        QTRY_COMPARE(evaluate(w, "littleWindows.length").toInt(), 0);
        QCOMPARE(evaluate(w, "space").toInt(), 0);
        QCOMPARE(evaluate(w, "current.url").toString(), "http://localhost:1/little");
        evaluate(w, "archiveLittle('https://example.org/', 'Example', 0)");
        QCOMPARE(evaluate(w, "archive[0].title").toString(), "Example");
    }

    void workflowDrops()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        evaluate(w, "spaces=['Home','Work']; newTab('http://127.0.0.1:1/a'); newTab('http://127.0.0.1:1/b')");
        QTRY_VERIFY(evaluate(w, "!!list.itemAtIndex(2) && !!spaceDock.itemAtIndex(1)").toBool());
        auto center = [&](int i) {
            return evaluate(w, QString("list.itemAtIndex(%1).mapToItem(null,60,15)").arg(i)).toPointF().toPoint();
        };
        auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(w, Qt::LeftButton, {}, from);
            QTest::mouseMove(w, (from + to) / 2, 20);
            QTest::mouseMove(w, to, 20);
            QTest::mouseRelease(w, Qt::LeftButton, {}, to);
        };
        drag(center(1), QPoint(w->width() / 2, center(1).y()));
        QTRY_VERIFY(evaluate(w, "paired?.tabId===2").toBool());
        evaluate(w, "toggleSplit()");
        QTest::mouseClick(w, Qt::LeftButton, Qt::ControlModifier, center(1));
        QTest::mouseClick(w, Qt::LeftButton, Qt::ControlModifier, center(2));
        QCOMPARE(evaluate(w, "marked.length").toInt(), 2);
        drag(center(1), evaluate(w, "spaceDock.itemAtIndex(1).mapToItem(null,17,17)").toPointF().toPoint());
        QTRY_VERIFY(evaluate(w, "space===1 && localTabs.length===2 && selectedId===3").toBool());
        evaluate(w, "notice.callback()");
        QTRY_VERIFY(evaluate(w, "space===0 && localTabs.length===3").toBool());
    }

    void nestedOrganization()
    {
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w, "spaces=['Home','Work']; newTab('http://127.0.0.1:1/a'); newTab('http://127.0.0.1:1/b')");
            QVERIFY(evaluate(w, "markTab(tabs[1]); markTab(tabs[2]); organize(selection(current), space, 'Project/Inbox')").toBool());
            QCOMPARE(evaluate(w, "rows.filter(r=>r.folder).map(r=>r.folder).join(',')").toString(), "Project,Project/Inbox");
            evaluate(w, "foldAll(true)");
            QCOMPARE(evaluate(w, "rows.filter(r=>r.child).length").toInt(), 0);
            evaluate(w, "selectTab(2)");
            QCOMPARE(evaluate(w, "rows.filter(r=>r.child).length").toInt(), 2);
            QVERIFY(evaluate(w, "notice.callback(); localTabs.every(t=>!t.folder && !t.home)").toBool());
            QVERIFY(evaluate(w, "organize(tabs.slice(1), space, 'Project/Inbox')").toBool());
            QVERIFY(evaluate(w, "markTab(tabs[1]); markTab(tabs[2]); sendToSpace(current,1); space===1 && localTabs.length===2").toBool());
            QVERIFY(evaluate(w, "save()").toBool());
        }
        BrowserWindow restored;
        auto w = restored.engine.rootObjects().value(0);
        QVERIFY(w);
        QVERIFY(evaluate(w, "space===1 && localTabs.length===2 && localTabs.every(t=>t.folder==='Project/Inbox' && t.home)").toBool());
    }

    void liveWorkspaces()
    {
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&] {
            auto socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n<title>loaded</title><input>");
                socket->disconnectFromHost();
            });
        });
        {
            BrowserWindow browser;
            auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(w && readyForKeys(w));
            evaluate(w, QString("newTab('http://127.0.0.1:%1/form')").arg(site.serverPort()));
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "loaded");
            evaluate(w, "left.view.runJavaScript(\"document.querySelector('input').value='draft';document.title='edited'\")");
            QTRY_COMPARE(evaluate(w, "left.view.title").toString(), "edited");
            evaluate(w, "selectTab(1)");
            QVERIFY(evaluate(w, "pairTab(tabs[1]) && paired===pages[2] && paired.visible && left.visible").toBool());
            evaluate(w, "toggleSplit(); openShared(tabs[1])");
            QTRY_VERIFY(evaluate(w, "companions.length===1 && companions[0].selectedId===2 && selectedId===1 && pages[2].visible").toBool());
            evaluate(w, "pages[2].view.runJavaScript(\"document.title=document.querySelector('input').value\")");
            QTRY_COMPARE(evaluate(w, "tabs[1].title").toString(), "draft");
            QVERIFY(evaluate(w, "newSharedTab(companions[0]); companions[0].selectedId===3 && selectedId===1").toBool());
            QVERIFY(evaluate(w, "companions[0].choose(tabs[1]) && pages[2].view.title==='draft'").toBool());
            evaluate(w, "companions[0].close()");
            QTRY_VERIFY(evaluate(w, "!companions.length && !pages[2].visible").toBool());
            QVERIFY(evaluate(w, "pairTab(tabs[1]) && paired.view.title==='draft' && save()").toBool());
        }
        BrowserWindow restored;
        auto w = restored.engine.rootObjects().value(0);
        QVERIFY(w);
        QVERIFY(evaluate(w, "split && paired?.tabId===2 && selectedId===1").toBool());
        evaluate(w, "selectTab(2)");
        QVERIFY(evaluate(w, "!split && !paired && left===pages[2]").toBool());
    }

    void sidebarDragOrder()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w);
        QVERIFY(readyForKeys(w));
        evaluate(w, "newTab('about:blank'); newTab('about:blank')");
        const auto selected = w->property("selectedId");
        QTRY_VERIFY(evaluate(w, "!!list.itemAtIndex(2)").toBool());
        auto center = [&](int i) {
            auto item = evaluate(w, QString("list.itemAtIndex(%1)").arg(i)).value<QQuickItem *>();
            return item ? item->mapToScene(item->boundingRect().center()).toPoint() : QPoint();
        };
        auto from = center(0), to = center(2);
        QVERIFY(!from.isNull() && !to.isNull());
        QTest::mousePress(w, Qt::LeftButton, {}, from);
        QTest::mouseMove(w, center(1), 20);
        QTest::mouseMove(w, to, 20);
        QTRY_VERIFY(evaluate(w, "list.dropTab === localTabs[2]").toBool());
        QTest::mouseRelease(w, Qt::LeftButton, {}, to);
        QCOMPARE(evaluate(w, "localTabs.map(t => t.id).join(',')").toString(), "2,3,1");
        QCOMPARE(w->property("selectedId"), selected);
        QVERIFY(evaluate(w, "save()").toBool());
        QCOMPARE(evaluate(w, "JSON.parse(session.load()).tabs.map(t => t.id).join(',')").toString(), "2,3,1");
        QVERIFY(!evaluate(w, "localTabs[0].home='https://example.org/'; reorderTabs(localTabs[0], localTabs[1])").toBool());
        QVERIFY(!evaluate(w, "reorderTabs(localTabs[2], Object.assign({},localTabs[1]))").toBool());
    }

    void recentTabChooser()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w);
        QVERIFY(readyForKeys(w));
        evaluate(w, "newTab('about:blank'); newTab('about:blank'); localTabs[0].visited=20; localTabs[1].visited=10");
        const int original = w->property("selectedId").toInt();
        const int recent = evaluate(w, "localTabs[0].id").toInt();
        evaluate(w, "cycleTab(1)");
        QVERIFY(evaluate(w, "chooser.visible && choices.currentIndex === 1").toBool());
        QCOMPARE(w->property("selectedId").toInt(), original);
        evaluate(w, "cycleTab(-1); cycleTab(-1)");
        QCOMPARE(evaluate(w, "choices.currentIndex").toInt(), 2);
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!evaluate(w, "chooser.visible").toBool());
        QCOMPARE(w->property("selectedId").toInt(), original);
        QTest::keyClick(w, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(w->property("selectedId").toInt(), recent);
        QVERIFY(!evaluate(w, "chooser.visible").toBool());
    }

    void desktopLayout()
    {
        BrowserWindow browser;
        auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(window);
        QVERIFY(readyForKeys(window));
        QCOMPARE(browser.session.favoriteFrame(5, 244, 3)["y"].toDouble(), 55.);
        QCOMPARE(browser.session.favoriteFrame(8, 244, 7)["width"].toDouble(), 55.);
        QCOMPARE(browser.session.sidebarWidth(60), 164.);
        QCOMPARE(browser.session.sidebarWidth(900), 500.);
        evaluate(window, "newTab('http://127.0.0.1:1/pin')");
        evaluate(window, "pin(current, true)");
        QCOMPARE(evaluate(window, "favorites.length").toInt(), 1);
        evaluate(window, "setMute(current, true)");
        QVERIFY(evaluate(window, "left.view.audioMuted").toBool());
        QTest::keyClick(window, Qt::Key_9, Qt::ControlModifier);
        QTRY_COMPARE(evaluate(window, "selectedId").toInt(), 1);
        evaluate(window, "unload(tabs[1])");
        QCOMPARE(evaluate(window, "Object.keys(pages).length").toInt(), 1);
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(evaluate(window, "selectedId").toInt(), 2);
        QVERIFY(evaluate(window, "left.view.audioMuted").toBool());
        evaluate(window, "renameTab.tab = current; renameTab.open()");
        evaluate(window, "tabName.text = 'Docs'; renameTab.accept()");
        QCOMPARE(evaluate(window, "caption(current)").toString(), "Docs");
        evaluate(window, "spaces = ['Studio','Second']; spaceIcons = ['☕','🎵']");
        QTest::keyClick(window, Qt::Key_2, Qt::AltModifier);
        QTRY_COMPARE(evaluate(window, "space").toInt(), 1);
        QCOMPARE(evaluate(window, "spaceIcon(space)").toString(), QStringLiteral("🎵"));
        evaluate(window, "rememberPage('http://127.0.0.1:1/visit', 'Previous address')");
        QCOMPARE(evaluate(window, "suggestions('Previous address')[0].kind").toString(), "History");
        evaluate(window, "suggestions('Studio')[0].run()");
        QTRY_COMPARE(evaluate(window, "space").toInt(), 0);
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
        auto query = window->findChild<QQuickItem *>("query");
        QVERIFY(query);
        QTRY_VERIFY(query->hasActiveFocus());
        query->setProperty("text", "Settings");
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_VERIFY(evaluate(window, "results.activeFocus").toBool());
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(evaluate(window, "preferences.visible").toBool());
    }

    void largeSidebar()
    {
        {
            BrowserWindow browser;
            auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(window);
            QVERIFY(evaluate(window, R"JS((function(){
                const incoming = []
                for (let i=0; i<1000; ++i) {
                    const url = 'http://127.0.0.1:1/test/' + i
                    incoming.push({spaceName:'Personal', title:'Page ' + i, url, home:url,
                                   folder:i<10 ? 'Work' : '', favorite:false})
                }
                sidebarWidth = 288
                return mergeSidebar(incoming)
            })())JS").toBool());
        }
        QElapsedTimer timer;
        timer.start();
        BrowserWindow restored;
        auto window = qobject_cast<QQuickWindow *>(restored.engine.rootObjects().value(0));
        QVERIFY(window);
        QVERIFY(readyForKeys(window));
        QCOMPARE(evaluate(window, "tabs.length").toInt(), 1001);
        QCOMPARE(evaluate(window, "Object.keys(pages).length").toInt(), 1);
        QCOMPARE(evaluate(window, "sidebarWidth").toInt(), 288);
        qInfo() << "1001 tabs, browser construction through keyboard focus (ms)" << timer.elapsed();
        const int rows = evaluate(window, "rows.length").toInt();
        evaluate(window, "foldAll(true)");
        QCOMPARE(evaluate(window, "rows.length").toInt(), rows - 10);
        evaluate(window, "foldAll(false)");
        QCOMPARE(evaluate(window, "rows.length").toInt(), rows);
        QCOMPARE(evaluate(window, "suggestions('Page 999').length").toInt(), 1);
        evaluate(window, "history=[{title:'Page 999',url:tabs[1000].url,account:profileId}]");
        QCOMPARE(evaluate(window, "suggestions('Page 999').length").toInt(), 1);
        QVERIFY(evaluate(window, "suggestions('').every(x=>x.kind!=='History')").toBool());
        evaluate(window, "suggestions('Page 999')[0].run()");
        QTRY_COMPARE(evaluate(window, "selectedId").toInt(), 1001);
        QCOMPARE(evaluate(window, "Object.keys(pages).length").toInt(), 2);
    }

    void sharedCore()
    {
        BrowserWindow browser;
        auto &session = browser.session;
        QCOMPARE(session.archiveLimit(), 10000);
        QCOMPARE(session.destination("3.14"), "https://duckduckgo.com/?q=3.14");
        QCOMPARE(session.destination("localhost:3000"), "http://localhost:3000");
        QCOMPARE(session.destination("example.com:8443/a"), "https://example.com:8443/a");
        QCOMPARE(session.destination("example.com?key=value"), "https://example.com?key=value");
        QCOMPARE(session.destination("example.com#here"), "https://example.com#here");
        QCOMPARE(session.destination("[::1]:8080"), "https://[::1]:8080");
        QVERIFY(session.destination("file:///tmp/example").isEmpty());
        QVERIFY(session.destination("cra://settings").isEmpty());
        QCOMPARE(session.displayUrl(QUrl("https://xn--e1afmkfd.com/a")), QStringLiteral("https://пример.com/a"));
        QCOMPARE(takeCoreString(cra_clean_url("https://example.com/?utm_source=a&id=4&fbclid=x#part")),
                 "https://example.com/?id=4#part");
        QCOMPARE(session.nextZoom(5.0, 1), 5.0);
        QCOMPARE(session.nextZoom(0.25, -1), 0.25);
        auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(window);
        evaluate(window, "newTab('http://127.0.0.1:1/home?utm_source=ad&x=7#part')");
        QVERIFY(readyForKeys(window));
        QTRY_VERIFY(evaluate(window, "!left.view.loading && left.view.url.toString().includes('utm_source')").toBool());
        // Only touch the clipboard in a dedicated compositor session.
        if (qEnvironmentVariableIsSet("CRAMARCHY_TEST_CLIPBOARD")) {
            QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
            QTRY_COMPARE(QGuiApplication::clipboard()->text(), "http://127.0.0.1:1/home?x=7#part");
            QVERIFY(session.copyMarkdown(QUrl("https://example.org/?utm_source=z"), "Docs"));
            QCOMPARE(QGuiApplication::clipboard()->text(), "[Docs](https://example.org/)");
            QVERIFY(session.copyQuote(QUrl("https://example.org/"), "one two"));
            QVERIFY(QGuiApplication::clipboard()->text().endsWith("#:~:text=one%20two"));
            QGuiApplication::clipboard()->setText("example.com");
            QCOMPARE(session.pastedAddress(0), "https://example.com");
        }
        evaluate(window, "pin(current, false)");
        evaluate(window, "left.submitAddress('http://127.0.0.1:1/same')");
        QTRY_COMPARE(evaluate(window, "current.url").toString(), "http://127.0.0.1:1/same");
        QCOMPARE(evaluate(window, "tabs.length").toInt(), 2);
        evaluate(window, "left.submitAddress('localhost:1/other')");
        QTRY_COMPARE(evaluate(window, "tabs.length").toInt(), 3);
        QCOMPARE(evaluate(window, "current.url").toString(), "http://localhost:1/other");
        QCOMPARE(evaluate(window, "tabs[1].home").toString(), "http://127.0.0.1:1/home?utm_source=ad&x=7#part");
    }

    void navigationControls()
    {
        BrowserWindow browser;
        auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(window);
        QVERIFY(window->title().contains("Cramarchy"));
        QVERIFY(readyForKeys(window));
        auto pane = window->findChild<QObject *>("left");
        QVERIFY(pane);
        auto view = pane->findChild<QQuickItem *>("page");
        QVERIFY(view);
        view->setProperty("url", QUrl("data:text/html,<title>Ready</title>cat dog cat"));
        QTRY_COMPARE(view->property("title").toString(), "Ready");
        QTRY_VERIFY(!view->property("loading").toBool());
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        auto field = pane->findChild<QQuickItem *>("findField");
        QVERIFY(field);
        QTRY_VERIFY(field->hasActiveFocus());
        for (const char ch : QByteArray("cat"))
            QTest::keyClick(window, ch);
        auto matches = pane->findChild<QObject *>("matchCount");
        QVERIFY(matches);
        QTRY_COMPARE(matches->property("text").toString(), "1 / 2");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(matches->property("text").toString(), "2 / 2");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!field->isVisible());
        QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);
        QTRY_COMPARE(view->property("zoomFactor").toDouble(), 1.1);
        QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);
        QTRY_COMPARE(view->property("zoomFactor").toDouble(), 1.25);
        QTest::keyClick(window, Qt::Key_Minus, Qt::ControlModifier);
        QTRY_COMPARE(view->property("zoomFactor").toDouble(), 1.1);
        QTest::keyClick(window, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(view->property("zoomFactor").toDouble(), 1.0);
        evaluate(window, "newTab('about:blank')");
        QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(window->property("selectedId").toInt(), 1);
        QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(evaluate(window, "tabs.length").toInt(), 1);
        QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(evaluate(window, "library.visible").toBool());
    }

    void fakeHostLifecycle()
    {
        Theme theme;
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("theme", &theme);
        QQmlComponent component(&engine,QUrl::fromLocalFile(QFINDTESTDATA("FakeHost.qml")));
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        QScopedPointer<QObject> fixture(component.create());
        auto w=fixture.data();
        QVERIFY2(w,qPrintable(component.errorString()));
        QVERIFY(evaluate(w,"owns(activate())").toBool());
        QVERIFY(evaluate(w,"request()").toBool());
        QVERIFY(!evaluate(w,"request()").toBool());
        evaluate(w,"deliver(0,'refused'); deliver(0,'accepted')");
        QVERIFY(evaluate(w,"request()").toBool());
        evaluate(w,"move(0); deliver(1,'accepted')");
        QVERIFY(evaluate(w,"request()").toBool());
        evaluate(w,"loseRenderer(); deliver(2,'accepted')");
        QVERIFY(evaluate(w,"request()").toBool());
        evaluate(w,"move(1)");
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QCOMPARE(evaluate(w,"activate().accountId").toInt(),1);
        QVERIFY(evaluate(w,"request()").toBool());
        evaluate(w,"deliver(3,'accepted'); release(); activate(); deliver(4,'accepted')");
        QCOMPARE(evaluate(w,"attempts").toInt(),0);
        evaluate(w,"failSave=true; request(); deliver(5,'accepted'); deliver(5,'accepted')");
        QCOMPARE(evaluate(w,"attempts").toInt(),1);
        evaluate(w,"failSave=false; request(); deliver(6,'accepted'); deliver(6,'accepted')");
        QCOMPARE(evaluate(w,"attempts").toInt(),2);
        QCOMPARE(evaluate(w,"events.join(',')").toString(),
            QString("7:refused,7:cancelled,7:renderer_lost,7:cancelled,7:cancelled,7:save_failed,7:closed"));
        evaluate(w,"askPermission(); askPermission(); cancelPermission()");
        QCOMPARE(evaluate(w,"denials").toInt(),2);
        QCOMPARE(evaluate(w,"grants").toInt(),0);
    }

    void loopbackLifecycle()
    {
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site,&QTcpServer::newConnection,this,[&] {
            auto socket=site.nextPendingConnection();
            connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
            connect(socket,&QTcpSocket::readyRead,socket,[socket] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n")) return;
                const auto request=socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n");
                if (request.startsWith("GET /form ")) {
                    socket->write(R"HTML(<title>Form</title><body style="height:100vh" onclick="
                        window.onbeforeunload=event=>{event.preventDefault();event.returnValue=''};
                        document.title='Edited'">Click to edit</body>)HTML");
                } else if (request.startsWith("GET /location ")) {
                    socket->write("<title>Asking</title><script>navigator.geolocation.getCurrentPosition("
                                  "()=>document.title='Unexpected',e=>document.title='Denied '+e.code)</script>");
                } else socket->write("<title>Recovered</title>Local test");
                socket->disconnectFromHost();
            });
        });
        BrowserWindow browser;
        auto w=qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        const auto base=QString("http://127.0.0.1:%1").arg(site.serverPort());
        evaluate(w,"newTab('"+base+"/form')");
        QTRY_COMPARE(evaluate(w,"left.view.title").toString(),QString("Form"));
        auto pane=evaluate(w,"left").value<QObject *>();
        auto view=evaluate(w,"left.view").value<QQuickItem *>();
        auto host=evaluate(w,"tabHost").value<QObject *>();
        QVERIFY(pane && view && host);
        QSignalSpy finished(host,SIGNAL(closeFinished(int,QString)));
        QVERIFY(finished.isValid());
        auto prompt=pane->findChild<QObject *>("confirmPageClose");
        QVERIFY(prompt);
        QTest::mouseClick(w,Qt::LeftButton,{},view->mapToScene(QPointF(100,100)).toPoint());
        QTRY_COMPARE(view->property("title").toString(),QString("Edited"));
        evaluate(w,"requestClose(current);requestClose(current)");
        QTRY_VERIFY(prompt->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(prompt,"reject"));
        QTRY_COMPARE(finished.size(),1);
        QCOMPARE(finished.at(0).at(1).toString(),QString("refused"));
        QCOMPARE(evaluate(w,"left").value<QObject *>(),pane);
        QCOMPARE(evaluate(w,"archive.length").toInt(),0);
        evaluate(w,"requestClose(current)");
        QTRY_VERIFY(prompt->property("visible").toBool());
        QVERIFY(QMetaObject::invokeMethod(prompt,"accept"));
        QTRY_COMPARE(finished.size(),2);
        QCOMPARE(finished.at(1).at(1).toString(),QString("closed"));
        QCOMPARE(evaluate(w,"archive.length").toInt(),1);
        QCOMPARE(evaluate(w,"tabs.length").toInt(),1);

        evaluate(w,"left.navigate('"+base+"/location')");
        pane=evaluate(w,"left").value<QObject *>();
        QVERIFY(pane);
        auto permission=pane->findChild<QObject *>("permissionPrompt");
        QVERIFY(permission);
        QTRY_VERIFY(permission->property("visible").toBool());
        evaluate(w,"newTab('about:blank')");
        QTRY_VERIFY(!permission->property("visible").toBool());
        QVERIFY(!evaluate(w,"pages[1].sleepProtected").toBool());
        // Chromium may suspend the geolocation callback until foregrounded.
        evaluate(w,"selectTab(1)");
        QTRY_COMPARE(evaluate(w,"left.view.title").toString(),QString("Denied 1"));
        evaluate(w,"left.navigate('"+base+"/recover')");
        QTRY_COMPARE(evaluate(w,"left.view.title").toString(),QString("Recovered"));
        const auto id=evaluate(w,"selectedId").toInt();
        const auto pid=evaluate(w,"left.view.renderProcessPid").toLongLong();
        QVERIFY(pid>1 && pid!=QCoreApplication::applicationPid());
        // Pin only this disposable fixture's WebEngine renderer. Verify its
        // command line and ancestry before simulating abrupt process loss.
        const int fd=int(syscall(SYS_pidfd_open,pid,0));
        QVERIFY(fd>=0);
        auto guard=qScopeGuard([fd]{::close(fd);});
        QFile cmd(QString("/proc/%1/cmdline").arg(pid));
        QVERIFY(cmd.open(QIODevice::ReadOnly));
        // Chromium may rewrite argv as one space-separated process title.
        const auto arguments=cmd.readAll().replace(char(0),' ').simplified().split(' ');
        QVERIFY(arguments.contains("--type=renderer"));
        QVERIFY(QFileInfo(QString("/proc/%1/exe").arg(pid)).symLinkTarget().endsWith("/QtWebEngineProcess"));
        auto parent=pid;
        for (int i=0;i<6 && parent!=QCoreApplication::applicationPid();++i) {
            QFile status(QString("/proc/%1/status").arg(parent));
            QVERIFY(status.open(QIODevice::ReadOnly));
            parent=0;
            for (const auto &line:status.readAll().split('\n'))
                if (line.startsWith("PPid:")) parent=line.mid(5).trimmed().toLongLong();
            QVERIFY(parent>1);
        }
        QCOMPARE(parent,QCoreApplication::applicationPid());
        QCOMPARE(syscall(SYS_pidfd_send_signal,fd,SIGKILL,nullptr,0),0L);
        QTRY_VERIFY_WITH_TIMEOUT(evaluate(w,"left.rendererLost").toBool(),5000);
        QCOMPARE(evaluate(w,"selectedId").toInt(),id);
        QCOMPARE(evaluate(w,"current.url").toString(),base+"/recover");
        QVERIFY(evaluate(w,"left.sleepProtected").toBool());
        evaluate(w,"left.view.reload()");
        QTRY_VERIFY_WITH_TIMEOUT(evaluate(w,"!left.rendererLost && !left.view.loading && left.view.title==='Recovered'").toBool(),8000);
        QVERIFY(evaluate(w,"left.view.renderProcessPid").toLongLong()!=pid);
        QCOMPARE(evaluate(w,"selectedId").toInt(),id);
        QCOMPARE(finished.size(),2);

        // Queue a selection reply, then move and reselect the same live
        // renderer synchronously. An ID or URL check alone cannot catch this.
        const auto retained=evaluate(w,"left").value<QObject *>();
        QVERIFY(evaluate(w,R"JS((function(){
            spaces=['One','Two']
            const old=left
            win.objectName='waiting'
            old.readSelection(() => win.objectName='stale')
            reader.read(old)
            savePane=old
            saveView=old.view
            if (!moveTab(current,1).ok) return false
            switchSpace(1)
            old.view.runJavaScript("1",1,() => {
                if (win.objectName==='waiting') win.objectName='drained'
            })
            return left===old
        })())JS").toBool());
        QTRY_COMPARE(w->objectName(),QString("drained"));
        QVERIFY(evaluate(w,"!reader.visible && !reader.article && !saveView && !savePane").toBool());
        QCOMPARE(evaluate(w,"left").value<QObject *>(),retained);
        QVERIFY(evaluate(w,R"JS((function(){
            const old=left, previous=selectedId, count=tabs.length
            createProfile('Other')
            if (!assignProfile(1,1)) return false
            old.pageVisited('http://127.0.0.1:1/late','Stale visit')
            old.newTodayTab('http://127.0.0.1:1/late')
            old.closeRequested()
            old.activated()
            return left!==old && left.accountId===1 && selectedId===previous &&
                   tabs.length===count && !history.some(h=>h.title==='Stale visit')
        })())JS").toBool());
        QTRY_COMPARE(evaluate(w,"left.view.title").toString(),QString("Recovered"));
        QVERIFY(evaluate(w,R"JS((function(){
            const old=left, id=selectedId
            if (!closeTab(current).ok || !restoreTab(id).ok) return false
            old.closeRequested()
            old.newTodayTab('http://127.0.0.1:1/late')
            return left!==old && selectedId===id && left.accountId===1 && tabHost.owns(left)
        })())JS").toBool());
    }

    void pageRequests()
    {
        QTemporaryDir destination;
        QVERIFY(destination.isValid());
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&] {
            auto socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
                    return;
                const auto request = socket->readAll();
                if (request.startsWith("GET /file ")) {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Disposition: attachment; filename=sample.txt\r\n"
                                  "Content-Type: application/octet-stream\r\nConnection: close\r\n\r\nCra test");
                } else {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
                                  "<script>navigator.geolocation.getCurrentPosition(()=>{},"
                                  "e=>document.title='blocked '+e.code)</script>");
                }
                socket->disconnectFromHost();
            });
        });
        BrowserWindow browser;
        browser.left.setDownloadPath(destination.path());
        browser.right.setDownloadPath(destination.path());
        auto window = browser.engine.rootObjects().value(0);
        QVERIFY(window);
        const QString origin = QString("http://127.0.0.1:%1").arg(site.serverPort());
        auto pane = window->findChild<QObject *>("left");
        QVERIFY(pane);
        auto view = pane->findChild<QQuickItem *>("page");
        auto prompt = pane->findChild<QObject *>("permissionPrompt");
        QVERIFY(view && prompt);
        view->setProperty("url", QUrl(origin));
        QTRY_VERIFY_WITH_TIMEOUT(prompt->property("visible").toBool(), 3500);
        QCOMPARE(prompt->property("capability").toString(), "your location");
        QVERIFY(QMetaObject::invokeMethod(prompt, "reject"));
        QTRY_COMPARE(view->property("title").toString(), "blocked 1");
        view->setProperty("url", QUrl(origin + "/file"));
        QTRY_COMPARE_WITH_TIMEOUT(evaluate(window, "downloads.transfers.length").toInt(), 1, 3500);
        QTRY_VERIFY(evaluate(window, "downloads.visible && downloads.busy").toBool());
        QVERIFY(!QFile::exists(destination.filePath("sample.txt")));
        evaluate(window, "downloads.transfers[0].accept()");
        QTRY_VERIFY_WITH_TIMEOUT(!evaluate(window, "downloads.busy").toBool(), 3500);
        QFile file(destination.filePath("sample.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "Cra test");
        evaluate(window, "downloads.close()");
        evaluate(window, "toggleSplit()");
        auto right = window->findChild<QObject *>("right");
        QVERIFY(right);
        right->findChild<QQuickItem *>("page")->setProperty("url", QUrl(origin + "/file"));
        QTRY_COMPARE_WITH_TIMEOUT(evaluate(window, "downloads.transfers.length").toInt(), 2, 3500);
        evaluate(window, "downloads.transfers[0].cancel()");
        QTRY_VERIFY(!evaluate(window, "downloads.busy").toBool());
        QCOMPARE(QDir(destination.path()).entryList(QDir::Files), QStringList{"sample.txt"});
    }

    void videoAndGraphics()
    {
        BrowserWindow browser;
        auto page = browser.engine.rootObjects().value(0);
        QVERIFY(page);
        auto view = page->findChild<QQuickItem *>("page");
        QVERIFY(view);
        const QString media = QFINDTESTDATA("media.html");
        QVERIFY(!media.isEmpty());
        view->setProperty("url", QUrl::fromLocalFile(media));
        QTRY_VERIFY_WITH_TIMEOUT(view->property("title").toString().startsWith("Played;"), 10000);
        qInfo().noquote() << view->property("title").toString();
    }

    void extensionCapability()
    {
        BrowserWindow browser;
        auto manager = browser.left.extensionManager();
        QVERIFY(manager);
        QSignalSpy loaded(manager, &QWebEngineExtensionManager::loadFinished);
        auto folder = QFINDTESTDATA("extension");
        QVERIFY(!folder.isEmpty());
        auto window = browser.engine.rootObjects().value(0);
        QVERIFY(window);
        evaluate(window, "preferences.open()");
        emit browser.transfer.extensionChosen(folder);
        QTRY_VERIFY_WITH_TIMEOUT(!loaded.isEmpty(), 10000);
        const auto extension = loaded.first().first().value<QWebEngineExtensionInfo>();
        QVERIFY2(extension.isLoaded(), qPrintable(extension.error()));
        QVERIFY(extension.actionPopupUrl().isValid());
        QTRY_COMPARE(evaluate(window, "preferences.extensions.length").toInt(), 1);
        evaluate(window, "preferences.showAction(preferences.extensions[0])");
        auto view = window->findChild<QQuickItem *>("extensionAction");
        QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(view->property("title").toString().startsWith("Tab"), 10000);
        qInfo().noquote() << view->property("title").toString();
        manager->unloadExtension(extension);
        QTRY_COMPARE(evaluate(window, "preferences.extensions.length").toInt(), 0);
    }

    void installedExtension()
    {
        const auto folder = QFINDTESTDATA("extension");
        QVERIFY(!folder.isEmpty());
        QString id;
        {
            BrowserWindow browser;
            auto manager = browser.left.extensionManager();
            QSignalSpy installed(manager, &QWebEngineExtensionManager::installFinished);
            manager->installExtension(folder);
            QTRY_VERIFY_WITH_TIMEOUT(!installed.isEmpty(), 10000);
            const auto info = installed.first().first().value<QWebEngineExtensionInfo>();
            QVERIFY2(info.isInstalled(), qPrintable(info.error()));
            id = info.id();
            QTRY_COMPARE(evaluate(browser.engine.rootObjects().first(), "preferences.extensions.length").toInt(), 1);
        }
        {
            BrowserWindow reopened;
            auto root = reopened.engine.rootObjects().first();
            QTRY_VERIFY(evaluate(root, "preferences.extensions[0]?.isEnabled").toBool());
            evaluate(root, "session.enableExtension(preferences.account, preferences.extensions[0], false); preferences.refreshExtensions()");
            QTRY_VERIFY(!evaluate(root, "preferences.extensions[0]?.isEnabled").toBool());
        }
        BrowserWindow next;
        auto manager = next.left.extensionManager();
        auto findInstalled = [&]() {
            for (const auto &entry : manager->extensions())
                if (entry.id() == id) return entry;
            return QWebEngineExtensionInfo();
        };
        QTRY_COMPARE_WITH_TIMEOUT(findInstalled().id(), id, 5000);
        const auto info = findInstalled();
        QVERIFY(!info.isEnabled());
        qInfo() << "Extension installation" << manager->installPath() << info.path() << info.isEnabled();
        evaluate(next.engine.rootObjects().first(), "preferences.open()");
        QTRY_COMPARE(evaluate(next.engine.rootObjects().first(), "preferences.extensions.length").toInt(), 1);
        QVERIFY(info.isInstalled());
        QSignalSpy removed(manager, &QWebEngineExtensionManager::uninstallFinished);
        manager->uninstallExtension(info);
        QTRY_VERIFY_WITH_TIMEOUT(!removed.isEmpty(), 5000);
        QTRY_VERIFY(findInstalled().id().isEmpty());
    }

    void splitBrowser()
    {
        // Same origin in both panes. Initialize the left pane first so sharing
        // its storage with the right pane would be observable.
        QTcpServer site;
        QVERIFY(site.listen(QHostAddress::LocalHost));
        connect(&site, &QTcpServer::newConnection, this, [&] {
            auto socket = site.nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                if (!socket->peek(socket->bytesAvailable()).contains("\r\n\r\n"))
                    return;
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n"
                    "<body><input autofocus onclick='document.title=this.tagName' oninput='document.title=this.value'>"
                    "<a style='position:absolute;top:45px;left:10px' target='_blank' href='/opened'>Open link</a><script>"
                    "let left=location.pathname=='/left';"
                    "document.body.style.background=left?'red':'blue';"
                    "if(left)localStorage.marker='left';"
                    "document.title=localStorage.marker||'isolated';</script>");
                socket->disconnectFromHost();
            });
        });
        BrowserWindow browser;
        QVERIFY(!browser.engine.rootObjects().isEmpty());
        auto window = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(readyForKeys(window));
        auto left = window->findChild<QObject *>("left");
        auto right = window->findChild<QObject *>("right");
        QVERIFY(left && right);
        auto leftPage = left->findChild<QQuickItem *>("page");
        auto rightPage = right->findChild<QQuickItem *>("page");
        QVERIFY(leftPage && rightPage);
        const QString origin = QString("http://127.0.0.1:%1").arg(site.serverPort());
        leftPage->setProperty("url", QUrl(origin + "/left"));
        QTRY_COMPARE_WITH_TIMEOUT(leftPage->property("title").toString(), "left", 15000);
        QTRY_COMPARE(evaluate(window, "history.length").toInt(), 1);
        QCOMPARE(evaluate(window, "history[0].url").toString(), origin + "/left");
        const auto rendererPid = leftPage->property("renderProcessPid").toLongLong();
        QVERIFY(rendererPid > 0 && rendererPid != QCoreApplication::applicationPid());
        QFile status(QString("/proc/%1/status").arg(rendererPid));
        QVERIFY(status.open(QIODevice::ReadOnly));
        const auto flags = status.readAll().split('\n');
        QVERIFY(flags.contains("Seccomp:\t2"));
        QVERIFY(flags.contains("NoNewPrivs:\t1"));
        QVERIFY(QMetaObject::invokeMethod(left, "focusPage"));
        QVERIFY(QMetaObject::invokeMethod(window, "toggleSplit"));
        QVERIFY(QMetaObject::invokeMethod(left, "focusPage"));
        QTest::keyClick(window, Qt::Key_F6);
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        auto address = right->findChild<QQuickItem *>("address");
        QVERIFY(address);
        QTRY_VERIFY(address->hasActiveFocus());
        address->setProperty("text", origin + "/right");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(rightPage->property("title").toString(), "isolated", 15000);
        auto pixelAtCenter = [&](QQuickItem *item) {
            auto shot = window->grabWindow();
            if (shot.isNull()) return QColor();
            QPoint center = (item->mapToScene(item->boundingRect().center()) * shot.devicePixelRatio()).toPoint();
            return shot.pixelColor(center);
        };
        QTRY_COMPARE(pixelAtCenter(leftPage), QColor(Qt::red));
        QTRY_COMPARE(pixelAtCenter(rightPage), QColor(Qt::blue));
        evaluate(window, "boostEditor.edit(left)");
        QTRY_VERIFY(evaluate(window, "boostEditor.visible").toBool());
        evaluate(window, "boostEditor.close()");
        evaluate(window, "storeBoost(boostEditor.key, {contrast:100, css:'body{background:#00ff00 !important}'})");
        QTRY_COMPARE(pixelAtCenter(leftPage), QColor(Qt::green));
        QCOMPARE(pixelAtCenter(rightPage), QColor(Qt::blue));
        evaluate(window, "storeBoost(boostEditor.key, null)");
        QTRY_COMPARE(pixelAtCenter(leftPage), QColor(Qt::red));
        QTest::keyClick(window, Qt::Key_Y, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(evaluate(window, "stacked && right.y > 0 && right.x === 0").toBool());
        QTRY_COMPARE(pixelAtCenter(leftPage), QColor(Qt::red));
        QTRY_COMPARE(pixelAtCenter(rightPage), QColor(Qt::blue));
        auto divider = window->findChild<QQuickItem *>("splitDivider");
        QVERIFY(divider);
        auto center = divider->mapToScene(divider->boundingRect().center()).toPoint();
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, center);
        QTest::mouseMove(window, center + QPoint(0, 40));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, center + QPoint(0, 40));
        QTRY_VERIFY(evaluate(window, "splitRatio > 0.5").toBool());
        QTest::keyClick(window, Qt::Key_Y, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(evaluate(window, "!stacked && right.x > 0 && right.y === 0").toBool());
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(evaluate(window, "activePane === left").toBool());
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(evaluate(window, "activePane === right").toBool());
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          rightPage->mapToScene(QPointF(30, 18)).toPoint());
        QTRY_COMPARE(rightPage->property("title").toString(), "INPUT");
        QTest::keyClick(window, 'x');
        QTRY_COMPARE(rightPage->property("title").toString(), "x");
        QCOMPARE(leftPage->property("title").toString(), "left");
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                          leftPage->mapToScene(QPointF(28, 52)).toPoint());
        QTRY_COMPARE(evaluate(window, "tabs.length").toInt(), 2);
        QTRY_COMPARE(evaluate(window, "current.url").toString(), origin + "/opened");
        QTRY_COMPARE(evaluate(window, "left.view.title").toString(), "left");
    }

    void commandTargetsAndRetries()
    {
        BrowserWindow browser;
        auto w = browser.engine.rootObjects().value(0);
        QVERIFY(w);
        const QString open = "tabCommands.dispatch('tab.open',{url:'http://127.0.0.1:1/retry'},'request1')";
        QVERIFY(evaluate(w,open+".ok").toBool());
        const auto original = evaluate(w,open+".id").toInt();
        QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
        QCOMPARE(evaluate(w,"tabCommands.dispatch('tab.select',{id:1},'request1').error").toString(),
                 QString("request_conflict"));
        QCOMPARE(evaluate(w,"tabCommands.dispatch('tab.open',{url:'file:///denied'}).error").toString(),
                 QString("invalid_url"));
        QCOMPARE(evaluate(w,"tabCommands.dispatch('tab.select',{id:'1'}).error").toString(),
                 QString("missing_tab"));
        QCOMPARE(evaluate(w,"tabCommands.dispatch('tab.suspend').error").toString(),QString("disabled"));
        evaluate(w,"spaces=spaces.concat(['Other'])");
        auto key = evaluate(w,"spaceKeys[1]").toString();
        evaluate(w,"reorderSpace(1,0)");
        const auto move = QString("tabCommands.dispatch('tab.move',{id:%1,spaceKey:'%2'},'request2')")
                          .arg(original).arg(key);
        QVERIFY(evaluate(w,move+".ok").toBool());
        QCOMPARE(evaluate(w,"space").toInt(),1);
        QVERIFY(evaluate(w,QString("tabCommands.dispatch('space.switch',{spaceKey:'%1'}).ok").arg(key)).toBool());
        QCOMPARE(evaluate(w,"selectedId").toInt(),original);
        QVERIFY(evaluate(w,"removeSpace(0).ok").toBool());
        QCOMPARE(evaluate(w,QString("tabCommands.dispatch('space.switch',{spaceKey:'%1'}).error").arg(key)).toString(),
                 QString("missing_space"));
        QCOMPARE(evaluate(w,"archive.length").toInt(),1);
        QVERIFY(evaluate(w,"restoreTab().ok").toBool());
        QCOMPARE(evaluate(w,"selectedId").toInt(),original);
        QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
        QVERIFY(!browser.session.load().contains("request1"));
    }

    void ownershipRoundTrip_data()
    {
        QTest::addColumn<int>("openCount");
        QTest::addColumn<int>("archiveCount");
        for (int n : {20,1000})
            for (int a : {0,10000})
                QTest::addRow("%d-open-%d-archived",n,a) << n << a;
    }

    void ownershipRoundTrip()
    {
        QFETCH(int,openCount);
        QFETCH(int,archiveCount);
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        // Both accounts have the same origin. Compare logical identities, never
        // just counts or a URL match. Exclude visit times changed by activation.
        const QString projection = R"JS((function() {
            function owner(i) {
                const account = profileIds[i] || 0
                return [spaceKeys[i],profileKeys[account],profileFor(account).storageName]
            }
            const record = t => [t.id,owner(t.space),t.url,t.home,t.folder,t.favorite,t.alias || '']
            return JSON.stringify([selectedId,owner(space),left.paneProfile.storageName,
                spaces.map((name,i) => [name,owner(i),routes[i]]).sort(),
                tabs.map(record),archive.map(record),
                history.map(h => [profileKeys[h.account || 0],h.url,h.title])])
        })())JS";
        QString expected;
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            const auto seed = QString(R"JS((function() {
                archiveHours = 0
                spaces = ['Home','Studio']
                createProfile('Office')
                profileIds = [0,1]
                routes = [['home.example'],['work.example']]
                const url = 'https://shared.example/item'
                const item = id => ({id, space:id % 2, url, home:url+'/pin/'+id,
                    folder:id % 3 ? 'Project' : '', favorite:id % 3 === 0,
                    title:'Item '+id, visited:Date.now()})
                const open = [current]
                for (let id=2; id<=%1; ++id) open.push(item(id))
                tabs = open
                const closed = []
                for (let id=%1+1; id<=%1+%2; ++id) closed.push(item(id))
                archive = closed
                nextId = %1+%2+1
                history = [0,1].map(account => ({url,title:'Visit '+account,account}))
                return save()
            })())JS").arg(openCount).arg(archiveCount);
            QVERIFY(evaluate(w,seed).toBool());
            expected = evaluate(w,projection).toString();
            QVERIFY(expected.contains("profile-1") && expected.contains("left"));
            evaluate(w,"profileIds=[1,0]");
            QVERIFY(evaluate(w,projection).toString()!=expected);
            evaluate(w,"profileIds=[0,1]");
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(evaluate(w,projection).toString()==expected);
            QVERIFY(evaluate(w,"reorderSpace(0,1)").toBool());
            QVERIFY(evaluate(w,projection).toString()==expected);
            const auto stored = QJsonDocument::fromJson(browser.session.load().toUtf8()).object();
            QCOMPARE(stored["profileIds"].toArray(), (QJsonArray{1,0}));
            const auto mapping = stored["profileOwnership"].toObject();
            QCOMPARE(mapping["storageKeys"],stored["profileKeys"]);
            const auto first = mapping["links"].toArray().first().toArray();
            QCOMPARE(first.at(0),stored["spaceKeys"].toArray().first());
            QCOMPARE(first.at(1),stored["profileKeys"].toArray().last());
            evaluate(w,"tabs[1].alias='Edited in SQLite'; touchTab(tabs[1])");
            QVERIFY(evaluate(w,"save()").toBool());
            expected = evaluate(w,projection).toString();
            QVERIFY(expected.contains("Edited in SQLite"));
        }
        QVERIFY(Store::migrate(dir,true));
        for (int restart=0; restart<2; ++restart) {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && !browser.session.sqlite());
            QVERIFY(evaluate(w,projection).toString()==expected);
            QCOMPARE(evaluate(w,"space").toInt(),1);
            QVERIFY(evaluate(w,"save()").toBool());
        }
    }

    void clearConfirmationAndBackup()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const auto path=dir+"/sidebar.json";
        const auto backup=path+".bak";
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w,"spaces=['Home','Office']; createProfile('Office')");
            QVERIFY(evaluate(w,"assignProfile(1,1)").toBool());
            evaluate(w,"rememberPage('https://same.example/','HomeVisit',0)");
            evaluate(w,"rememberPage('https://same.example/','OfficeVisit',1)");
            QVERIFY(evaluate(w,"save()").toBool());
            evaluate(w,"library.showSection(0); library.confirmClear()");
            auto prompt=w->findChild<QObject *>("confirmLibraryClear");
            QVERIFY(prompt && prompt->property("visible").toBool());
            evaluate(w,"switchSpace(1)");
            QCOMPARE(evaluate(w,"profileId").toInt(),1);
            QVERIFY(QMetaObject::invokeMethod(prompt,"accept"));
            QCOMPARE(evaluate(w,"history.length").toInt(),2);
            evaluate(w,"library.close(); switchSpace(0)");
            QVERIFY(evaluate(w,"save()").toBool());
        }
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w);
            const auto before=browser.session.load();
            // An unremovable fallback must block the primary replacement.
            QVERIFY(QDir().mkdir(backup));
            evaluate(w,"library.clearHistory()");
            QVERIFY(evaluate(w,"saveFailed").toBool());
            QCOMPARE(browser.session.load(),before);
            QCOMPARE(evaluate(w,"history.length").toInt(),2);
            QVERIFY(QDir().rmdir(backup));
            QVERIFY(QFile::copy(path,backup));
            evaluate(w,"library.clearHistory()");
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(!QFile::exists(backup));
            const auto after=browser.session.load();
            QVERIFY(!after.contains("HomeVisit") && after.contains("OfficeVisit"));
        }
        BrowserWindow restored;
        auto w=restored.engine.rootObjects().value(0);
        QVERIFY(w);
        QCOMPARE(evaluate(w,"history.length").toInt(),1);
        QCOMPARE(evaluate(w,"library.history.length").toInt(),0);
        evaluate(w,"switchSpace(1)");
        QCOMPARE(evaluate(w,"library.history[0].title").toString(),QString("OfficeVisit"));
    }

    void historyRetentionAndCleanupRestart()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const auto backup=dir+"/sidebar.json.bak";
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w);
            QVERIFY(evaluate(w,R"JS((function(){
                createProfile('Office')
                const visits=[]
                for (let i=0;i<500;++i)
                    visits.push({url:'https://same.example/'+Math.floor(i/2),title:'Visit '+i,account:i%2})
                history=visits
                return save()
            })())JS").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            evaluate(w,"rememberPage('https://same.example/0','Updated',0)");
            evaluate(w,"rememberPage('https://same.example/new','Newest',1)");
            QVERIFY(evaluate(w,"save()").toBool());
            const auto visits=QJsonDocument::fromJson(browser.session.load().toUtf8()).object()["history"].toArray();
            QCOMPARE(visits.size(),500);
            QCOMPARE(visits.first().toObject()["title"].toString(),QString("Newest"));
            QCOMPARE(visits.at(1).toObject()["title"].toString(),QString("Updated"));
            QCOMPARE(visits.at(2).toObject()["title"].toString(),QString("Visit 1"));
            QCOMPARE(visits.last().toObject()["title"].toString(),QString("Visit 498"));
            QVERIFY(QDir().mkdir(backup));
            evaluate(w,"library.clearHistory()");
            QVERIFY(evaluate(w,"cleanupPending").toBool());
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"history.length").toInt(),250);
            QCOMPARE(evaluate(w,"library.history.length").toInt(),0);
        }
        QVERIFY(!Store::migrate(dir,true));
        QVERIFY(QDir().rmdir(backup));
        QFile stale(backup);
        QVERIFY(stale.open(QIODevice::WriteOnly));
        stale.write("StaleVisit");
        stale.close();
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(!evaluate(w,"cleanupPending").toBool());
            QVERIFY(!QFile::exists(backup));
            QCOMPARE(evaluate(w,"history.length").toInt(),250);
            QVERIFY(evaluate(w,"history.every(v => v.account===1)").toBool());
            QVERIFY(!browser.session.load().contains("Updated"));
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow restored;
        auto w=restored.engine.rootObjects().value(0);
        QVERIFY(w && !restored.session.sqlite());
        QVERIFY(evaluate(w,"assignProfile(0,1)").toBool());
        QCOMPARE(evaluate(w,"library.history.length").toInt(),250);
        QCOMPARE(evaluate(w,"library.history[0].title").toString(),QString("Newest"));
        QCOMPARE(evaluate(w,"library.history[249].title").toString(),QString("Visit 497"));
    }

    void pinnedPrivacyClear()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const auto path=dir+"/sidebar.json";
        const auto backup=path+".bak";
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w,"archiveHours=0; createProfile('Office')");
            evaluate(w,"rememberPage('https://same.example/test','EraseHistory',0)");
            evaluate(w,"rememberPage('https://same.example/test','KeepHistory',1)");
            evaluate(w,"newTab('http://127.0.0.1:1/EraseArchive'); closeTab(current)");
            QCOMPARE(evaluate(w,"archive.length").toInt(),1);
            QVERIFY(evaluate(w,"save()").toBool());
        }
        QVERIFY(QFile::copy(path,backup));
        QVERIFY(Store::migrate(dir,false));
        sqlite3 *reader=nullptr;
        QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&reader),SQLITE_OK);
        auto close=qScopeGuard([&]{sqlite3_close(reader);});
        auto sql=[&](const char *query) {
            return sqlite3_exec(reader,query,nullptr,nullptr,nullptr)==SQLITE_OK;
        };
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(sql("CREATE TRIGGER deny_clear BEFORE DELETE ON archived_tabs "
                        "BEGIN SELECT RAISE(ABORT,'archive clear'); END;"));
            const auto before=browser.session.load();
            evaluate(w,"library.clearArchive()");
            QVERIFY(evaluate(w,"saveFailed").toBool());
            QVERIFY(!evaluate(w,"cleanupPending").toBool());
            QCOMPARE(browser.session.load(),before);
            QVERIFY(QFile::exists(path) && QFile::exists(backup));
            QVERIFY(sql("DROP TRIGGER deny_clear; BEGIN; SELECT * FROM archived_tabs; "
                        "SELECT * FROM history_entries;"));
            evaluate(w,"library.clearArchive()");
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QVERIFY(evaluate(w,"cleanupPending").toBool());
            QVERIFY(!QFile::exists(path) && !QFile::exists(backup));
            evaluate(w,"library.clearHistory()");
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(evaluate(w,"cleanupPending").toBool());
            const auto after=browser.session.load();
            QVERIFY(after.contains("KeepHistory") && !after.contains("EraseHistory") &&
                    !after.contains("EraseArchive"));
        }
        QVERIFY(!Store::migrate(dir,true));
        QVERIFY(QFile::exists(dir+"/storage.sqlite"));
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(evaluate(w,"cleanupPending").toBool());
            QCOMPARE(evaluate(w,"archive.length").toInt(),0);
            QCOMPARE(evaluate(w,"history.length").toInt(),1);
            QVERIFY(sql("ROLLBACK"));
            QCOMPARE(sqlite3_close(reader),SQLITE_OK);
            reader=nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(!evaluate(w,"cleanupPending").toBool(),6000);
            QVERIFY(!QFile::exists(backup));
        }
        QVERIFY(Store::migrate(dir,true));
        for (int i=0; i<2; ++i) {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && !browser.session.sqlite());
            const auto data=browser.session.load();
            QVERIFY(data.contains("KeepHistory") && !data.contains("EraseHistory") &&
                    !data.contains("EraseArchive"));
            QVERIFY(evaluate(w,"save()").toBool());
        }
    }

    void historyProfileOwnership()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QString workKey;
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w,"spaces=['Personal','Work']; createProfile('Office')");
            QVERIFY(evaluate(w,"assignProfile(1,1)").toBool());
            workKey = evaluate(w,"profileKeys[1]").toString();
            QVERIFY(!workKey.isEmpty());
            evaluate(w,"rememberPage('https://same.example/page','Private visit',0)");
            evaluate(w,"rememberPage('https://same.example/page','Office visit',1)");
            QVERIFY(evaluate(w,"save()").toBool());
            QCOMPARE(evaluate(w,"history.length").toInt(),2);
            const auto state = QJsonDocument::fromJson(browser.session.load().toUtf8()).object();
            QCOMPARE(state["history"].toArray().first().toObject()["profileKey"].toString(),workKey);
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(evaluate(w,"reorderSpace(1,0)").toBool());
            QCOMPARE(evaluate(w,"library.history[0].title").toString(),QString("Private visit"));
            QVERIFY(evaluate(w,"save()").toBool());
            sqlite3 *db = nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&db),SQLITE_OK);
            auto close = qScopeGuard([&]{sqlite3_close(db);});
            QVERIFY(sqlite3_exec(db,"CREATE TRIGGER deny_trim BEFORE DELETE ON history_profiles "
                "BEGIN SELECT RAISE(ABORT,'history trimmed'); END;",nullptr,nullptr,nullptr)==SQLITE_OK);
            const auto before = browser.session.load();
            evaluate(w,"library.clearHistory()");
            QVERIFY(evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"history.length").toInt(),2);
            QCOMPARE(browser.session.load(),before);
            QVERIFY(sqlite3_exec(db,"DROP TRIGGER deny_trim",nullptr,nullptr,nullptr)==SQLITE_OK);
            evaluate(w,"library.clearHistory()");
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"library.history.length").toInt(),0);
            QCOMPARE(evaluate(w,"history.length").toInt(),1);
            // The visit remains tied to its original profile without a space.
            QVERIFY(evaluate(w,"mergeSpace(0,1).ok").toBool());
            QCOMPARE(evaluate(w,"library.history.length").toInt(),0);
        }
        for (bool sqlite : {true,false}) {
            if (!sqlite) QVERIFY(Store::migrate(dir,true));
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite()==sqlite);
            const auto data=browser.session.load();
            QVERIFY(!data.contains("Private visit"));
            const auto visits=QJsonDocument::fromJson(data.toUtf8()).object()["history"].toArray();
            QCOMPARE(visits.size(),1);
            QCOMPARE(visits.first().toObject()["profileKey"].toString(),workKey);
            QCOMPARE(visits.first().toObject()["account"].toInt(),1);
            QVERIFY(evaluate(w,"assignProfile(0,1)").toBool());
            QCOMPARE(evaluate(w,"library.history[0].title").toString(),QString("Office visit"));
        }
    }

    void itemOwnershipAcrossCommands()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QString home, office;
        int id;
        {
            BrowserWindow seed;
            auto w = seed.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w,"archiveHours=0; spaces=['Home','Office']; createProfile('Work')");
            QVERIFY(evaluate(w,"assignProfile(1,1)").toBool());
            home = evaluate(w,"spaceKeys[0]").toString();
            office = evaluate(w,"spaceKeys[1]").toString();
            QVERIFY(home!=office && !home.isEmpty() && !office.isEmpty());
            evaluate(w,"newTab('http://127.0.0.1:1/shared')");
            id = evaluate(w,"selectedId").toInt();
            QVERIFY(evaluate(w,"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        const auto owner = [id](BrowserWindow &browser, const char *collection) {
            const auto state = QJsonDocument::fromJson(browser.session.load().toUtf8()).object();
            for (const auto value : state.value(collection).toArray()) {
                const auto item = value.toObject();
                if (item["id"].toInt()==id) return item["spaceKey"].toString();
            }
            return QString();
        };
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QCOMPARE(owner(browser,"tabs"),home);
            QVERIFY(evaluate(w,"moveTab(current,1).ok").toBool());
            QCOMPARE(owner(browser,"tabs"),office);
            evaluate(w,"switchSpace(1)");
            QCOMPARE(evaluate(w,"selectedId").toInt(),id);
            QCOMPARE(evaluate(w,"left.paneProfile.storageName").toString(),QString("profile-1"));
            sqlite3 *db = nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&db),SQLITE_OK);
            auto close = qScopeGuard([&]{sqlite3_close(db);});
            QVERIFY(sqlite3_exec(db,"CREATE TRIGGER fail_item BEFORE INSERT ON item_spaces "
                "WHEN new.archived=1 BEGIN SELECT RAISE(ABORT,'archive link'); END;",
                nullptr,nullptr,nullptr)==SQLITE_OK);
            const auto view = evaluate(w,"left.view").value<QObject *>();
            QVERIFY(view);
            QCOMPARE(evaluate(w,"closeTab(current).error").toString(),QString("save_failed"));
            QCOMPARE(evaluate(w,"left.view").value<QObject *>(),view);
            QCOMPARE(owner(browser,"tabs"),office);
            QCOMPARE(evaluate(w,"archive.length").toInt(),0);
            QVERIFY(sqlite3_exec(db,"DROP TRIGGER fail_item",nullptr,nullptr,nullptr)==SQLITE_OK);
            QVERIFY(evaluate(w,"closeTab(current).ok").toBool());
            QCOMPARE(owner(browser,"archive"),office);
            // Selection and reorder leave every item attached to its key.
            QVERIFY(sqlite3_exec(db,"CREATE TRIGGER no_relink BEFORE DELETE ON item_spaces "
                "BEGIN SELECT RAISE(ABORT,'unchanged owner'); END;",
                nullptr,nullptr,nullptr)==SQLITE_OK);
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(evaluate(w,"reorderSpace(1,0)").toBool());
            QCOMPARE(owner(browser,"archive"),office);
            QVERIFY(sqlite3_exec(db,"DROP TRIGGER no_relink",nullptr,nullptr,nullptr)==SQLITE_OK);
        }
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QCOMPARE(owner(browser,"archive"),office);
            QVERIFY(evaluate(w,"mergeSpace(0,1).ok").toBool());
            QCOMPARE(owner(browser,"archive"),home);
            QVERIFY(evaluate(w,"restoreTab().ok").toBool());
            QCOMPARE(owner(browser,"tabs"),home);
            QCOMPARE(evaluate(w,"selectedId").toInt(),id);
            QCOMPARE(evaluate(w,"left.paneProfile.storageName").toString(),QString("left"));
            QVERIFY(evaluate(w,"closeTab(current).ok").toBool());
        }
        QVERIFY(Store::migrate(dir,true));
        for (int restart=0; restart<2; ++restart) {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && !browser.session.sqlite());
            QCOMPARE(owner(browser,restart ? "tabs" : "archive"),home);
            if (!restart) QVERIFY(evaluate(w,"restoreTab().ok").toBool());
            QCOMPARE(evaluate(w,"selectedId").toInt(),id);
            QCOMPARE(evaluate(w,"left.paneProfile.storageName").toString(),QString("left"));
        }
    }

    void sharedProfileOwnership()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0),"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        QString spaceKey, profileKey;
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            evaluate(w,"spaces=spaces.concat(['Office','Shared'])");
            QVERIFY(evaluate(w,R"JS(assignProfile(1,1,{profiles:profiles.concat(['Work']),
                profileKeys:profileKeys.concat([session.newIdentity()])}))JS").toBool());
            QVERIFY(evaluate(w,"assignProfile(2,1)").toBool());
            spaceKey = evaluate(w,"spaceKeys[1]").toString();
            profileKey = evaluate(w,"profileKeys[1]").toString();
            QVERIFY(!spaceKey.isEmpty() && !profileKey.isEmpty());
            evaluate(w,"switchSpace(1)");
            QVERIFY(evaluate(w,"reorderSpace(1,0)").toBool());
            QVERIFY(evaluate(w,"mergeSpace(2,0).ok").toBool());
            QVERIFY(evaluate(w,"removeSpace(1).ok").toBool());
            QVERIFY(evaluate(w,"save()").toBool());
        }
        for (bool sqlite : {true,false}) {
            if (!sqlite) QVERIFY(Store::migrate(dir,true));
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite()==sqlite);
            QCOMPARE(evaluate(w,"spaces.length").toInt(),1);
            QCOMPARE(evaluate(w,"spaceKeys[0]").toString(),spaceKey);
            QCOMPARE(evaluate(w,"profileKeys[profileId]").toString(),profileKey);
            QCOMPARE(evaluate(w,"left.paneProfile.storageName").toString(),QString("profile-1"));
        }
    }

    void damagedDatabaseRecovery()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        const auto db=dir+"/browser.db";
        QTemporaryDir copies;
        QVERIFY(copies.isValid());
        const auto verified=copies.filePath("verified.db");
        const auto damaged=copies.filePath("damaged.db");
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w && evaluate(w,"spaces=['Retained']; save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow updated;
            auto w=updated.engine.rootObjects().value(0);
            QVERIFY(w && evaluate(w,"spaces=['Latest']; save()").toBool());
        }
        QCOMPARE(Store::inspect(dir),Store::Inspection::Healthy);
        QVERIFY(QFile::copy(db,verified));
        QVERIFY(QFile::resize(db,100));
        for (int attempt=0;attempt<2;++attempt) {
            BrowserWindow broken;
            auto w=broken.engine.rootObjects().value(0);
            QVERIFY(w && w->property("damaged").toBool());
            QVERIFY(!w->property("recovered").toBool());
            QVERIFY(!broken.session.usable());
            QVERIFY(broken.session.load(true).isEmpty());
            QVERIFY(!evaluate(w,"save()").toBool());
            QCOMPARE(QFileInfo(db).size(),100);
        }
        {
            BrowserWindow isolated(true);
            auto w=isolated.engine.rootObjects().value(0);
            QVERIFY(w && !w->property("damaged").toBool());
            QVERIFY(isolated.session.load().isEmpty());
            QCOMPARE(QFileInfo(db).size(),100);
        }
        QVERIFY(!Store::migrate(dir,true));
        QVERIFY(QFile::rename(db,damaged));
        QVERIFY(QFile::copy(verified,db));
        for (bool sqlite:{true,false}) {
            if (!sqlite) QVERIFY(Store::migrate(dir,true));
            for (int attempt=0;attempt<2;++attempt) {
                BrowserWindow reopened;
                auto w=reopened.engine.rootObjects().value(0);
                QVERIFY(w && reopened.session.sqlite()==sqlite);
                QCOMPARE(evaluate(w,"spaces[0]").toString(),QString("Latest"));
                QVERIFY(!w->property("damaged").toBool());
            }
        }
        QCOMPARE(QFileInfo(damaged).size(),100);
    }

    void sqliteRoundTrip()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QString identity;
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            identity = evaluate(w,"spaceKeys[0]").toString();
            QVERIFY(!identity.isEmpty());
            evaluate(w,"spaces=spaces.concat(['Second'])");
            evaluate(w,"reorderSpace(0,1)");
            QCOMPARE(evaluate(w,"spaceKeys[1]").toString(),identity);
            evaluate(w,"archiveHours=0");
            evaluate(w, "newTab('http://127.0.0.1:1/item')");
            QVERIFY(evaluate(w, "save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(!Store::migrate(dir,true));
            QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
            QVERIFY(evaluate(w,"save()").toBool());
            sqlite3 *other = nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&other),SQLITE_OK);
            auto closeDb = qScopeGuard([&]{sqlite3_close(other);});
            auto sql = [&](const char *query) {
                return sqlite3_exec(other,query,nullptr,nullptr,nullptr)==SQLITE_OK;
            };
            // No archive writes while renaming. Abort a real archive mid-transaction.
            QVERIFY(sql("CREATE TRIGGER deny_archive BEFORE INSERT ON archived_tabs "
                        "BEGIN SELECT RAISE(ABORT,'archive touched'); END;"));
            QVERIFY(evaluate(w,"(function(){current.alias='before';touchTab(current);return save()})()").toBool());
            evaluate(w,"closeTab(current)");
            QVERIFY(evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
            QCOMPARE(evaluate(w,"archive.length").toInt(),0);
            QCOMPARE(evaluate(w,"current.alias").toString(),QString("before"));
            QVERIFY(browser.session.load().contains("before"));
            const auto activeView = evaluate(w,"left.view").value<QObject *>();
            QVERIFY(activeView);
            const auto before = browser.session.load();
            for (const auto &operation : {"archiveToday()", "removeSpace(space)"}) {
                QCOMPARE(evaluate(w,QString(operation)+".error").toString(),QString("save_failed"));
                QCOMPARE(evaluate(w,"left.view").value<QObject *>(),activeView);
                QCOMPARE(evaluate(w,"spaceKeys[1]").toString(),identity);
                QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
                QCOMPARE(evaluate(w,"archive.length").toInt(),0);
                QCOMPARE(browser.session.load(),before);
            }
            QVERIFY(sql("DROP TRIGGER deny_archive"));
            // Abort after inserting a new slot and replacing the first owner.
            QVERIFY(sql("CREATE TRIGGER reject_owner BEFORE INSERT ON space_profiles WHEN new.position=1 "
                        "BEGIN SELECT RAISE(ABORT,'relink failed'); END;"));
            QVERIFY(!evaluate(w,R"JS(assignProfile(1,1,{profiles:profiles.concat(['Work']),
                profileKeys:profileKeys.concat([session.newIdentity()])}))JS").toBool());
            QCOMPARE(evaluate(w,"left.view").value<QObject *>(),activeView);
            QCOMPARE(browser.session.load(),before);
            QVERIFY(sql("DROP TRIGGER reject_owner"));
            QVERIFY(sql("BEGIN IMMEDIATE"));
            QVERIFY(!evaluate(w,"reorderSpace(1,0)").toBool());
            QVERIFY(!evaluate(w,R"JS(assignProfile(1,1,{profiles:profiles.concat(['Work']),
                profileKeys:profileKeys.concat([session.newIdentity()])}))JS").toBool());
            QCOMPARE(evaluate(w,"profiles.length").toInt(),1);
            QCOMPARE(evaluate(w,"profileId").toInt(),0);
            QCOMPARE(evaluate(w,"left.view").value<QObject *>(),activeView);
            QCOMPARE(evaluate(w,"spaceKeys[1]").toString(),identity);
            QCOMPARE(browser.session.load(),before);
            for (const auto &operation : {"mergeSpace(1,0)", "moveTab(current,0)"}) {
                QCOMPARE(evaluate(w,QString(operation)+".error").toString(),QString("save_failed"));
                QCOMPARE(evaluate(w,"spaceKeys[1]").toString(),identity);
                QCOMPARE(evaluate(w,"current.space").toInt(),1);
                QCOMPARE(evaluate(w,"left.view").value<QObject *>(),activeView);
            }
            QVERIFY(sql("ROLLBACK"));
            QVERIFY(evaluate(w,"save()").toBool());
            evaluate(w,"closeTab(current)");
            QCOMPARE(evaluate(w,"archive.length").toInt(),1);
        }
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            QCOMPARE(evaluate(w,"archive.length").toInt(),1);
            evaluate(w,"restoreTab()");
            QCOMPARE(evaluate(w,"tabs.length").toInt(),2);
            const auto before = evaluate(w,"visibleRows.structuralChanges").toInt();
            QVERIFY(evaluate(w,R"JS((function() {
                for (let i=0; i<150; ++i) {
                    current.alias = "queued-" + i
                    touchTab(current)
                    if (!save(false)) return false
                }
                return true
            })())JS").toBool());
            QTRY_VERIFY_WITH_TIMEOUT(browser.session.load().contains("queued-149"),4000);
            // The worker can commit before the UI receives writeDrained. Until
            // then save(false) coalesces into the timer instead of submitting.
            QTRY_VERIFY(!browser.session.writePending());
            evaluate(w,"current.alias='saved edit'");
            evaluate(w,"touchTab(current)");
            QVERIFY(evaluate(w,"save(false)").toBool());
            QCOMPARE(evaluate(w,"visibleRows.structuralChanges").toInt(),before);
            QVERIFY(browser.session.load().contains("saved edit"));
            const auto wal = dir+"/browser.db-wal";
            evaluate(w,"rememberPage('https://erase.example/test','EraseMarkerForTest')");
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(QFileInfo(wal).size()>0);
            QVERIFY(browser.session.load().contains("EraseMarkerForTest"));
            evaluate(w,"library.clearHistory()");
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QVERIFY(!browser.session.load().contains("EraseMarkerForTest"));
            QVERIFY(!QFile::exists(dir+"/sidebar.json"));
            QVERIFY(!QFile::exists(dir+"/sidebar.json.bak"));
            QCOMPARE(QFileInfo(wal).size(),0);
            QFile mainDb(dir+"/browser.db");
            QVERIFY(mainDb.open(QIODevice::ReadOnly));
            QVERIFY(!mainDb.readAll().contains("EraseMarkerForTest"));
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow browser;
        auto w = browser.engine.rootObjects().value(0);
        QVERIFY(w && !browser.session.sqlite());
        QCOMPARE(evaluate(w,"current.alias").toString(),QString("saved edit"));
        QCOMPARE(evaluate(w,"spaceKeys[1]").toString(),identity);
        QCOMPARE(evaluate(w,"archive.length").toInt(),0);
    }

    void indexedArchiveCommands()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w);
            QVERIFY(evaluate(w,R"JS((function(){
                archiveHours=0
                const make = id => ({id,space:0,url:'http://127.0.0.1:1/story/'+id,title:'Story '+id,
                    home:'',folder:'',favorite:false,visited:1700000000000+id})
                const open=[current], closed=[]
                for (let id=2; id<=201; ++id) open.push(make(id))
                for (let id=202; id<=10201; ++id) closed.push(make(id))
                tabs=open; archive=closed; nextId=10202
                rememberPage('https://history.example/test','Visit',0)
                return save()
            })())JS").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            evaluate(w,"newTab('about:blank')");
            QVERIFY(evaluate(w,"selectedId").toInt()!=1);
            QVERIFY(evaluate(w,"save()").toBool());
            sqlite3 *db = nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&db),SQLITE_OK);
            auto close = qScopeGuard([&]{sqlite3_close(db);});
            const auto sql = [&](const char *query) {
                return sqlite3_exec(db,query,nullptr,nullptr,nullptr)==SQLITE_OK;
            };
            // Fail after dropping an archive row but before its ownership
            // link is removed. Full retry must retain selection and ordering.
            const auto before=browser.session.load();
            QVERIFY(sql("CREATE TRIGGER deny_restore BEFORE DELETE ON item_spaces "
                        "WHEN old.id=5201 BEGIN SELECT RAISE(ABORT,'restore'); END;"));
            QCOMPARE(evaluate(w,"restoreTab(5201).error").toString(),QString("save_failed"));
            QCOMPARE(browser.session.load(),before);
            QCOMPARE(evaluate(w,"archive[4999].id").toInt(),5201);
            QVERIFY(evaluate(w,"writer.allTabs && writer.archiveDirty && writer.historyDirty").toBool());
            QVERIFY(sql("DROP TRIGGER deny_restore"));
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(sql("CREATE TABLE trace(op TEXT);"
                "CREATE TRIGGER arc_add AFTER INSERT ON archived_tabs BEGIN INSERT INTO trace VALUES('add'); END;"
                "CREATE TRIGGER arc_edit AFTER UPDATE ON archived_tabs BEGIN INSERT INTO trace VALUES('edit'); END;"
                "CREATE TRIGGER arc_del AFTER DELETE ON archived_tabs BEGIN INSERT INTO trace VALUES('del'); END;"
                "CREATE TRIGGER hist_link BEFORE INSERT ON history_profiles "
                "BEGIN SELECT RAISE(ABORT,'history relinked'); END;"
                "CREATE TRIGGER hist_edit BEFORE UPDATE ON history_entries "
                "BEGIN SELECT RAISE(ABORT,'history touched'); END;"));
            const auto count = [&](const char *query) {
                sqlite3_stmt *stmt=nullptr;
                if (sqlite3_prepare_v2(db,query,-1,&stmt,nullptr)!=SQLITE_OK) return -1;
                const int result=sqlite3_step(stmt)==SQLITE_ROW ? sqlite3_column_int(stmt,0) : -1;
                sqlite3_finalize(stmt);
                return result;
            };
            evaluate(w,"selectTab(1)");
            QVERIFY(evaluate(w,"save()").toBool());
            QCOMPARE(count("SELECT count(*) FROM trace"),0);
            const auto wal=dir+"/browser.db-wal";
            qint64 peak=QFileInfo(wal).size();
            QElapsedTimer timer;
            timer.start();
            QVERIFY(evaluate(w,"restoreTab(5201).ok").toBool());
            const auto restore=timer.elapsed();
            peak=qMax(peak,QFileInfo(wal).size());
            QCOMPARE(count("SELECT count(*) FROM trace"),1);
            QCOMPARE(count("SELECT count(*) FROM trace WHERE op='del'"),1);
            QCOMPARE(evaluate(w,"archive[4999].id").toInt(),5202);
            QVERIFY(sql("DELETE FROM trace"));
            timer.restart();
            QVERIFY(evaluate(w,"archiveToday(5201).ok").toBool());
            const auto bulk=timer.elapsed();
            peak=qMax(peak,QFileInfo(wal).size());
            QCOMPARE(count("SELECT count(*) FROM trace WHERE op='add'"),200);
            QCOMPARE(count("SELECT count(*) FROM trace WHERE op='del'"),199);
            QCOMPARE(count("SELECT count(*) FROM trace WHERE op='edit'"),0);
            QCOMPARE(evaluate(w,"archive.length").toInt(),10000);
            QCOMPARE(evaluate(w,"archive[0].id").toInt(),201);
            QCOMPARE(evaluate(w,"archive[199].id").toInt(),2);
            QCOMPARE(evaluate(w,"archive[200].id").toInt(),202);
            QCOMPARE(evaluate(w,"archive[9999].id").toInt(),10002);
            QVERIFY(sql("DROP TRIGGER hist_link; DROP TRIGGER hist_edit; DROP TABLE trace;"
                        "DROP TRIGGER arc_add; DROP TRIGGER arc_edit; DROP TRIGGER arc_del;"));
            timer.restart();
            QCOMPARE(sqlite3_wal_checkpoint_v2(db,"main",SQLITE_CHECKPOINT_TRUNCATE,nullptr,nullptr),SQLITE_OK);
            qInfo()<<"ARCHIVE restore-ms bulk-ms sampled-wal-bytes truncate-us"
                   <<restore<<bulk<<peak<<timer.nsecsElapsed()/1000;
        }
        {
            BrowserWindow browser;
            auto w = browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QCOMPARE(evaluate(w,"archive.length").toInt(),10000);
            QCOMPARE(evaluate(w,"archive[9999].id").toInt(),10002);
            evaluate(w,"library.clearArchive()");
            QVERIFY(!evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"archive.length").toInt(),0);
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow browser;
        auto w = browser.engine.rootObjects().value(0);
        QVERIFY(w && !browser.session.sqlite());
        QCOMPARE(evaluate(w,"archive.length").toInt(),0);
        QCOMPARE(evaluate(w,"selectedId").toInt(),5201);
    }

    void incrementalMoveAndRetry()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            auto w=seed.engine.rootObjects().value(0);
            QVERIFY(w);
            evaluate(w,"spaces=['Home','Office']; newTab('about:blank'); newTab('about:blank')");
            QVERIFY(evaluate(w,"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=browser.engine.rootObjects().value(0);
            QVERIFY(w && browser.session.sqlite());
            QVERIFY(evaluate(w,"save()").toBool());
            sqlite3 *db=nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&db),SQLITE_OK);
            auto close=qScopeGuard([&]{sqlite3_close(db);});
            auto sql=[&](const char *query) {
                return sqlite3_exec(db,query,nullptr,nullptr,nullptr)==SQLITE_OK;
            };
            QVERIFY(sql("CREATE TRIGGER forbid_snapshot BEFORE INSERT ON tabs "
                        "BEGIN SELECT RAISE(ABORT,'unexpected snapshot'); END;"
                        "CREATE TRIGGER untouched BEFORE UPDATE ON tabs WHEN old.id=3 "
                        "BEGIN SELECT RAISE(ABORT,'unrelated tab'); END;"));
            evaluate(w,"tabs[0].alias='Pending'; touchTab(tabs[0]); tabs[1].alias='Moving'; touchTab(tabs[1])");
            QVERIFY(evaluate(w,"moveTab(tabs[1],1).ok").toBool());
            const auto before=browser.session.load();
            QVERIFY(before.contains("Pending") && before.contains("Moving"));
            const auto rows=QJsonDocument::fromJson(before.toUtf8()).object()["tabs"].toArray();
            QCOMPARE(rows.at(1).toObject()["space"].toInt(),1);
            QCOMPARE(rows.at(1).toObject()["spaceKey"].toString(),evaluate(w,"spaceKeys[1]").toString());
            QVERIFY(sql("CREATE TRIGGER deny_move BEFORE UPDATE ON tabs WHEN old.id=2 "
                        "BEGIN SELECT RAISE(ABORT,'after relink'); END;"));
            QCOMPARE(evaluate(w,"moveTab(tabs[1],0).error").toString(),QString("save_failed"));
            QCOMPARE(browser.session.load(),before);
            QCOMPARE(evaluate(w,"tabs[1].space").toInt(),1);
            QVERIFY(sql("DROP TRIGGER deny_move; DROP TRIGGER forbid_snapshot; DROP TRIGGER untouched;"));
            QVERIFY(evaluate(w,"moveTab(tabs[1],0).ok").toBool());
            QVERIFY(evaluate(w,"save()").toBool());
            // Moving the only tab out of a space requires a new blank tab
            // and a complete order write, even with a clean writer.
            QVERIFY(evaluate(w,"moveTab(tabs[1],1).ok").toBool());
            evaluate(w,"switchSpace(1)");
            QVERIFY(evaluate(w,"moveTab(current,0).ok").toBool());
            QCOMPARE(evaluate(w,"tabs.length").toInt(),4);
        }
        QVERIFY(Store::migrate(dir,true));
        BrowserWindow restored;
        auto w=restored.engine.rootObjects().value(0);
        QVERIFY(w);
        QCOMPARE(evaluate(w,"tabs.length").toInt(),4);
        QCOMPARE(evaluate(w,"tabs[1].space").toInt(),0);
        QCOMPARE(evaluate(w,"current.space").toInt(),1);
        QCOMPARE(evaluate(w,"tabs[0].alias").toString(),QString("Pending"));
    }

    void sidebarDragDuringEdits()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0),"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(w && readyForKeys(w));
            QVERIFY(evaluate(w,R"JS((function(){
                spaces=['Home','Office']
                const open=[current]
                for (let id=2;id<=1000;++id)
                    open.push({id,space:0,url:'about:blank',title:'Page '+id,home:'',
                               folder:'',favorite:false,visited:Date.now()})
                tabs=open;nextId=1001
                return save()
            })())JS").toBool());
            QTRY_VERIFY(evaluate(w,"spaceDock.itemAtIndex(1)!=null").toBool());
            QTest::qWait(120);
            evaluate(w,"list.positionViewAtIndex(500,ListView.Center); left.editAddress()");
            QTRY_VERIFY(evaluate(w,"left.editingAddress").toBool());
            auto address=w->activeFocusItem();
            QVERIFY(address && address->setProperty("text","unsent address draft"));
            const auto page=evaluate(w,"left.view").value<QObject *>();
            const auto scroll=evaluate(w,"list.contentY").toDouble();
            const auto key=evaluate(w,"spaceKeys[0]").toString();
            const auto rev=evaluate(w,"visibleRows.structuralChanges").toInt();
            QVERIFY(scroll>0 && page && !key.isEmpty());
            sqlite3 *other=nullptr;
            QCOMPARE(sqlite3_open(QFile::encodeName(dir+"/browser.db").constData(),&other),SQLITE_OK);
            auto close=qScopeGuard([&]{sqlite3_close(other);});
            QVERIFY(sqlite3_exec(other,"BEGIN IMMEDIATE",nullptr,nullptr,nullptr)==SQLITE_OK);
            const auto center=evaluate(w,"spaceDock.itemAtIndex(0).mapToItem(null,17,17)").toPointF().toPoint();
            QTest::mousePress(w,Qt::LeftButton,{},center);
            for (int dx=4;dx<=36;dx+=4) {
                QTest::mouseMove(w,center+QPoint(dx,0),10);
                evaluate(w,"tabs[500].title+='!';touchTab(tabs[500])");
            }
            QTest::mouseRelease(w,Qt::LeftButton,{},center+QPoint(36,0));
            QTRY_VERIFY(evaluate(w,"saveFailed").toBool());
            QCOMPARE(evaluate(w,"moveTab(current,1).error").toString(),QString("save_failed"));
            QCOMPARE(evaluate(w,"spaceKeys[0]").toString(),key);
            QCOMPARE(evaluate(w,"selectedId").toInt(),1);
            QCOMPARE(evaluate(w,"left.view").value<QObject *>(),page);
            QCOMPARE(evaluate(w,"visibleRows.structuralChanges").toInt(),rev);
            QCOMPARE(evaluate(w,"list.contentY").toDouble(),scroll);
            QCOMPARE(w->activeFocusItem(),address);
            QCOMPARE(address->property("text").toString(),QString("unsent address draft"));
            QVERIFY(sqlite3_exec(other,"ROLLBACK",nullptr,nullptr,nullptr)==SQLITE_OK);
            QVERIFY(evaluate(w,"save()").toBool());
            QVERIFY(browser.session.load().contains("Page 501!!!!!!!!!"));
        }
        QVERIFY(Store::migrate(dir,true));
    }

    // Prototype only. A durable move may finish after the view it targeted
    // was replaced. Never apply that acknowledgement to the replacement.
    void asynchronousMove_data()
    {
        QTest::addColumn<bool>("reject");
        QTest::addColumn<bool>("replaceView");
        QTest::newRow("commit") << false << false;
        QTest::newRow("wrong-source") << true << false;
        QTest::newRow("reused-id") << false << true;
        QTest::newRow("failed-after-replacement") << true << true;
    }

    void asynchronousMove()
    {
        QFETCH(bool,reject);
        QFETCH(bool,replaceView);
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QFile seed(root.filePath("sidebar.json"));
        QVERIFY(seed.open(QIODevice::WriteOnly));
        const QByteArray data=R"JSON({"version":1,"spaces":["A","B"],"space":0,
          "nextId":3,"selectedId":1,"split":false,"archive":[],"history":[],"tabs":[
          {"id":1,"title":"Visible","folder":"","space":0,"visited":1,"favorite":false,"url":"about:blank","home":""},
          {"id":2,"title":"Before","folder":"","space":0,"visited":1,"favorite":false,"url":"about:blank","home":""}]})JSON";
        QCOMPARE(seed.write(data),data.size());
        seed.close();
        QVERIFY(Store::migrate(root.path(),false));
        {
            Store store(root.path());
            auto state=QJsonDocument::fromJson(store.read()).object();
            auto tabs=state.take("tabs").toArray();
            QCOMPARE(tabs.size(),2);
            state.remove("archive");
            state.remove("history");
            const auto keys=state["spaceKeys"].toArray();
            QCOMPARE(keys.size(),2);
            auto item=tabs.at(1).toObject();
            item["title"]="Queued edit";
            Store::Change change;
            change.metadata=QJsonDocument(state).toJson();
            change.updates=QJsonDocument(QJsonArray{item}).toJson();
            QVERIFY(store.write(change,false));
            change.moveId=2;
            change.fromSpace=keys.at(reject ? 1 : 0).toString().toUtf8();
            item["space"]=1;
            item["spaceKey"]=keys.at(1);
            change.updates=QJsonDocument(QJsonArray{item}).toJson();

            QObject initial, replacement;
            QObject *view=&initial;
            int publishedSpace=0;
            bool reconcile=false;
            QSemaphore gate;
            QFutureWatcher<bool> ack;
            QEventLoop loop;
            int replies=0;
            connect(&ack,&QFutureWatcher<bool>::finished,&loop,[&,target=view] {
                ++replies;
                if (ack.result()) {
                    if (target==view) publishedSpace=1;
                    else reconcile=true;
                }
                loop.quit();
            });
            // The gate makes the intervening UI event deterministic. A worker
            // waits for it, never the GUI thread. Keep the Store alive until join.
            ack.setFuture(QtConcurrent::run([&store,&gate,change] {
                return gate.tryAcquire(1,5000) && store.write(change,true);
            }));
            bool uiRanBeforeReply=false;
            QTimer::singleShot(0,&loop,[&] {
                uiRanBeforeReply=replies==0 && publishedSpace==0;
                if (replaceView) view=&replacement;
                gate.release();
            });
            QTimer::singleShot(10000,&loop,&QEventLoop::quit);
            loop.exec();
            ack.waitForFinished();
            QVERIFY(uiRanBeforeReply);
            QCOMPARE(replies,1);
            QCOMPARE(ack.result(),!reject);
            QCOMPARE(publishedSpace,(!reject && !replaceView) ? 1 : 0);
            QCOMPARE(reconcile,!reject && replaceView);
        }
        QVERIFY(Store::migrate(root.path(),true));
        QVERIFY(seed.open(QIODevice::ReadOnly));
        const auto saved=QJsonDocument::fromJson(seed.readAll()).object()["tabs"].toArray();
        QCOMPARE(saved.size(),2);
        QCOMPARE(saved.at(1).toObject()["title"].toString(),QString("Queued edit"));
        QCOMPARE(saved.at(1).toObject()["space"].toInt(),reject ? 0 : 1);
    }

    void queuedSidebarCommands()
    {
        const auto dir=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0),"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        {
            BrowserWindow browser;
            auto w=qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
            QVERIFY(w && readyForKeys(w));
            const bool measure=qEnvironmentVariableIsSet("CRAMARCHY_COMMAND_BENCH");
            const int count=measure ? 100 : 3;
            qInfo()<<"COMMAND fixture"<<QSysInfo::currentCpuArchitecture()<<qVersion()
                   <<w->screen()->refreshRate()<<"samples"<<count;
            QVERIFY(evaluate(w,R"JS((function(){
                archiveHours=0
                const item=id=>({id,space:0,url:'http://127.0.0.1:1/story/'+id,title:'Page '+id,
                    home:'',folder:'',favorite:false,visited:Date.now()})
                const open=[current],closed=[]
                for(let i=2;i<=1000;++i) open.push(item(i))
                for(let i=1001;i<=11000;++i) closed.push(item(i))
                tabs=open;archive=closed;nextId=11001
                return save()
            })())JS").toBool());
            QTest::qWait(150);
            evaluate(w,"list.positionViewAtIndex(500,ListView.Center)");
            QTest::qWait(100);
            const auto original=evaluate(w,"selectedId").toInt();
            const auto page=evaluate(w,"left.view").value<QObject *>();
            QVERIFY(page);
            const auto focus=w->activeFocusItem();
            QVERIFY(focus);
            const auto scroll=evaluate(w,"list.contentY").toDouble();
            QVERIFY(scroll>0);
            const auto changes=evaluate(w,"visibleRows.structuralChanges").toInt();
            QQmlExpression label(qmlContext(w),w,
                "(function(){const t=tabs[500];t.title='Edit '+(++t.visited);touchTab(t);return true})()");
            const QStringList commands={"moveTab(tabs[999],1).ok","mergeSpace(1,0).ok",
                                        "closeTab(tabs[999]).ok"};
            QList<double> labels,queries,submit[3],latency[3],frames[3],followup;
            auto timed=[&](QQmlExpression &expr,QList<double> &times,bool record) {
                QElapsedTimer timer;
                timer.start();
                const auto result=expr.evaluate();
                const auto ms=timer.nsecsElapsed()/1e6;
                if (record) times.append(ms);
                return !expr.hasError() && result.toBool();
            };
            for (int i=0;i<103;++i) {
                QVERIFY(timed(label,labels,i>=3));
                QCoreApplication::processEvents();
            }
            QCOMPARE(evaluate(w,"visibleRows.structuralChanges").toInt(),changes);
            QCOMPARE(w->activeFocusItem(),focus);
            QCOMPARE(evaluate(w,"list.contentY").toDouble(),scroll);
            evaluate(w,"openCommand()");
            QTRY_VERIFY(evaluate(w,"query.activeFocus").toBool());
            QQmlExpression matched(qmlContext(w),w,"results.count===1 && results.model[0].tab.id===500");
            for (int i=0;i<count+3;++i) {
                evaluate(w,"query.text='Page 50';query.cursorPosition=query.length");
                QElapsedTimer response;
                response.start();
                QTest::keyClick(w,Qt::Key_0,Qt::NoModifier,0);
                QVERIFY(matched.evaluate().toBool());
                if (i>=3) queries.append(response.nsecsElapsed()/1e6);
                QCoreApplication::processEvents();
            }
            QVERIFY(evaluate(w,"query.activeFocus").toBool());
            evaluate(w,"command.close()");
            QQmlExpression queue(qmlContext(w),w,
                "(function(){current.visited++;writer.touch(current);return save(false)})()");
            QQmlExpression flush(qmlContext(w),w,"save()");
            for (int i=0;i<count+3;++i) {
                QVERIFY(evaluate(w,"(function(){spaces=spaces.concat(['Other']);return save()})()").toBool());
                for (int j=0;j<3;++j) {
                    QQmlExpression op(qmlContext(w),w,commands[j]);
                    QVERIFY(!browser.session.writePending());
                    QVERIFY(timed(queue,submit[j],i>=3));
                    QElapsedTimer frame;
                    frame.start();
                    QVERIFY(timed(op,latency[j],i>=3));
                    if (measure) {
                        // Require a new animation/sync cycle before accepting
                        // a swap. A previous frame may still be in flight.
                        QEventLoop loop;
                        connect(w,&QQuickWindow::afterAnimating,&loop,[&]{
                            connect(w,&QQuickWindow::frameSwapped,&loop,&QEventLoop::quit,Qt::QueuedConnection);
                        },Qt::SingleShotConnection);
                        QTimer::singleShot(2000,&loop,[&]{loop.exit(1);});
                        w->update();
                        QCOMPARE(loop.exec(),0);
                        if (i>=3) frames[j].append(frame.nsecsElapsed()/1e6);
                    }
                    QVERIFY(evaluate(w,"!writer.allTabs && !writer.archiveDirty && !writer.historyDirty").toBool());
                    QCOMPARE(evaluate(w,"selectedId").toInt(),original);
                    QCOMPARE(evaluate(w,"left.view").value<QObject *>(),page);
                    QCoreApplication::processEvents();
                }
                QVERIFY(timed(flush,followup,i>=3));
                QCOMPARE(evaluate(w,"archive.length").toInt(),10000);
                QCOMPARE(evaluate(w,"tabs.length").toInt(),999);
                QVERIFY(evaluate(w,R"JS((function(){
                    const extra=Object.assign({},archive[0],{id:nextId++})
                    tabs=tabs.concat([extra])
                    return true
                })())JS").toBool());
            }
            auto report=[](const QString &name,QList<double> times) {
                std::sort(times.begin(),times.end());
                const auto n=times.size();
                qInfo()<<"COMMAND"<<name<<"median/p95 ms"<<(times[(n-1)/2]+times[n/2])/2
                       <<times[(95*n+99)/100-1];
            };
            report("visible title",labels);
            report("key to results",queries);
            for (int j=0;j<3;++j) {
                report("submit before "+commands[j],submit[j]);
                report(commands[j],latency[j]);
                if (measure) report("next swap "+commands[j],frames[j]);
            }
            report("post archive save",followup);
        }
        QVERIFY(Store::migrate(dir,true));
    }

    void sqliteResponsiveness()
    {
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        {
            BrowserWindow seed;
            QVERIFY(evaluate(seed.engine.rootObjects().value(0),"save()").toBool());
        }
        QVERIFY(Store::migrate(dir,false));
        measureUpdates();
        QVERIFY(Store::migrate(dir,true));
    }

private:
    void measureUpdates()
    {
        BrowserWindow browser;
        auto w = qobject_cast<QQuickWindow *>(browser.engine.rootObjects().value(0));
        QVERIFY(w && readyForKeys(w));
        auto bench = [&](const char *label,const char *code) {
            QQmlExpression expr(qmlContext(w),w,code);
            QList<double> samples;
            for(int i=0;i<103;++i){
                // Exclude worker drain time without accidentally measuring a
                // coalesced timer restart instead of a genuine queue submission.
                QDeadlineTimer drain(5000);
                while (browser.session.writePending() && !drain.hasExpired()) QCoreApplication::processEvents();
                QVERIFY(!browser.session.writePending());
                QElapsedTimer timer;
                timer.start();
                auto v=expr.evaluate();
                auto ms=timer.nsecsElapsed()/1e6;
                QVERIFY2(!expr.hasError(),qPrintable(expr.error().toString()));
                QVERIFY(v.toBool());
                if(i>=3) samples.append(ms);
                QCoreApplication::processEvents();
            }
            std::sort(samples.begin(),samples.end());
            qInfo()<<"BENCH"<<label<<(samples.at(49)+samples.at(50))/2<<samples.at(94);
        };
        for (auto [n,a]: {std::pair(20,0),std::pair(1000,0),std::pair(1000,10000),std::pair(20,10000)}) {
            auto setup = QString(R"JS((function(){
                let make = i=>({id:i+1, space:0,url:'http://127.0.0.1:1/story/'+i, title:'Page '+i,
                    home:'',folder:'',favorite:false,visited:Date.now()});
                let t=[tabs[0]];for(let i=1;i<%1;i++) t.push(make(i));
                let x=[];for(let k=0;k<%2;k++) x.push(make(k+%1));
                tabs=t;archive=x;nextId=%1+%2+1;save();return !saveFailed;
            })())JS").arg(n).arg(a);
            QVERIFY(evaluate(w,setup).toBool());
            QTest::qWait(350);
            qInfo()<<"BENCH tabs archive bytes"<<n<<a<<browser.session.load().size();
            const auto changes = evaluate(w,"visibleRows.structuralChanges").toInt();
            bench("enqueue","(function(){current.visited++;writer.touch(current);return save(false)})()");
            bench("commit","(function(){current.visited++;writer.touch(current);return save()})()");
            bench("relabel","(function(){current.alias=String(current.visited++);touchTab(current);return rows.length>0})()");
            QCOMPARE(evaluate(w,"visibleRows.structuralChanges").toInt(),changes);
            QVERIFY(evaluate(w,"save()").toBool());
            auto state = QJsonDocument::fromJson(browser.session.load().toUtf8()).object();
            QCOMPARE(state["tabs"].toArray().size(),n);
            QCOMPARE(state["archive"].toArray().size(),a);
            QCOMPARE(state["tabs"].toArray().first().toObject()["alias"].toString(),
                     evaluate(w,"current.alias").toString());
        }
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir storage;
    if (!storage.isValid()) return 1;
    qputenv("XDG_DATA_HOME", storage.filePath("data").toUtf8());
    qputenv("XDG_CACHE_HOME", storage.filePath("cache").toUtf8());
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    BrowserTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "browser.moc"
