#pragma once

#include <QString>

namespace ic {

class CredentialStore {
public:
    static bool store(const QString &key, QString *error);
    static QString load(QString *error);
    static bool clear(QString *error);
    static bool storeNamed(const QString &account, const QString &secret, QString *error);
    static QString loadNamed(const QString &account, QString *error);
    static bool clearNamed(const QString &account, QString *error);
    static bool secureStorageAvailable();
    static bool sessionKeyStored();
    static bool namedSessionOnly(const QString &account);

    static void setSessionKey(const QString &key);
    static QString sessionKey();

private:
    static QString sessionKey_;
    static bool sessionKeyStored_;
};

}  // namespace ic
