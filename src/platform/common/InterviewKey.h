#pragma once
#include <QString>
namespace ic
{
bool storeInterviewKey(const QString &id, const QByteArray &key);
QByteArray readInterviewKey(const QString &id);
} // namespace ic
