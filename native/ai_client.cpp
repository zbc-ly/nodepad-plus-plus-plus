#include "ai_client.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkRequest>

namespace {

QString normalizeBaseUrl(const QString &raw) {
    QString u = raw.trimmed();
    while (u.endsWith(u'/')) u.chop(1);
    return u;
}

QString extractJsonErrorMessage(const QByteArray &body) {
    if (body.isEmpty()) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject()) return {};
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("error")).isObject()) {
        const QJsonObject err = obj.value(QStringLiteral("error")).toObject();
        const QString msg = err.value(QStringLiteral("message")).toString();
        if (!msg.isEmpty()) return msg;
    }
    if (obj.value(QStringLiteral("error")).isString()) {
        return obj.value(QStringLiteral("error")).toString();
    }
    if (obj.value(QStringLiteral("message")).isString()) {
        return obj.value(QStringLiteral("message")).toString();
    }
    return {};
}

bool isLoopbackHost(const QString &host) {
    const QString h = host.trimmed().toLower();
    return h == QStringLiteral("127.0.0.1")
        || h == QStringLiteral("localhost")
        || h == QStringLiteral("::1");
}

} // namespace

AiClient::AiClient(QObject *parent)
    : QObject(parent), manager(new QNetworkAccessManager(this)) {}

AiClient::~AiClient() {
    cancel();
}

bool AiClient::isBusy() const {
    return activeReply != nullptr;
}

QUrl AiClient::buildChatEndpoint(const AiProfile &profile) {
    const QString base = normalizeBaseUrl(profile.baseUrl);
    if (base.isEmpty()) return {};
    if (profile.protocol == AiProtocol::Anthropic) {
        if (base.endsWith(QStringLiteral("/messages"), Qt::CaseInsensitive)) return QUrl(base);
        return QUrl(base + QStringLiteral("/messages"));
    }
    if (base.endsWith(QStringLiteral("/chat/completions"), Qt::CaseInsensitive)) return QUrl(base);
    return QUrl(base + QStringLiteral("/chat/completions"));
}

QUrl AiClient::buildModelsEndpoint(const AiProfile &profile) {
    QString base = normalizeBaseUrl(profile.baseUrl);
    if (base.isEmpty()) return {};
    if (base.endsWith(QStringLiteral("/chat/completions"), Qt::CaseInsensitive)) {
        base.chop(QStringLiteral("/chat/completions").size());
    } else if (base.endsWith(QStringLiteral("/messages"), Qt::CaseInsensitive)) {
        base.chop(QStringLiteral("/messages").size());
    }
    return QUrl(base + QStringLiteral("/models"));
}

void AiClient::applyProxy(const AiProxyConfig &proxy, const QUrl &targetUrl) {
    if (isLoopbackHost(targetUrl.host())) {
        manager->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        return;
    }
    if (proxy.mode == AiProxyMode::None) {
        manager->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        return;
    }
    if (proxy.mode == AiProxyMode::Custom && !proxy.host.trimmed().isEmpty()) {
        QNetworkProxy custom;
        custom.setType(proxy.type.compare(QStringLiteral("socks5"), Qt::CaseInsensitive) == 0
                           ? QNetworkProxy::Socks5Proxy
                           : QNetworkProxy::HttpProxy);
        custom.setHostName(proxy.host.trimmed());
        custom.setPort(static_cast<quint16>(qBound(1, proxy.port, 65535)));
        if (!proxy.username.isEmpty()) custom.setUser(proxy.username);
        if (!proxy.password.isEmpty()) custom.setPassword(proxy.password);
        manager->setProxy(custom);
        return;
    }
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    const QList<QNetworkProxy> proxies =
        QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(targetUrl));
    if (!proxies.isEmpty()) {
        manager->setProxy(proxies.first());
    } else {
        manager->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
    }
}

void AiClient::resetState() {
    sseBuffer.clear();
    rawResponseBuffer.clear();
    currentSseEvent.clear();
    accumulatedContent.clear();
    accumulatedReasoning.clear();
    streamError.clear();
    accumulatedUsage = AiUsage{};
    pendingToolCalls.clear();
    receivedSseFrame = false;
    cancelled = false;
}

void AiClient::cancel() {
    if (!activeReply) return;
    cancelled = true;
    auto *reply = activeReply.data();
    activeReply.clear();
    task = ActiveTask::None;
    disconnect(reply, nullptr, this, nullptr);
    reply->abort();
    reply->deleteLater();
}

void AiClient::sendChat(const AiRequest &request, const AiProxyConfig &proxy) {
    cancel();
    resetState();
    lastRequest = request;
    lastProxy = proxy;
    if (!request.tools.isEmpty()) retriedWithoutTools = false;

    const QUrl url = buildChatEndpoint(request.profile);
    if (!url.isValid() || url.scheme().isEmpty()) {
        emit chatFailed(QStringLiteral("API Base URL 无效，请在 AI 设置中检查地址格式。"));
        return;
    }
    if (request.profile.model.trimmed().isEmpty()) {
        emit chatFailed(QStringLiteral("模型名称不能为空，请在 AI 设置中选择或填写模型。"));
        return;
    }

    applyProxy(proxy, url);
    activeProtocol = request.profile.protocol;
    task = ActiveTask::Chat;

    QNetworkRequest netReq(url);
    netReq.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    netReq.setRawHeader(QByteArrayLiteral("Accept"),
                        request.stream ? QByteArrayLiteral("text/event-stream")
                                       : QByteArrayLiteral("application/json"));
    netReq.setTransferTimeout(qBound(5000, request.timeoutMs, 600000));

    QJsonObject payload;
    payload.insert(QStringLiteral("model"), request.profile.model.trimmed());
    payload.insert(QStringLiteral("stream"), request.stream);
    payload.insert(QStringLiteral("temperature"), request.temperature);

    if (request.profile.protocol == AiProtocol::Anthropic) {
        if (!request.profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("x-api-key"), request.profile.apiKey.trimmed().toUtf8());
        }
        netReq.setRawHeader(QByteArrayLiteral("anthropic-version"), QByteArrayLiteral("2023-06-01"));

        const int maxTok = request.maxTokens > 0 ? request.maxTokens : 4096;
        payload.insert(QStringLiteral("max_tokens"), maxTok);

        QStringList systemParts;
        if (!request.systemPrompt.trimmed().isEmpty()) {
            systemParts.append(request.systemPrompt.trimmed());
        }
        QJsonArray msgs;
        for (const auto &m : request.messages) {
            if (m.role == QStringLiteral("system")) {
                if (!m.content.trimmed().isEmpty()) systemParts.append(m.content.trimmed());
                continue;
            }
            if (m.role == QStringLiteral("tool")) {
                QJsonObject block;
                block.insert(QStringLiteral("type"), QStringLiteral("tool_result"));
                block.insert(QStringLiteral("tool_use_id"), m.toolCallId);
                block.insert(QStringLiteral("content"), m.content);
                msgs.append(QJsonObject{
                    {QStringLiteral("role"), QStringLiteral("user")},
                    {QStringLiteral("content"), QJsonArray{block}}
                });
                continue;
            }
            if (m.role == QStringLiteral("assistant") && !m.toolCalls.isEmpty()) {
                QJsonArray blocks;
                if (!m.content.isEmpty()) {
                    blocks.append(QJsonObject{
                        {QStringLiteral("type"), QStringLiteral("text")},
                        {QStringLiteral("text"), m.content}
                    });
                }
                for (const auto &tc : m.toolCalls) {
                    const QJsonObject inputObj = QJsonDocument::fromJson(tc.arguments.toUtf8()).object();
                    blocks.append(QJsonObject{
                        {QStringLiteral("type"), QStringLiteral("tool_use")},
                        {QStringLiteral("id"), tc.id},
                        {QStringLiteral("name"), tc.name},
                        {QStringLiteral("input"), inputObj}
                    });
                }
                msgs.append(QJsonObject{
                    {QStringLiteral("role"), QStringLiteral("assistant")},
                    {QStringLiteral("content"), blocks}
                });
                continue;
            }
            QJsonObject mo;
            mo.insert(QStringLiteral("role"),
                      m.role == QStringLiteral("assistant") ? QStringLiteral("assistant")
                                                            : QStringLiteral("user"));
            mo.insert(QStringLiteral("content"), m.content);
            msgs.append(mo);
        }
        if (!systemParts.isEmpty()) {
            payload.insert(QStringLiteral("system"), systemParts.join(QStringLiteral("\n\n")));
        }
        payload.insert(QStringLiteral("messages"), msgs);
        if (!request.tools.isEmpty()) {
            QJsonArray toolsArr;
            for (const auto &td : request.tools) {
                toolsArr.append(QJsonObject{
                    {QStringLiteral("name"), td.name},
                    {QStringLiteral("description"), td.description},
                    {QStringLiteral("input_schema"), td.parameters}
                });
            }
            payload.insert(QStringLiteral("tools"), toolsArr);
        }
    } else {
        if (!request.profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("Authorization"),
                                QByteArrayLiteral("Bearer ") + request.profile.apiKey.trimmed().toUtf8());
        }
        if (request.maxTokens > 0) {
            payload.insert(QStringLiteral("max_tokens"), request.maxTokens);
        }
        QJsonArray msgs;
        if (!request.systemPrompt.trimmed().isEmpty()) {
            msgs.append(QJsonObject{
                {QStringLiteral("role"), QStringLiteral("system")},
                {QStringLiteral("content"), request.systemPrompt.trimmed()}
            });
        }
        for (const auto &m : request.messages) {
            if (m.role == QStringLiteral("tool")) {
                QJsonObject tm;
                tm.insert(QStringLiteral("role"), QStringLiteral("tool"));
                tm.insert(QStringLiteral("tool_call_id"), m.toolCallId);
                if (!m.toolName.isEmpty()) tm.insert(QStringLiteral("name"), m.toolName);
                tm.insert(QStringLiteral("content"), m.content);
                msgs.append(tm);
                continue;
            }
            if (m.role == QStringLiteral("assistant") && !m.toolCalls.isEmpty()) {
                QJsonObject am;
                am.insert(QStringLiteral("role"), QStringLiteral("assistant"));
                am.insert(QStringLiteral("content"), m.content);
                QJsonArray callsArr;
                for (const auto &tc : m.toolCalls) {
                    callsArr.append(QJsonObject{
                        {QStringLiteral("id"), tc.id},
                        {QStringLiteral("type"), QStringLiteral("function")},
                        {QStringLiteral("function"), QJsonObject{
                            {QStringLiteral("name"), tc.name},
                            {QStringLiteral("arguments"), tc.arguments.isEmpty() ? QStringLiteral("{}") : tc.arguments}
                        }}
                    });
                }
                am.insert(QStringLiteral("tool_calls"), callsArr);
                msgs.append(am);
                continue;
            }
            msgs.append(QJsonObject{
                {QStringLiteral("role"), m.role},
                {QStringLiteral("content"), m.content}
            });
        }
        payload.insert(QStringLiteral("messages"), msgs);
        if (!request.tools.isEmpty()) {
            QJsonArray toolsArr;
            for (const auto &td : request.tools) {
                toolsArr.append(QJsonObject{
                    {QStringLiteral("type"), QStringLiteral("function")},
                    {QStringLiteral("function"), QJsonObject{
                        {QStringLiteral("name"), td.name},
                        {QStringLiteral("description"), td.description},
                        {QStringLiteral("parameters"), td.parameters}
                    }}
                });
            }
            payload.insert(QStringLiteral("tools"), toolsArr);
            payload.insert(QStringLiteral("tool_choice"), QStringLiteral("auto"));
        }
    }

    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    activeReply = manager->post(netReq, body);
    connect(activeReply, &QNetworkReply::readyRead, this, &AiClient::handleReadyRead);
    connect(activeReply, &QNetworkReply::finished, this, &AiClient::handleFinished);
}

void AiClient::fetchModels(const AiProfile &profile, const AiProxyConfig &proxy) {
    cancel();
    resetState();

    const QUrl url = buildModelsEndpoint(profile);
    if (!url.isValid() || url.scheme().isEmpty()) {
        emit modelsFailed(QStringLiteral("API Base URL 无效。"));
        return;
    }

    applyProxy(proxy, url);
    activeProtocol = profile.protocol;
    task = ActiveTask::Models;

    QNetworkRequest netReq(url);
    netReq.setRawHeader(QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    netReq.setTransferTimeout(20000);
    if (profile.protocol == AiProtocol::Anthropic) {
        if (!profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("x-api-key"), profile.apiKey.trimmed().toUtf8());
        }
        netReq.setRawHeader(QByteArrayLiteral("anthropic-version"), QByteArrayLiteral("2023-06-01"));
    } else {
        if (!profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("Authorization"),
                                QByteArrayLiteral("Bearer ") + profile.apiKey.trimmed().toUtf8());
        }
    }

    activeReply = manager->get(netReq);
    connect(activeReply, &QNetworkReply::finished, this, &AiClient::handleFinished);
}

void AiClient::testConnection(const AiProfile &profile, const AiProxyConfig &proxy) {
    cancel();
    resetState();

    const QUrl url = buildChatEndpoint(profile);
    if (!url.isValid() || url.scheme().isEmpty()) {
        emit connectionTested(false, QStringLiteral("API Base URL 无效。"));
        return;
    }
    if (profile.model.trimmed().isEmpty()) {
        emit connectionTested(false, QStringLiteral("请先填写模型名称。"));
        return;
    }

    applyProxy(proxy, url);
    activeProtocol = profile.protocol;
    task = ActiveTask::TestConnection;

    QNetworkRequest netReq(url);
    netReq.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    netReq.setRawHeader(QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
    netReq.setTransferTimeout(25000);

    QJsonObject payload;
    payload.insert(QStringLiteral("model"), profile.model.trimmed());
    payload.insert(QStringLiteral("stream"), false);
    payload.insert(QStringLiteral("max_tokens"), 16);
    payload.insert(QStringLiteral("messages"), QJsonArray{
        QJsonObject{
            {QStringLiteral("role"), QStringLiteral("user")},
            {QStringLiteral("content"), QStringLiteral("Reply with OK")}
        }
    });

    if (profile.protocol == AiProtocol::Anthropic) {
        if (!profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("x-api-key"), profile.apiKey.trimmed().toUtf8());
        }
        netReq.setRawHeader(QByteArrayLiteral("anthropic-version"), QByteArrayLiteral("2023-06-01"));
    } else {
        if (!profile.apiKey.trimmed().isEmpty()) {
            netReq.setRawHeader(QByteArrayLiteral("Authorization"),
                                QByteArrayLiteral("Bearer ") + profile.apiKey.trimmed().toUtf8());
        }
    }

    activeReply = manager->post(netReq, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(activeReply, &QNetworkReply::finished, this, &AiClient::handleFinished);
}

void AiClient::handleReadyRead() {
    if (!activeReply || cancelled || task != ActiveTask::Chat) return;
    const QByteArray chunk = activeReply->readAll();
    if (chunk.isEmpty()) return;

    rawResponseBuffer.append(chunk);
    sseBuffer.append(chunk);

    while (true) {
        const qsizetype nl = sseBuffer.indexOf('\n');
        if (nl < 0) break;
        QByteArray line = sseBuffer.left(nl);
        sseBuffer.remove(0, nl + 1);
        if (line.endsWith('\r')) line.chop(1);
        processSseLine(line);
    }
}

void AiClient::processSseLine(const QByteArray &line) {
    if (line.isEmpty()) {
        currentSseEvent.clear();
        return;
    }
    if (line.startsWith(':')) return;
    if (line.startsWith("event:")) {
        currentSseEvent = QString::fromUtf8(line.mid(6).trimmed());
        return;
    }
    if (line.startsWith("data:")) {
        const QByteArray payload = line.mid(5).trimmed();
        if (payload.isEmpty() || payload == "[DONE]") return;
        receivedSseFrame = true;
        if (activeProtocol == AiProtocol::Anthropic) {
            processAnthropicData(currentSseEvent, payload);
        } else {
            processOpenAiData(payload);
        }
    }
}

void AiClient::processOpenAiData(const QByteArray &payload) {
    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();

    if (obj.contains(QStringLiteral("error")) && !obj.value(QStringLiteral("error")).isNull()) {
        const QString errMsg = extractJsonErrorMessage(payload);
        if (!errMsg.isEmpty()) {
            streamError = errMsg;
            return;
        }
    }

    if (obj.contains(QStringLiteral("usage")) && obj.value(QStringLiteral("usage")).isObject()) {
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        accumulatedUsage.promptTokens = u.value(QStringLiteral("prompt_tokens")).toInt(accumulatedUsage.promptTokens);
        accumulatedUsage.completionTokens = u.value(QStringLiteral("completion_tokens")).toInt(accumulatedUsage.completionTokens);
        accumulatedUsage.totalTokens = u.value(QStringLiteral("total_tokens")).toInt(
            accumulatedUsage.promptTokens + accumulatedUsage.completionTokens);
    }

    const QJsonArray choices = obj.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty() || !choices.first().isObject()) return;
    const QJsonObject choice = choices.first().toObject();
    const QJsonObject delta = choice.value(QStringLiteral("delta")).toObject();

    // Streaming OpenAI tool_calls accumulation
    if (delta.contains(QStringLiteral("tool_calls")) && delta.value(QStringLiteral("tool_calls")).isArray()) {
        const QJsonArray tcs = delta.value(QStringLiteral("tool_calls")).toArray();
        for (int i = 0; i < tcs.size(); ++i) {
            if (!tcs[i].isObject()) continue;
            const QJsonObject tcObj = tcs[i].toObject();
            const int idx = tcObj.value(QStringLiteral("index")).toInt(i);
            AiToolCall &slot = pendingToolCalls[idx];
            const QString id = tcObj.value(QStringLiteral("id")).toString();
            if (!id.isEmpty()) slot.id = id;
            const QJsonObject fn = tcObj.value(QStringLiteral("function")).toObject();
            const QString name = fn.value(QStringLiteral("name")).toString();
            if (!name.isEmpty()) slot.name = name;
            const QString argsChunk = fn.value(QStringLiteral("arguments")).toString();
            if (!argsChunk.isEmpty()) slot.arguments.append(argsChunk);
        }
    }

    const QString contentDelta = delta.value(QStringLiteral("content")).toString();
    QString reasoningDelta = delta.value(QStringLiteral("reasoning_content")).toString();
    if (reasoningDelta.isEmpty()) {
        reasoningDelta = delta.value(QStringLiteral("reasoning")).toString();
    }

    if (!contentDelta.isEmpty() || !reasoningDelta.isEmpty()) {
        accumulatedContent.append(contentDelta);
        accumulatedReasoning.append(reasoningDelta);
        emit chunkReceived(contentDelta, reasoningDelta);
    }
}

void AiClient::processAnthropicData(const QString &eventName, const QByteArray &payload) {
    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();

    if (obj.contains(QStringLiteral("error")) && !obj.value(QStringLiteral("error")).isNull()) {
        const QString errMsg = extractJsonErrorMessage(payload);
        if (!errMsg.isEmpty()) {
            streamError = errMsg;
            return;
        }
    }
    const QString type = eventName.isEmpty() ? obj.value(QStringLiteral("type")).toString() : eventName;

    if (type == QStringLiteral("message_start")) {
        const QJsonObject msg = obj.value(QStringLiteral("message")).toObject();
        const QJsonObject u = msg.value(QStringLiteral("usage")).toObject();
        accumulatedUsage.promptTokens = u.value(QStringLiteral("input_tokens")).toInt(accumulatedUsage.promptTokens);
        accumulatedUsage.totalTokens = accumulatedUsage.promptTokens + accumulatedUsage.completionTokens;
    } else if (type == QStringLiteral("content_block_start")) {
        const int idx = obj.value(QStringLiteral("index")).toInt();
        const QJsonObject cb = obj.value(QStringLiteral("content_block")).toObject();
        if (cb.value(QStringLiteral("type")).toString() == QStringLiteral("tool_use")) {
            AiToolCall &slot = pendingToolCalls[idx];
            slot.id = cb.value(QStringLiteral("id")).toString();
            slot.name = cb.value(QStringLiteral("name")).toString();
            if (cb.value(QStringLiteral("input")).isObject() && !cb.value(QStringLiteral("input")).toObject().isEmpty()) {
                slot.arguments = QString::fromUtf8(QJsonDocument(cb.value(QStringLiteral("input")).toObject()).toJson(QJsonDocument::Compact));
            }
        }
    } else if (type == QStringLiteral("content_block_delta")) {
        const int idx = obj.value(QStringLiteral("index")).toInt();
        const QJsonObject delta = obj.value(QStringLiteral("delta")).toObject();
        const QString dtype = delta.value(QStringLiteral("type")).toString();
        if (dtype == QStringLiteral("text_delta")) {
            const QString text = delta.value(QStringLiteral("text")).toString();
            if (!text.isEmpty()) {
                accumulatedContent.append(text);
                emit chunkReceived(text, {});
            }
        } else if (dtype == QStringLiteral("thinking_delta")) {
            const QString thinking = delta.value(QStringLiteral("thinking")).toString();
            if (!thinking.isEmpty()) {
                accumulatedReasoning.append(thinking);
                emit chunkReceived({}, thinking);
            }
        } else if (dtype == QStringLiteral("input_json_delta")) {
            const QString partial = delta.value(QStringLiteral("partial_json")).toString();
            if (!partial.isEmpty()) {
                pendingToolCalls[idx].arguments.append(partial);
            }
        }
    } else if (type == QStringLiteral("message_delta")) {
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        accumulatedUsage.completionTokens = u.value(QStringLiteral("output_tokens")).toInt(accumulatedUsage.completionTokens);
        accumulatedUsage.totalTokens = accumulatedUsage.promptTokens + accumulatedUsage.completionTokens;
    } else if (type == QStringLiteral("error")) {
        const QString errMsg = extractJsonErrorMessage(payload);
        if (!errMsg.isEmpty()) streamError = errMsg;
    }
}

void AiClient::parseFallbackJsonBody(const QByteArray &body) {
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();

    if (activeProtocol == AiProtocol::Anthropic) {
        const QJsonArray contentArr = obj.value(QStringLiteral("content")).toArray();
        QString textPart;
        QString thinkingPart;
        int toolIdx = 0;
        for (const auto &v : contentArr) {
            if (!v.isObject()) continue;
            const QJsonObject block = v.toObject();
            const QString btype = block.value(QStringLiteral("type")).toString();
            if (btype == QStringLiteral("text")) {
                textPart.append(block.value(QStringLiteral("text")).toString());
            } else if (btype == QStringLiteral("thinking")) {
                thinkingPart.append(block.value(QStringLiteral("thinking")).toString());
            } else if (btype == QStringLiteral("tool_use")) {
                AiToolCall tc;
                tc.id = block.value(QStringLiteral("id")).toString();
                tc.name = block.value(QStringLiteral("name")).toString();
                tc.arguments = QString::fromUtf8(QJsonDocument(block.value(QStringLiteral("input")).toObject()).toJson(QJsonDocument::Compact));
                pendingToolCalls.insert(toolIdx++, tc);
            }
        }
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        accumulatedUsage.promptTokens = u.value(QStringLiteral("input_tokens")).toInt();
        accumulatedUsage.completionTokens = u.value(QStringLiteral("output_tokens")).toInt();
        accumulatedUsage.totalTokens = accumulatedUsage.promptTokens + accumulatedUsage.completionTokens;
        if (!textPart.isEmpty() || !thinkingPart.isEmpty()) {
            accumulatedContent.append(textPart);
            accumulatedReasoning.append(thinkingPart);
            emit chunkReceived(textPart, thinkingPart);
        }
        return;
    }

    // OpenAI non-streaming JSON fallback.
    const QJsonArray choices = obj.value(QStringLiteral("choices")).toArray();
    if (!choices.isEmpty() && choices.first().isObject()) {
        const QJsonObject msg = choices.first().toObject().value(QStringLiteral("message")).toObject();
        const QString textPart = msg.value(QStringLiteral("content")).toString();
        QString reasoningPart = msg.value(QStringLiteral("reasoning_content")).toString();
        if (reasoningPart.isEmpty()) reasoningPart = msg.value(QStringLiteral("reasoning")).toString();
        if (msg.value(QStringLiteral("tool_calls")).isArray()) {
            const QJsonArray tcs = msg.value(QStringLiteral("tool_calls")).toArray();
            for (int i = 0; i < tcs.size(); ++i) {
                if (!tcs[i].isObject()) continue;
                const QJsonObject tco = tcs[i].toObject();
                const QJsonObject fn = tco.value(QStringLiteral("function")).toObject();
                AiToolCall tc;
                tc.id = tco.value(QStringLiteral("id")).toString();
                tc.name = fn.value(QStringLiteral("name")).toString();
                tc.arguments = fn.value(QStringLiteral("arguments")).toString();
                if (!tc.name.isEmpty()) pendingToolCalls.insert(i, tc);
            }
        }
        if (!textPart.isEmpty() || !reasoningPart.isEmpty()) {
            accumulatedContent.append(textPart);
            accumulatedReasoning.append(reasoningPart);
            emit chunkReceived(textPart, reasoningPart);
        }
    }
    if (obj.value(QStringLiteral("usage")).isObject()) {
        const QJsonObject u = obj.value(QStringLiteral("usage")).toObject();
        accumulatedUsage.promptTokens = u.value(QStringLiteral("prompt_tokens")).toInt();
        accumulatedUsage.completionTokens = u.value(QStringLiteral("completion_tokens")).toInt();
        accumulatedUsage.totalTokens = u.value(QStringLiteral("total_tokens")).toInt(
            accumulatedUsage.promptTokens + accumulatedUsage.completionTokens);
    }
}

QString AiClient::formatHttpError(QNetworkReply *reply, const QByteArray &body) const {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString serverMsg = extractJsonErrorMessage(body);

    QString summary;
    if (status == 401) {
        summary = QStringLiteral("API Key 无效或未授权 (HTTP 401)");
    } else if (status == 403) {
        summary = QStringLiteral("无权访问该模型或接口受限 (HTTP 403)");
    } else if (status == 404) {
        summary = QStringLiteral("接口地址或模型不存在 (HTTP 404)，请检查 Base URL 与模型名");
    } else if (status == 429) {
        summary = QStringLiteral("请求过于频繁或账户额度不足 (HTTP 429)");
    } else if (status >= 500) {
        summary = QStringLiteral("AI 服务端暂时异常 (HTTP %1)").arg(status);
    } else if (reply->error() == QNetworkReply::OperationCanceledError
               || reply->error() == QNetworkReply::TimeoutError) {
        summary = QStringLiteral("请求超时，请检查网络或代理设置");
    } else if (status > 0) {
        summary = QStringLiteral("请求失败 (HTTP %1)").arg(status);
    } else {
        summary = QStringLiteral("网络连接失败：") + reply->errorString();
    }

    if (!serverMsg.isEmpty()) {
        summary += QStringLiteral("\n详情：") + serverMsg;
    }
    return summary;
}

void AiClient::handleFinished() {
    auto *reply = activeReply.data();
    const ActiveTask finishedTask = task;
    activeReply.clear();
    task = ActiveTask::None;

    if (!reply) return;
    const QByteArray remaining = reply->readAll();
    if (!remaining.isEmpty()) {
        rawResponseBuffer.append(remaining);
        if (finishedTask == ActiveTask::Chat) {
            sseBuffer.append(remaining);
            while (true) {
                const qsizetype nl = sseBuffer.indexOf('\n');
                if (nl < 0) break;
                QByteArray line = sseBuffer.left(nl);
                sseBuffer.remove(0, nl + 1);
                if (line.endsWith('\r')) line.chop(1);
                processSseLine(line);
            }
            if (!sseBuffer.trimmed().isEmpty()) {
                processSseLine(sseBuffer.trimmed());
                sseBuffer.clear();
            }
        }
    }

    if (cancelled) {
        reply->deleteLater();
        return;
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const bool httpOk = (reply->error() == QNetworkReply::NoError) && (status == 0 || (status >= 200 && status < 300));

    if (finishedTask == ActiveTask::Chat) {
        if (!httpOk) {
            // Graceful fallback: if a provider rejects tool definitions (400/422), retry once without tools.
            if (!retriedWithoutTools && !lastRequest.tools.isEmpty() && (status == 400 || status == 422)) {
                retriedWithoutTools = true;
                reply->deleteLater();
                AiRequest fallbackReq = lastRequest;
                fallbackReq.tools.clear();
                sendChat(fallbackReq, lastProxy);
                return;
            }
            const QString err = formatHttpError(reply, rawResponseBuffer);
            reply->deleteLater();
            emit chatFailed(err);
            return;
        }
        if (!receivedSseFrame && !rawResponseBuffer.trimmed().isEmpty()) {
            const QString errMsg = extractJsonErrorMessage(rawResponseBuffer);
            if (!errMsg.isEmpty() && accumulatedContent.isEmpty() && pendingToolCalls.isEmpty()) {
                reply->deleteLater();
                emit chatFailed(QStringLiteral("服务端返回错误：") + errMsg);
                return;
            }
            parseFallbackJsonBody(rawResponseBuffer);
        }
        if (!streamError.isEmpty()) {
            const QString err = QStringLiteral("AI 服务端返回错误：") + streamError;
            reply->deleteLater();
            emit chatFailed(err);
            return;
        }

        QVector<AiToolCall> validCalls;
        for (auto it = pendingToolCalls.cbegin(); it != pendingToolCalls.cend(); ++it) {
            if (!it.value().name.isEmpty()) {
                AiToolCall tc = it.value();
                if (tc.id.isEmpty()) tc.id = QStringLiteral("call_%1").arg(it.key());
                validCalls.append(tc);
            }
        }
        reply->deleteLater();
        if (!validCalls.isEmpty()) {
            emit toolCallsRequested(validCalls, accumulatedContent, accumulatedReasoning, accumulatedUsage);
        } else {
            emit chatFinished(accumulatedContent, accumulatedReasoning, accumulatedUsage);
        }
        return;
    }

    if (finishedTask == ActiveTask::Models) {
        if (!httpOk) {
            const QString err = formatHttpError(reply, rawResponseBuffer);
            reply->deleteLater();
            emit modelsFailed(err);
            return;
        }
        QStringList models;
        const QJsonDocument doc = QJsonDocument::fromJson(rawResponseBuffer);
        if (doc.isObject()) {
            const QJsonArray data = doc.object().value(QStringLiteral("data")).toArray();
            for (const auto &v : data) {
                if (!v.isObject()) continue;
                const QString id = v.toObject().value(QStringLiteral("id")).toString();
                if (!id.isEmpty()) models.append(id);
            }
        } else if (doc.isArray()) {
            for (const auto &v : doc.array()) {
                if (v.isString()) models.append(v.toString());
                else if (v.isObject()) {
                    const QString id = v.toObject().value(QStringLiteral("id")).toString();
                    if (!id.isEmpty()) models.append(id);
                }
            }
        }
        models.removeDuplicates();
        models.sort(Qt::CaseInsensitive);
        reply->deleteLater();
        if (models.isEmpty()) {
            emit modelsFailed(QStringLiteral("接口未返回可用模型列表，可手动输入模型名称。"));
        } else {
            emit modelsFetched(models);
        }
        return;
    }

    if (finishedTask == ActiveTask::TestConnection) {
        if (!httpOk) {
            const QString err = formatHttpError(reply, rawResponseBuffer);
            reply->deleteLater();
            emit connectionTested(false, err);
            return;
        }
        parseFallbackJsonBody(rawResponseBuffer);
        reply->deleteLater();
        const QString preview = accumulatedContent.trimmed().left(40);
        emit connectionTested(true,
                              preview.isEmpty()
                                  ? QStringLiteral("连接成功！接口响应正常。")
                                  : QStringLiteral("连接成功！模型回复：") + preview);
        return;
    }

    reply->deleteLater();
}
