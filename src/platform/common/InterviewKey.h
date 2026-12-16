#pragma once
#include <QString>
namespace ic
{
bool storeInterviewKey(const QString &id, const QByteArray &key);
bool removeInterviewKey(const QString &id);
QByteArray readInterviewKey(const QString &id);
} // namespace ic
