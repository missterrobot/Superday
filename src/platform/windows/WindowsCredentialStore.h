#pragma once

#include <QString>

namespace ic::wincred {

bool writeCredential(const QString &account, const QString &secret, QString *error);
QString readCredential(const QString &account, QString *error);
bool deleteCredential(const QString &account, QString *error);

}
