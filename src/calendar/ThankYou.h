#pragma once

#include <QJsonObject>
#include <QVariantMap>

namespace ic::ThankYou
{
QString body(const QVariantMap &task, const QString &candidate, const QString &topic = {});
QVariantList topics(const QString &takeaway, const QVariantList &lines);
QString validate(const QVariantMap &mail);
QJsonObject message(const QVariantMap &mail);
} // namespace ic::ThankYou
