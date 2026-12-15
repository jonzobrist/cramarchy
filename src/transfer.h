#pragma once

#include <QObject>
#include <QVariantMap>
#include <QTimer>

class Transfer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
public:
    Transfer();
    bool busy() const { return !operation.isEmpty(); }
    Q_INVOKABLE void choose(const QString &action, const QString &contents = {});

signals:
    void busyChanged();
    void imported(const QVariantList &tabs);
    void exported();
    void installChosen(const QString &path);
    void fileChosen(const QString &action, const QString &path);
    void extensionChosen(const QString &path);
    void failed(const QString &message);

private slots:
    void response(uint code, const QVariantMap &results);

private:
    void finish(const QString &error = {});
    void disconnectRequest();
    QString operation;
    QString requestPath;
    QString payload;
    QTimer timeout;
};
