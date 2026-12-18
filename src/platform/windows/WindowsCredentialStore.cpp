#include "platform/windows/WindowsCredentialStore.h"

#include <QUuid>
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

bool writeBlob(const std::wstring &target, const QByteArray &blob, QString *error)
{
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

bool readBlob(const std::wstring &target, QByteArray &blob, QString *error)
{
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) {
        if (GetLastError() == ERROR_NOT_FOUND) {
            blob.clear();
            return true;
        }
        if (error)
            *error = credError(QStringLiteral("read"));
        return false;
    }
    blob = QByteArray(reinterpret_cast<const char *>(cred->CredentialBlob), int(cred->CredentialBlobSize));
    CredFree(cred);
    return true;
}

bool removeBlob(const std::wstring &target, QString *error)
{
    if (CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND)
        return true;
    if (error)
        *error = credError(QStringLiteral("remove"));
    return false;
}

// Modern Windows accepts 5 * 512 bytes. Some MinGW headers still specify 512.
constexpr int partSize = 5 * 512;
constexpr int maxParts = 128;
// 0xff cannot begin a legacy UTF-8 credential. Follow it with a UUID and part count.
bool multipart(const QByteArray &blob)
{
    return blob.size() == 18 && blob.front() == char(0xff)
        && quint8(blob.back()) >= 2 && quint8(blob.back()) <= maxParts;
}

std::wstring partTarget(const QByteArray &header, int index)
{
    return QStringLiteral("Superday/parts/%1/%2").arg(QString::fromLatin1(header.mid(1, 16).toHex())).arg(index).toStdWString();
}

bool removeParts(const QByteArray &header, QString *error)
{
    bool ok = true;
    if (multipart(header)) {
        for (int i = 0; i < quint8(header.back()); ++i)
            if (!removeBlob(partTarget(header, i), error))
                ok = false;
    }
    return ok;
}

}  // namespace

bool writeCredential(const QString &account, const QString &secret, QString *error)
{
    const auto target = targetFor(account);
    QByteArray previous;
    if (!readBlob(target, previous, error))
        return false;

    const QByteArray bytes = secret.toUtf8();
    if (bytes.size() <= partSize) {
        if (!writeBlob(target, bytes, error))
            return false;
    } else {
        if (bytes.size() > maxParts * partSize) {
            if (error)
                *error = QStringLiteral("This credential is too large to save securely.");
            return false;
        }
        // Publish only after every part is stored so a failed refresh preserves the old login.
        const int count = int((bytes.size() + partSize - 1) / partSize);
        const QByteArray header = QByteArray(1, char(0xff)) + QUuid::createUuid().toRfc4122() + char(count);
        for (int i = 0; i < count; ++i) {
            if (!writeBlob(partTarget(header, i), bytes.mid(i * partSize, partSize), error)) {
                removeParts(header, nullptr);
                return false;
            }
        }
        if (!writeBlob(target, header, error)) {
            removeParts(header, nullptr);
            return false;
        }
    }
    removeParts(previous, nullptr);
    return true;
}

QString readCredential(const QString &account, QString *error)
{
    QByteArray header;
    if (!readBlob(targetFor(account), header, error))
        return {};
    if (!multipart(header))
        return QString::fromUtf8(header);

    QByteArray bytes;
    const int count = quint8(header.back());
    for (int i = 0; i < count; ++i) {
        QByteArray part;
        if (!readBlob(partTarget(header, i), part, error))
            return {};
        if (part.isEmpty() || (i + 1 < count && part.size() != partSize)) {
            if (error)
                *error = QStringLiteral("The saved credential is incomplete. Please sign in again.");
            return {};
        }
        bytes += part;
    }
    return QString::fromUtf8(bytes);
}

bool deleteCredential(const QString &account, QString *error)
{
    const auto target = targetFor(account);
    QByteArray previous;
    if (!readBlob(target, previous, error) || !removeBlob(target, error))
        return false;
    return removeParts(previous, error);
}

}  // namespace ic::wincred
