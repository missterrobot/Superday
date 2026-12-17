#if defined(IC_HAVE_LIBSECRET)
#pragma push_macro("signals")
#undef signals
#include <libsecret/secret.h>
#pragma pop_macro("signals")
#endif

#include "security/CredentialStore.h"

#if defined(Q_OS_WIN)
#include "platform/windows/WindowsCredentialStore.h"
#endif

#include <QHash>

namespace ic {
namespace {

constexpr auto kSchemaName = "com.interviewcopilot.credentials";

#if defined(IC_HAVE_LIBSECRET)
const SecretSchema *schema()
{
    static const SecretSchema value = {
        kSchemaName,
        SECRET_SCHEMA_NONE,
        {{"application", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"account", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
    };
    return &value;
}
#endif

}  // namespace

QString CredentialStore::sessionKey_;
QHash<QString, QString> sessionNamed;

bool CredentialStore::storeNamed(const QString &account, const QString &secret, QString *error)
{
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    const gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "Superday credential",
                                                   secret.toUtf8().constData(), nullptr, &gerror, "application",
                                                   "InterviewCopilot", "account", account.toUtf8().constData(), nullptr);
    if (!ok) {
        if (error)
            *error = gerror ? QString::fromUtf8(gerror->message) : QStringLiteral("Secret Service rejected the credential.");
        if (gerror)
            g_error_free(gerror);
        sessionNamed.insert(account, secret);
        return false;
    }
    sessionNamed.remove(account);
    return true;
#elif defined(Q_OS_WIN)
    const bool ok = wincred::storeAccount(account, secret, error);
    if (ok)
        sessionNamed.remove(account);
    else
        sessionNamed.insert(account, secret);
    return ok;
#else
    Q_UNUSED(error);
    sessionNamed.insert(account, secret);
    return false;
#endif
}

QString CredentialStore::loadNamed(const QString &account, QString *error)
{
    if (sessionNamed.contains(account))
        return sessionNamed.value(account);
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    gchar *password = secret_password_lookup_sync(schema(), nullptr, &gerror, "application", "InterviewCopilot",
                                                  "account", account.toUtf8().constData(), nullptr);
    if (gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return {};
    }
    if (!password)
        return {};
    const QString secret = QString::fromUtf8(password);
    secret_password_free(password);
    return secret;
#elif defined(Q_OS_WIN)
    return wincred::loadAccount(account, error);
#else
    Q_UNUSED(account);
    Q_UNUSED(error);
    return {};
#endif
}

bool CredentialStore::clearNamed(const QString &account, QString *error)
{
    sessionNamed.remove(account);
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    secret_password_clear_sync(schema(), nullptr, &gerror, "application", "InterviewCopilot", "account",
                               account.toUtf8().constData(), nullptr);
    if (gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return false;
    }
    return true;
#elif defined(Q_OS_WIN)
    return wincred::clearAccount(account, error);
#else
    Q_UNUSED(error);
    return true;
#endif
}

void CredentialStore::setSessionKey(const QString &key)
{
    sessionKey_ = key.trimmed();
}

QString CredentialStore::sessionKey()
{
    return sessionKey_;
}

bool CredentialStore::secureStorageAvailable()
{
#if defined(IC_HAVE_LIBSECRET) || defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

bool CredentialStore::store(const QString &key, QString *error)
{
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    const gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "Superday OpenAI",
                                                   key.toUtf8().constData(), nullptr, &gerror, "application",
                                                   "InterviewCopilot", "account", "openai", nullptr);
    if (!ok) {
        if (error)
            *error = gerror ? QString::fromUtf8(gerror->message) : QStringLiteral("Secret Service rejected the key.");
        if (gerror)
            g_error_free(gerror);
        return false;
    }
    setSessionKey(key);
    return true;
#elif defined(Q_OS_WIN)
    if (!wincred::storeAccount(QStringLiteral("openai"), key, error))
        return false;
    setSessionKey(key);
    return true;
#else
    Q_UNUSED(key);
    if (error)
        *error = QStringLiteral("Secure credential storage is unavailable. The key can be kept for this session only.");
    return false;
#endif
}

QString CredentialStore::load(QString *error)
{
    if (!sessionKey_.isEmpty())
        return sessionKey_;
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    gchar *password = secret_password_lookup_sync(schema(), nullptr, &gerror, "application", "InterviewCopilot",
                                                  "account", "openai", nullptr);
    if (gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return {};
    }
    if (!password)
        return {};
    const QString key = QString::fromUtf8(password);
    secret_password_free(password);
    sessionKey_ = key;
    return key;
#elif defined(Q_OS_WIN)
    const QString stored = wincred::loadAccount(QStringLiteral("openai"), error);
    if (!stored.isEmpty())
        sessionKey_ = stored;
    return stored;
#else
    Q_UNUSED(error);
    return {};
#endif
}

bool CredentialStore::clear(QString *error)
{
    sessionKey_.clear();
#if defined(IC_HAVE_LIBSECRET)
    GError *gerror = nullptr;
    secret_password_clear_sync(schema(), nullptr, &gerror, "application", "InterviewCopilot", "account", "openai",
                               nullptr);
    if (gerror) {
        if (error)
            *error = QString::fromUtf8(gerror->message);
        g_error_free(gerror);
        return false;
    }
    return true;
#elif defined(Q_OS_WIN)
    return wincred::clearAccount(QStringLiteral("openai"), error);
#else
    Q_UNUSED(error);
    return true;
#endif
}

}  // namespace ic
