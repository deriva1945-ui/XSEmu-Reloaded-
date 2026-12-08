#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// XSEmu Reloaded: signed community presets. A settings code (SettingsProfile::toCode, "XSEMU1:...")
// can carry a second line,
//   XSEMU-SIG:<public key>.<signature>
// an ECDSA P-256 signature (Windows' own CNG, bcrypt.dll: no other library) of the code exactly as
// written, with the public key that made it. Each launcher has its own key, made the first time it
// signs (kept in its data folder); its fingerprint is what people compare and trust. Importing shows
// whether the code is signed, by which key, and whether that key is one the player trusts; a code
// changed after it was signed is refused. Elsewhere than Windows a signature is read but not checked.
namespace PresetSigning {

constexpr const char* kPrefix = "XSEMU-SIG:";

enum class State { Unsigned, Trusted, Unknown, Broken, Unchecked };

struct Check {
    State state = State::Unsigned;
    QString fingerprint; // "a1b2 c3d4 e5f6 a7b8": the first 8 bytes of the key's SHA-256
    QString name;        // the trusted key's name
};

QString fingerprint(const QByteArray& publicKey);

// This launcher's key: made and kept in keyFile the first time. Empty publicKey when it cannot be.
struct Key {
    QByteArray privateBlob; // CNG's ECCPRIVATE blob
    QByteArray publicKey;   // X || Y, 64 bytes
    bool valid() const { return publicKey.size() == 64; }
};
Key loadOrCreate(const QString& keyFile, QString* error = nullptr);

// The code with its signature line added (a code already signed is signed again).
QString sign(const QString& code, const Key& key, QString* error = nullptr);
bool verifySignature(const QByteArray& message, const QByteArray& publicKey, const QByteArray& signature);
// The code's own text (from "XSEMU1:" to its end) and its signature, from what the player pasted.
Check check(const QString& text, const QStringList& trusted); // trusted: "fingerprint=name" entries

}
