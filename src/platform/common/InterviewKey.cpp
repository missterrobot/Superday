#include "platform/common/InterviewKey.h"
#include "security/CredentialStore.h"

namespace ic
{
bool storeInterviewKey(const QString &id, const QByteArray &key)
{
    QString error;
    return CredentialStore::secureStorageAvailable() &&
           CredentialStore::storeNamed(id, QString::fromLatin1(key.toBase64()), &error);
}

QByteArray readInterviewKey(const QString &id)
{
    QString error;
    return QByteArray::fromBase64(CredentialStore::loadNamed(id, &error).toLatin1());
}
} // namespace ic
