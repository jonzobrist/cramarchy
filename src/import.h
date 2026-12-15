#pragma once

#include <QString>
#include <QVariantList>

struct ImportResult {
    QVariantList tabs;
    QString error;
};

ImportResult readSidebar(const QString &path);
QString exportBookmarks(const QString &snapshot, bool markdown);
