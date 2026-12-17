#pragma once

#include <QString>

namespace ic::wincred {

bool storeAccount(const QString &account, const QString &secret, QString *error);
QString loadAccount(const QString &account, QString *error);
bool clearAccount(const QString &account, QString *error);

}  // namespace ic::wincred
