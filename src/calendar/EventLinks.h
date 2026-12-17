#pragma once

#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>

namespace ic::EventLinks
{
QUrl calendar(const QString &link);
QUrl message(const QString &link);
QUrl search(const QString &title, const QString &account);
QVariantMap describe(const QJsonObject &event, const QString &account);
} // namespace ic::EventLinks
