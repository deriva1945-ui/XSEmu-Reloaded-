#include "PresetSigning.h"

#include "Language.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <bcrypt.h>
#endif

namespace PresetSigning {

namespace {

constexpr auto kB64 = QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals;

QByteArray sha256(const QByteArray& b) { return QCryptographicHash::hash(b, QCryptographicHash::Sha256); }

// "XSEMU1:..." as it stands in the text, and the signature line after it
bool split(const QString& text, QString* code, QString* sig)
{
    static const QRegularExpression codeRe(QStringLiteral("XSEMU\\d+:[A-Za-z0-9_\\-=]+"));
    static const QRegularExpression sigRe(QStringLiteral("XSEMU-SIG:([A-Za-z0-9_\\-]+)\\.([A-Za-z0-9_\\-]+)"));
    const QRegularExpressionMatch c = codeRe.match(text);
    if (!c.hasMatch())
        return false;
    *code = c.captured(0);
    const QRegularExpressionMatch s = sigRe.match(text, c.capturedEnd(0));
    *sig = s.hasMatch() ? s.captured(0) : QString();
    return true;
}

#ifdef Q_OS_WIN
struct Alg {
    BCRYPT_ALG_HANDLE h = nullptr;
    Alg() { BCryptOpenAlgorithmProvider(&h, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0); }
    ~Alg()
    {
        if (h)
            BCryptCloseAlgorithmProvider(h, 0);
    }
};
#endif

}

QString fingerprint(const QByteArray& publicKey)
{
    const QByteArray hex = sha256(publicKey).left(8).toHex();
    QStringList parts;
    for (int i = 0; i < hex.size(); i += 4)
        parts << QString::fromLatin1(hex.mid(i, 4));
    return parts.join(QLatin1Char(' '));
}

Key loadOrCreate(const QString& keyFile, QString* error)
{
    Key k;
#ifdef Q_OS_WIN
    Alg alg;
    if (!alg.h) {
        if (error)
            *error = XT("Windows' signing service is not available.");
        return k;
    }
    BCRYPT_KEY_HANDLE key = nullptr;
    QFile in(keyFile);
    if (in.open(QIODevice::ReadOnly)) {
        k.privateBlob = in.readAll();
        if (BCryptImportKeyPair(alg.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, &key, reinterpret_cast<PUCHAR>(k.privateBlob.data()),
                                ULONG(k.privateBlob.size()), 0) != 0)
            key = nullptr;
    }
    if (!key) {
        if (BCryptGenerateKeyPair(alg.h, &key, 256, 0) != 0 || BCryptFinalizeKeyPair(key, 0) != 0) {
            if (error)
                *error = XT("A signing key could not be made.");
            return k;
        }
        ULONG size = 0;
        BCryptExportKey(key, nullptr, BCRYPT_ECCPRIVATE_BLOB, nullptr, 0, &size, 0);
        k.privateBlob.resize(size);
        BCryptExportKey(key, nullptr, BCRYPT_ECCPRIVATE_BLOB, reinterpret_cast<PUCHAR>(k.privateBlob.data()), size, &size, 0);
        QDir().mkpath(QFileInfo(keyFile).absolutePath());
        QSaveFile out(keyFile);
        if (!out.open(QIODevice::WriteOnly) || out.write(k.privateBlob) < 0 || !out.commit()) {
            BCryptDestroyKey(key);
            if (error)
                *error = XT("Could not write %1.").arg(QDir::toNativeSeparators(keyFile));
            return {};
        }
    }
    ULONG size = 0;
    BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, nullptr, 0, &size, 0);
    QByteArray pub(qsizetype(size), '\0');
    BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, reinterpret_cast<PUCHAR>(pub.data()), size, &size, 0);
    BCryptDestroyKey(key);
    k.publicKey = pub.mid(sizeof(BCRYPT_ECCKEY_BLOB)); // X || Y
#else
    Q_UNUSED(keyFile);
    if (error)
        *error = XT("Signing needs Windows.");
#endif
    return k;
}

QString sign(const QString& text, const Key& k, QString* error)
{
    QString code, oldSig;
    if (!split(text, &code, &oldSig) || !k.valid()) {
        if (error)
            *error = XT("There is no settings code to sign.");
        return {};
    }
#ifdef Q_OS_WIN
    Alg alg;
    BCRYPT_KEY_HANDLE key = nullptr;
    QByteArray blob = k.privateBlob;
    if (!alg.h
        || BCryptImportKeyPair(alg.h, nullptr, BCRYPT_ECCPRIVATE_BLOB, &key, reinterpret_cast<PUCHAR>(blob.data()), ULONG(blob.size()), 0) != 0) {
        if (error)
            *error = XT("The signing key could not be read.");
        return {};
    }
    QByteArray hash = sha256(code.toUtf8());
    QByteArray signature(64, '\0');
    ULONG got = 0;
    const NTSTATUS st = BCryptSignHash(key, nullptr, reinterpret_cast<PUCHAR>(hash.data()), ULONG(hash.size()),
                                       reinterpret_cast<PUCHAR>(signature.data()), ULONG(signature.size()), &got, 0);
    BCryptDestroyKey(key);
    if (st != 0 || got != 64) {
        if (error)
            *error = XT("The code could not be signed.");
        return {};
    }
    return code + QLatin1Char('\n') + QLatin1String(kPrefix) + QString::fromLatin1(k.publicKey.toBase64(kB64)) + QLatin1Char('.')
           + QString::fromLatin1(signature.toBase64(kB64));
#else
    if (error)
        *error = XT("Signing needs Windows.");
    return {};
#endif
}

bool verifySignature(const QByteArray& message, const QByteArray& publicKey, const QByteArray& signature)
{
#ifdef Q_OS_WIN
    if (publicKey.size() != 64 || signature.size() != 64)
        return false;
    Alg alg;
    if (!alg.h)
        return false;
    QByteArray blob(sizeof(BCRYPT_ECCKEY_BLOB), '\0');
    auto* head = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
    head->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    head->cbKey = 32;
    blob += publicKey;
    BCRYPT_KEY_HANDLE key = nullptr;
    if (BCryptImportKeyPair(alg.h, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key, reinterpret_cast<PUCHAR>(blob.data()), ULONG(blob.size()), 0) != 0)
        return false;
    QByteArray hash = sha256(message);
    QByteArray sig = signature;
    const NTSTATUS st = BCryptVerifySignature(key, nullptr, reinterpret_cast<PUCHAR>(hash.data()), ULONG(hash.size()),
                                              reinterpret_cast<PUCHAR>(sig.data()), ULONG(sig.size()), 0);
    BCryptDestroyKey(key);
    return st == 0;
#else
    Q_UNUSED(message);
    Q_UNUSED(publicKey);
    Q_UNUSED(signature);
    return false;
#endif
}

Check check(const QString& text, const QStringList& trusted)
{
    Check c;
    QString code, sig;
    if (!split(text, &code, &sig) || sig.isEmpty())
        return c;
    const QString body = sig.mid(int(qstrlen(kPrefix)));
    const qsizetype dot = body.indexOf(QLatin1Char('.'));
    const QByteArray pub = QByteArray::fromBase64(body.left(dot).toLatin1(), QByteArray::Base64UrlEncoding);
    const QByteArray signature = QByteArray::fromBase64(body.mid(dot + 1).toLatin1(), QByteArray::Base64UrlEncoding);
    c.fingerprint = fingerprint(pub);
#ifndef Q_OS_WIN
    c.state = State::Unchecked;
    return c;
#endif
    if (!verifySignature(code.toUtf8(), pub, signature)) {
        c.state = State::Broken;
        return c;
    }
    c.state = State::Unknown;
    for (const QString& t : trusted) {
        const qsizetype eq = t.indexOf(QLatin1Char('='));
        if (eq > 0 && t.left(eq) == c.fingerprint) {
            c.state = State::Trusted;
            c.name = t.mid(eq + 1);
        }
    }
    return c;
}

}
