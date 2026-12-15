#pragma once

#include "theme.h"
#include "session.h"
#include "transfer.h"
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWebEngineProfile>

class BrowserWindow {
public:
    explicit BrowserWindow(bool privateMode = false)
        : session(privateMode),
          left(privateMode ? QQuickWebEngineProfile() : QQuickWebEngineProfile(QStringLiteral("left"))),
          right(privateMode ? QQuickWebEngineProfile() : QQuickWebEngineProfile(QStringLiteral("right")))
    {
        if (!session.usable()) {
            qWarning("Profile locked or data directory unavailable. Refusing a second writer.");
            return;
        }
        for (auto profile : {&left, &right})
            profile->setPersistentPermissionsPolicy(QQuickWebEngineProfile::PersistentPermissionsPolicy::AskEveryTime);
        session.watchExtensions(&left);
        auto context = engine.rootContext();
        context->setContextProperty("transfer", &transfer);
        context->setContextProperty("privateMode", privateMode);
        context->setContextProperty("commands", &commands);
        context->setContextProperty("session", &session);
        context->setContextProperty("theme", &theme);
        context->setContextProperty("leftProfile", &left);
        context->setContextProperty("rightProfile", &right);
        engine.load(QUrl("qrc:/Main.qml"));
    }

    // The views must be destroyed before their profiles.
    Theme theme;
    Transfer transfer;
    Commands commands;
    Session session;
    QQuickWebEngineProfile left;
    QQuickWebEngineProfile right;
    QQmlApplicationEngine engine;
};
