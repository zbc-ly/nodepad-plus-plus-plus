#pragma once
#include "ai_types.h"

namespace AiConfigStore {

// Encrypts/decrypts sensitive credentials using Windows DPAPI (CryptProtectData).
// Stored format: "dpapi:<base64>". On non-Windows platforms falls back cleanly.
QString protectSecret(const QString &plainText);
QString unprotectSecret(const QString &stored, bool *ok = nullptr);

QString configFilePath(const QString &configDir);
AiConfig defaultConfig();
AiConfig load(const QString &configDir, QString *warning = nullptr);
bool save(const QString &configDir, const AiConfig &config, QString *error = nullptr);

} // namespace AiConfigStore
