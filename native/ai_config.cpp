#include "ai_config.h"
#include "storage.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

namespace AiConfigStore {
namespace {

const char kEntropy[] = "nodepad+++-ai-dpapi-v1";

QString newId(const QString &prefix) {
    return prefix + u'_' + QUuid::createUuid().toString(QUuid::Id128).left(12);
}

QJsonObject profileToJson(const AiProfile &p) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), p.id);
    o.insert(QStringLiteral("name"), p.name);
    o.insert(QStringLiteral("presetId"), p.presetId);
    o.insert(QStringLiteral("protocol"), Ai::protocolId(p.protocol));
    o.insert(QStringLiteral("baseUrl"), p.baseUrl);
    o.insert(QStringLiteral("apiKey"), p.apiKey.isEmpty() ? QString() : protectSecret(p.apiKey));
    o.insert(QStringLiteral("model"), p.model);
    o.insert(QStringLiteral("temperature"), p.temperature);
    o.insert(QStringLiteral("maxTokens"), p.maxTokens);
    return o;
}

AiProfile profileFromJson(const QJsonObject &o, bool *secretFailed) {
    AiProfile p;
    p.id = o.value(QStringLiteral("id")).toString();
    if (p.id.isEmpty()) p.id = newId(QStringLiteral("prof"));
    p.name = o.value(QStringLiteral("name")).toString(QStringLiteral("未命名配置"));
    p.presetId = o.value(QStringLiteral("presetId")).toString();
    p.protocol = Ai::protocolFromId(o.value(QStringLiteral("protocol")).toString());
    p.baseUrl = o.value(QStringLiteral("baseUrl")).toString();
    bool ok = true;
    p.apiKey = unprotectSecret(o.value(QStringLiteral("apiKey")).toString(), &ok);
    if (!ok && secretFailed) *secretFailed = true;
    p.model = o.value(QStringLiteral("model")).toString();
    p.temperature = qBound(0.0, o.value(QStringLiteral("temperature")).toDouble(0.7), 2.0);
    p.maxTokens = qBound(64, o.value(QStringLiteral("maxTokens")).toInt(4096), 200000);
    return p;
}

QJsonObject promptToJson(const AiPromptTemplate &tpl) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), tpl.id);
    o.insert(QStringLiteral("name"), tpl.name);
    o.insert(QStringLiteral("category"), tpl.category);
    o.insert(QStringLiteral("systemPrompt"), tpl.systemPrompt);
    o.insert(QStringLiteral("userPromptTemplate"), tpl.userPromptTemplate);
    o.insert(QStringLiteral("builtin"), tpl.builtin);
    return o;
}

AiPromptTemplate promptFromJson(const QJsonObject &o) {
    AiPromptTemplate tpl;
    tpl.id = o.value(QStringLiteral("id")).toString();
    if (tpl.id.isEmpty()) tpl.id = newId(QStringLiteral("tpl"));
    tpl.name = o.value(QStringLiteral("name")).toString(QStringLiteral("未命名模板"));
    tpl.category = o.value(QStringLiteral("category")).toString(QStringLiteral("both"));
    if (tpl.category != QStringLiteral("selection")
        && tpl.category != QStringLiteral("chat")
        && tpl.category != QStringLiteral("both")) {
        tpl.category = QStringLiteral("both");
    }
    tpl.systemPrompt = o.value(QStringLiteral("systemPrompt")).toString();
    tpl.userPromptTemplate = o.value(QStringLiteral("userPromptTemplate")).toString();
    tpl.builtin = o.value(QStringLiteral("builtin")).toBool(false);
    return tpl;
}

} // namespace

QString protectSecret(const QString &plainText) {
    if (plainText.isEmpty()) return {};
#ifdef Q_OS_WIN
    const QByteArray raw = plainText.toUtf8();
    DATA_BLOB inBlob;
    inBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(raw.constData()));
    inBlob.cbData = static_cast<DWORD>(raw.size());

    DATA_BLOB entropyBlob;
    entropyBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(kEntropy));
    entropyBlob.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);

    DATA_BLOB outBlob{0, nullptr};
    if (CryptProtectData(&inBlob,
                         L"nodepad+++ AI Credential",
                         &entropyBlob,
                         nullptr,
                         nullptr,
                         CRYPTPROTECT_UI_FORBIDDEN,
                         &outBlob)) {
        const QByteArray cipher(reinterpret_cast<const char *>(outBlob.pbData),
                                static_cast<qsizetype>(outBlob.cbData));
        LocalFree(outBlob.pbData);
        return QStringLiteral("dpapi:") + QString::fromLatin1(cipher.toBase64());
    }
    return {};
#else
    return QStringLiteral("plain:") + QString::fromLatin1(plainText.toUtf8().toBase64());
#endif
}

QString unprotectSecret(const QString &stored, bool *ok) {
    if (ok) *ok = true;
    if (stored.isEmpty()) return {};

    if (stored.startsWith(QStringLiteral("dpapi:"))) {
#ifdef Q_OS_WIN
        const QByteArray cipher = QByteArray::fromBase64(stored.mid(6).toLatin1());
        if (cipher.isEmpty()) {
            if (ok) *ok = false;
            return {};
        }
        DATA_BLOB inBlob;
        inBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(cipher.constData()));
        inBlob.cbData = static_cast<DWORD>(cipher.size());

        DATA_BLOB entropyBlob;
        entropyBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(kEntropy));
        entropyBlob.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);

        DATA_BLOB outBlob{0, nullptr};
        if (CryptUnprotectData(&inBlob,
                               nullptr,
                               &entropyBlob,
                               nullptr,
                               nullptr,
                               CRYPTPROTECT_UI_FORBIDDEN,
                               &outBlob)) {
            const QString plain = QString::fromUtf8(reinterpret_cast<const char *>(outBlob.pbData),
                                                    static_cast<qsizetype>(outBlob.cbData));
            SecureZeroMemory(outBlob.pbData, outBlob.cbData);
            LocalFree(outBlob.pbData);
            return plain;
        }
        if (ok) *ok = false;
        return {};
#else
        if (ok) *ok = false;
        return {};
#endif
    }

    if (stored.startsWith(QStringLiteral("plain:"))) {
        const QByteArray decoded = QByteArray::fromBase64(stored.mid(6).toLatin1());
        return QString::fromUtf8(decoded);
    }

    // Legacy or manually edited plaintext value (will be DPAPI-encrypted on next save).
    return stored;
}

QString configFilePath(const QString &configDir) {
    return QDir(configDir).filePath(QStringLiteral("nodepad-ai.json"));
}

AiConfig defaultConfig() {
    AiConfig cfg;
    const auto presets = Ai::builtInPresets();
    if (!presets.isEmpty()) {
        const auto &first = presets.first();
        AiProfile p;
        p.id = QStringLiteral("default_deepseek");
        p.name = first.name;
        p.presetId = first.id;
        p.protocol = first.protocol;
        p.baseUrl = first.baseUrl;
        p.model = first.defaultModel;
        cfg.profiles.append(p);
        cfg.activeProfileId = p.id;
    }
    cfg.prompts = Ai::builtInPromptTemplates();
    cfg.systemPrompt = Ai::defaultGlobalSystemPrompt();
    cfg.maxContextChars = 48000;
    return cfg;
}

AiConfig load(const QString &configDir, QString *warning) {
    AiConfig cfg = defaultConfig();
    if (configDir.isEmpty()) return cfg;
    const QString path = configFilePath(configDir);
    QFile file(path);
    if (!file.exists()) return cfg;
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024) {
        if (warning) *warning = QStringLiteral("无法读取 AI 配置文件，已使用默认设置。");
        return cfg;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (warning) *warning = QStringLiteral("AI 配置文件格式损坏，已使用默认设置。");
        return cfg;
    }

    const QJsonObject root = doc.object();
    bool secretFailed = false;

    if (root.contains(QStringLiteral("profiles")) && root.value(QStringLiteral("profiles")).isArray()) {
        QVector<AiProfile> loadedProfiles;
        for (const auto &v : root.value(QStringLiteral("profiles")).toArray()) {
            if (v.isObject()) loadedProfiles.append(profileFromJson(v.toObject(), &secretFailed));
        }
        if (!loadedProfiles.isEmpty()) cfg.profiles = loadedProfiles;
    }

    const QString savedActive = root.value(QStringLiteral("activeProfileId")).toString();
    if (!savedActive.isEmpty()) cfg.activeProfileId = savedActive;
    if (!cfg.activeProfile() && !cfg.profiles.isEmpty()) {
        cfg.activeProfileId = cfg.profiles.first().id;
    }

    if (root.contains(QStringLiteral("proxy")) && root.value(QStringLiteral("proxy")).isObject()) {
        const QJsonObject po = root.value(QStringLiteral("proxy")).toObject();
        cfg.proxy.mode = Ai::proxyModeFromId(po.value(QStringLiteral("mode")).toString());
        const QString ptype = po.value(QStringLiteral("type")).toString(QStringLiteral("http"));
        cfg.proxy.type = ptype.compare(QStringLiteral("socks5"), Qt::CaseInsensitive) == 0
            ? QStringLiteral("socks5")
            : QStringLiteral("http");
        cfg.proxy.host = po.value(QStringLiteral("host")).toString();
        cfg.proxy.port = qBound(1, po.value(QStringLiteral("port")).toInt(7890), 65535);
        cfg.proxy.username = po.value(QStringLiteral("username")).toString();
        bool pwOk = true;
        cfg.proxy.password = unprotectSecret(po.value(QStringLiteral("password")).toString(), &pwOk);
        if (!pwOk) secretFailed = true;
    }

    if (root.contains(QStringLiteral("prompts")) && root.value(QStringLiteral("prompts")).isArray()) {
        QVector<AiPromptTemplate> loadedPrompts;
        QSet<QString> existingIds;
        for (const auto &v : root.value(QStringLiteral("prompts")).toArray()) {
            if (v.isObject()) {
                const auto tpl = promptFromJson(v.toObject());
                existingIds.insert(tpl.id);
                loadedPrompts.append(tpl);
            }
        }
        // Automatically prepend newly introduced built-in templates (e.g. 本月月报) without overwriting user edits.
        if (!loadedPrompts.isEmpty()) {
            const auto defaults = Ai::builtInPromptTemplates();
            QVector<AiPromptTemplate> merged;
            for (const auto &def : defaults) {
                if (def.id == QStringLiteral("tpl_monthly_report") && !existingIds.contains(def.id)) {
                    merged.append(def);
                }
            }
            for (const auto &item : loadedPrompts) merged.append(item);
            cfg.prompts = merged;
        }
    }

    if (root.contains(QStringLiteral("systemPrompt"))) {
        cfg.systemPrompt = root.value(QStringLiteral("systemPrompt")).toString();
    }
    if (root.contains(QStringLiteral("maxContextChars"))) {
        cfg.maxContextChars = qBound(2000, root.value(QStringLiteral("maxContextChars")).toInt(48000), 500000);
    }

    if (secretFailed && warning) {
        *warning = QStringLiteral("部分 API Key 无法在本机解密（可能来自其他电脑或账户），请在 AI 设置中重新填写。");
    }
    return cfg;
}

bool save(const QString &configDir, const AiConfig &config, QString *error) {
    const QFileInfo dirInfo(configDir);
    if (configDir.isEmpty() || !dirInfo.isDir()) {
        if (error) *error = QStringLiteral("AI 配置目录无效。");
        return false;
    }
    const QString path = configFilePath(configDir);
    if (!Storage::withinWorkspace(configDir, path)) {
        if (error) *error = QStringLiteral("AI 配置路径超出允许目录。");
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("activeProfileId"), config.activeProfileId);

    QJsonArray profilesArr;
    for (const auto &p : config.profiles) profilesArr.append(profileToJson(p));
    root.insert(QStringLiteral("profiles"), profilesArr);

    QJsonObject proxyObj;
    proxyObj.insert(QStringLiteral("mode"), Ai::proxyModeId(config.proxy.mode));
    proxyObj.insert(QStringLiteral("type"), config.proxy.type);
    proxyObj.insert(QStringLiteral("host"), config.proxy.host);
    proxyObj.insert(QStringLiteral("port"), config.proxy.port);
    proxyObj.insert(QStringLiteral("username"), config.proxy.username);
    proxyObj.insert(QStringLiteral("password"),
                    config.proxy.password.isEmpty() ? QString() : protectSecret(config.proxy.password));
    root.insert(QStringLiteral("proxy"), proxyObj);

    QJsonArray promptsArr;
    for (const auto &tpl : config.prompts) promptsArr.append(promptToJson(tpl));
    root.insert(QStringLiteral("prompts"), promptsArr);

    root.insert(QStringLiteral("systemPrompt"), config.systemPrompt);
    root.insert(QStringLiteral("maxContextChars"), config.maxContextChars);

    QSaveFile file(path);
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = QStringLiteral("无法写入 AI 配置文件，请确认程序目录可写。");
        return false;
    }
    return true;
}

} // namespace AiConfigStore
