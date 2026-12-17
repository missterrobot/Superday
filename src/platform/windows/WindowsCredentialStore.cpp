#include "platform/windows/WindowsCredentialStore.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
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

}  // namespace

bool storeAccount(const QString &account, const QString &secret, QString *error)
{
    if (account.isEmpty()) {
        if (error)
            *error = QStringLiteral("A credential name is required.");
        return false;
    }
    const auto target = targetFor(account);
    const QByteArray blob = secret.toUtf8();
    if (blob.size() > int(CRED_MAX_CREDENTIAL_BLOB_SIZE)) {
        if (error)
            *error = QStringLiteral("The credential is too large for Credential Manager.");
        return false;
    }
    CREDENTIALW cred{};
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(target.c_str());
    cred.CredentialBlobSize = DWORD(blob.size());
    cred.CredentialBlob = blob.isEmpty() ? nullptr : reinterpret_cast<LPBYTE>(const_cast<char *>(blob.constData()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!CredWriteW(&cred, 0)) {
        if (error)
            *error = QStringLiteral("Windows Credential Manager rejected the credential (%1).").arg(GetLastError());
        return false;
    }
    return true;
}

QString loadAccount(const QString &account, QString *error)
{
    const auto target = targetFor(account);
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
        const DWORD code = GetLastError();
        if (code != ERROR_NOT_FOUND && error)
            *error = QStringLiteral("Windows Credential Manager could not read the credential (%1).").arg(code);
        return {};
    }
    const QString secret = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob), int(cred->CredentialBlobSize));
    CredFree(cred);
    return secret;
}

bool clearAccount(const QString &account, QString *error)
{
    const auto target = targetFor(account);
    if (CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0))
        return true;
    const DWORD code = GetLastError();
    if (code == ERROR_NOT_FOUND)
        return true;
    if (error)
        *error = QStringLiteral("Windows Credential Manager could not remove the credential (%1).").arg(code);
    return false;
}

}  // namespace ic::wincred
#endif
