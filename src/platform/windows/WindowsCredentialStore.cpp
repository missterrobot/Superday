#include "platform/windows/WindowsCredentialStore.h"

#include <string>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincred.h>

namespace ic::wincred {
namespace {

std::wstring targetFor(const QString &account)
{
    return (QStringLiteral("Superday/credential/") + account).toStdWString();
}

QString credError(const QString &action)
{
    return QStringLiteral("Windows Credential Manager could not %1 the credential (%2).").arg(action).arg(GetLastError());
}

}  // namespace

bool writeCredential(const QString &account, const QString &secret, QString *error)
{
    const auto target = targetFor(account);
    const auto blob = secret.toUtf8();
    CREDENTIALW cred{};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(target.c_str());
    cred.CredentialBlobSize = DWORD(blob.size());
    cred.CredentialBlob = blob.isEmpty() ? nullptr : reinterpret_cast<LPBYTE>(const_cast<char *>(blob.constData()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    cred.UserName = const_cast<LPWSTR>(L"Superday");
    if (CredWriteW(&cred, 0))
        return true;
    if (error)
        *error = credError(QStringLiteral("store"));
    return false;
}

QString readCredential(const QString &account, QString *error)
{
    const auto target = targetFor(account);
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
        if (error && GetLastError() != ERROR_NOT_FOUND)
            *error = credError(QStringLiteral("read"));
        return {};
    }
    const QString secret = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob), int(cred->CredentialBlobSize));
    CredFree(cred);
    return secret;
}

bool deleteCredential(const QString &account, QString *error)
{
    const auto target = targetFor(account);
    if (CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND)
        return true;
    if (error)
        *error = credError(QStringLiteral("remove"));
    return false;
}

}  // namespace ic::wincred
