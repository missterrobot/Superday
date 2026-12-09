#include "security/CredentialStore.h"

// Windows Credential Manager integration is selected at compile time.
// The shared CredentialStore currently uses Secret Service on Linux and a
// session key everywhere else. This translation unit documents the Win32
// entry points the Windows build is expected to call.

#ifdef _WIN32
#include <windows.h>
#include <wincred.h>

namespace ic {
namespace wincred {

bool store(const QString &key, QString *error)
{
    CREDENTIALW cred{};
    const auto target = QStringLiteral("InterviewCopilot/openai").toStdWString();
    const auto blob = key.toUtf8();
    cred.Type = CRED_TYPE_GENERIC;
    cred.TargetName = const_cast<LPWSTR>(target.c_str());
    cred.CredentialBlobSize = DWORD(blob.size());
    cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(blob.constData()));
    cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
    if (!CredWriteW(&cred, 0)) {
        if (error)
            *error = QStringLiteral("Windows Credential Manager rejected the key (%1).").arg(GetLastError());
        return false;
    }
    return true;
}

}  // namespace wincred
}  // namespace ic
#endif
