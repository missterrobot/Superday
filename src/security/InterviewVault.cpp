#include "security/InterviewVault.h"
#include "platform/common/InterviewKey.h"
#include "persistence/Database.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <memory>
#include <QUuid>

namespace ic
{
namespace
{
const QString accountKey = "tracker.keyId";
const QString verifierKey = "tracker.keyCheck";
const QString recoveryKey = "tracker.recovery";
const QByteArray check = "Superday interview storage v1";

QByteArray randomBytes(int n)
{
    QByteArray b(n, Qt::Uninitialized);
    return RAND_bytes(reinterpret_cast<unsigned char *>(b.data()), n) == 1 ? b : QByteArray();
}

QByteArray cryptRecord(bool encrypt, const QByteArray &key, const QByteArray &data, const QByteArray &aad)
{
    constexpr int iv = 12, tag = 16;
    if (key.size() != 32 || data.isEmpty() || (!encrypt && data.size() <= iv + tag))
        return {};
    auto bytes = [](const QByteArray &b) { return reinterpret_cast<const unsigned char *>(b.constData()); };
    std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    auto *c = ctx.get();
    QByteArray nonce = encrypt ? randomBytes(iv) : data.first(iv);
    QByteArray auth = encrypt ? QByteArray(tag, Qt::Uninitialized) : data.last(tag);
    QByteArray output(data.size() + tag, Qt::Uninitialized);
    auto *dest = reinterpret_cast<unsigned char *>(output.data());
    int n = 0, end = 0;
    if (!c || nonce.size() != iv ||
        EVP_CipherInit_ex(c, EVP_aes_256_gcm(), nullptr, bytes(key), bytes(nonce), encrypt) != 1 ||
        EVP_CipherUpdate(c, nullptr, &n, bytes(aad), aad.size()) != 1 ||
        EVP_CipherUpdate(c, dest, &n, bytes(data) + (encrypt ? 0 : iv), data.size() - (encrypt ? 0 : iv + tag)) != 1 ||
        (!encrypt && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, tag, auth.data()) != 1) ||
        EVP_CipherFinal_ex(c, dest + n, &end) != 1 ||
        (encrypt && EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, tag, auth.data()) != 1))
        return {};
    output.resize(n + end);
    return encrypt ? nonce + output + auth : output;
}

QByteArray derive(const QString &passphrase, const QByteArray &salt)
{
    auto text = passphrase.toUtf8();
    QByteArray result(32, Qt::Uninitialized);
    const int ok = PKCS5_PBKDF2_HMAC(text.constData(), text.size(),
                                     reinterpret_cast<const unsigned char *>(salt.constData()), salt.size(), 600000,
                                     EVP_sha256(), result.size(), reinterpret_cast<unsigned char *>(result.data()));
    OPENSSL_cleanse(text.data(), text.size());
    return ok == 1 ? result : QByteArray();
}
} // namespace

InterviewVault::~InterviewVault()
{
    if (!key_.isEmpty())
        OPENSSL_cleanse(key_.data(), key_.size());
}

bool InterviewVault::initialized() const { return !db_.preference(accountKey).isEmpty(); }
bool InterviewVault::recoverable() const { return !db_.preference(recoveryKey).isEmpty(); }

bool InterviewVault::install(const QByteArray &key, const QByteArray &recovery)
{
    const auto id = "interviews-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto verifier = cryptRecord(true, key, check, id.toUtf8());
    if (verifier.isEmpty())
        return false;
    if (recovery.isEmpty() && !storeInterviewKey(id, key))
        return false;
    auto sql = db_.sql();
    if (!sql.transaction())
        return false;
    if (initialized() || !db_.setPreference(accountKey, id) ||
        !db_.setPreference(verifierKey, QString::fromLatin1(verifier.toBase64())) ||
        !db_.setPreference("tracker.passphraseOnly", recovery.isEmpty() ? "0" : "1") ||
        (!recovery.isEmpty() && !db_.setPreference(recoveryKey, QString::fromLatin1(recovery.toBase64()))) ||
        !sql.commit()) {
        sql.rollback();
        return false;
    }
    key_ = key;
    return true;
}

bool InterviewVault::open(bool create)
{
    if (unlocked())
        return true;
    const auto id = db_.preference(accountKey);
    if (id.isEmpty())
        return create && install(randomBytes(32), {});
    if (!id.startsWith("interviews-") || db_.preference("tracker.passphraseOnly") == "1")
        return false;
    const auto key = readInterviewKey(id);
    if (cryptRecord(false, key, QByteArray::fromBase64(db_.preference(verifierKey).toLatin1()), id.toUtf8()) != check)
        return false;
    key_ = key;
    return true;
}

bool InterviewVault::usePassphrase(const QString &phrase)
{
    if (phrase.size() < 12)
        return false;
    if (!unlocked() && initialized()) {
        const auto stored = QByteArray::fromBase64(db_.preference(recoveryKey).toLatin1());
        if (stored.size() != 76)
            return false;
        const auto key = cryptRecord(false, derive(phrase, stored.first(16)), stored.mid(16), check);
        const auto verifier = QByteArray::fromBase64(db_.preference(verifierKey).toLatin1());
        if (cryptRecord(false, key, verifier, db_.preference(accountKey).toUtf8()) != check)
            return false;
        key_ = key;
        return true;
    }
    const auto salt = randomBytes(16);
    const auto key = unlocked() ? key_ : randomBytes(32);
    const auto wrapped = cryptRecord(true, derive(phrase, salt), key, check);
    if (salt.size() != 16 || wrapped.size() != 60)
        return false;
    if (unlocked())
        return db_.setPreference(recoveryKey, QString::fromLatin1((salt + wrapped).toBase64()));
    return install(key, salt + wrapped);
}

std::function<QByteArray()> InterviewVault::backupRecoveryTask(const QString &phrase) const
{
    if (!unlocked() || phrase.size() < 12)
        return {};
    auto key = std::shared_ptr<QByteArray>(new QByteArray(key_.constData(), key_.size()), [](QByteArray *bytes) {
        OPENSSL_cleanse(bytes->data(), bytes->size());
        delete bytes;
    });
    return [key, phrase] {
        const auto salt = randomBytes(16);
        auto derived = derive(phrase, salt);
        const auto wrapped = cryptRecord(true, derived, *key, check);
        OPENSSL_cleanse(derived.data(), derived.size());
        return salt.size() == 16 && wrapped.size() == 60 ? salt + wrapped : QByteArray{};
    };
}

QByteArray InterviewVault::protectBackup(bool encrypt, const QByteArray &data, const QString &phrase, const QString &subject,
                                         bool accountKey)
{
    const QByteArray header(accountKey ? "SUPERDAY2" : "SUPERDAY1");
    if (phrase.size() < 12 || subject.isEmpty() || (!encrypt && (!data.startsWith(header) || data.size() <= 53)))
        return {};
    const auto salt = encrypt ? randomBytes(16) : data.mid(header.size(), 16);
    if (salt.size() != 16)
        return {};
    auto key = derive(phrase, salt);
    const auto result = cryptRecord(encrypt, key, encrypt ? data : data.mid(header.size() + 16), header + subject.toUtf8());
    OPENSSL_cleanse(key.data(), key.size());
    return encrypt && !result.isEmpty() ? header + salt + result : result;
}

QByteArray InterviewVault::seal(const QByteArray &plain, const QByteArray &purpose) const
{
    return cryptRecord(true, key_, plain, purpose);
}

QByteArray InterviewVault::read(const QByteArray &sealed, const QByteArray &purpose) const
{
    return cryptRecord(false, key_, sealed, purpose);
}
} // namespace ic
