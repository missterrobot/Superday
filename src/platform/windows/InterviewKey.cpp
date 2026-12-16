#include "platform/common/InterviewKey.h"
#include <QString>
#include <windows.h>
#include <wincred.h>

namespace ic
{
// Interview storage uses a distinct, random identifier per local database.
bool storeInterviewKey(const QString &id, const QByteArray &key)
{
    const auto target = ("Superday/" + id).toStdWString();
    CREDENTIALW item{};
    item.Type = CRED_TYPE_GENERIC;
    item.TargetName = const_cast<LPWSTR>(target.c_str());
    item.CredentialBlobSize = DWORD(key.size());
    item.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(key.constData()));
    item.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&item, 0);
}

bool removeInterviewKey(const QString &id)
{
    const auto target = ("Superday/" + id).toStdWString();
    return CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND;
}

QByteArray readInterviewKey(const QString &id)
{
    const auto target = ("Superday/" + id).toStdWString();
    PCREDENTIALW item = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &item))
        return {};
    const QByteArray result(reinterpret_cast<const char *>(item->CredentialBlob), item->CredentialBlobSize);
    CredFree(item);
    return result;
}
} // namespace ic
