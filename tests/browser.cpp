#include "browserwindow.h"
#include <sqlite3.h>
#include "import.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QFile>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QSignalSpy>
#include <QWebEngineExtensionInfo>
#include <QWebEngineExtensionManager>
#include <QTemporaryDir>
#include <QtWebEngineQuick>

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
        evaluate(window, "mergeSpace(2, 1)");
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
            QVERIFY(sql("CREATE TRIGGER deny_archive BEFORE UPDATE ON sections WHEN old.kind=2 "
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
            QVERIFY(sql("BEGIN IMMEDIATE"));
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
                while (browser.session.writePending() && !drain.hasExpired()) QThread::usleep(100);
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
