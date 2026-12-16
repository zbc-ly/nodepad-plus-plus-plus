#pragma once
#include "ai_types.h"
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

class AiClient : public QObject {
    Q_OBJECT
public:
    explicit AiClient(QObject *parent = nullptr);
    ~AiClient() override;

    bool isBusy() const;
    void sendChat(const AiRequest &request, const AiProxyConfig &proxy);
    void fetchModels(const AiProfile &profile, const AiProxyConfig &proxy);
    void testConnection(const AiProfile &profile, const AiProxyConfig &proxy);
    void cancel();

    static QUrl buildChatEndpoint(const AiProfile &profile);
    static QUrl buildModelsEndpoint(const AiProfile &profile);

signals:
    void chunkReceived(const QString &contentDelta, const QString &reasoningDelta);
    void toolCallsRequested(const QVector<AiToolCall> &calls,
                            const QString &assistantText,
                            const QString &reasoning,
                            const AiUsage &usage);
    void chatFinished(const QString &fullContent, const QString &fullReasoning, const AiUsage &usage);
    void chatFailed(const QString &errorMessage);
    void modelsFetched(const QStringList &models);
    void modelsFailed(const QString &errorMessage);
    void connectionTested(bool ok, const QString &message);

private:
    enum class ActiveTask {
        None,
        Chat,
        Models,
        TestConnection
    };

    QNetworkAccessManager *manager = nullptr;
    QPointer<QNetworkReply> activeReply;
    ActiveTask task = ActiveTask::None;
    AiProtocol activeProtocol = AiProtocol::OpenAiCompatible;
    bool cancelled = false;

    AiRequest lastRequest;
    AiProxyConfig lastProxy;
    bool retriedWithoutTools = false;

    QByteArray sseBuffer;
    QByteArray rawResponseBuffer;
    QString currentSseEvent;
    QString accumulatedContent;
    QString accumulatedReasoning;
    QString streamError;
    AiUsage accumulatedUsage;
    QMap<int, AiToolCall> pendingToolCalls;
    bool receivedSseFrame = false;

    void applyProxy(const AiProxyConfig &proxy, const QUrl &targetUrl);
    void resetState();
    void handleReadyRead();
    void handleFinished();
    void processSseLine(const QByteArray &line);
    void processOpenAiData(const QByteArray &payload);
    void processAnthropicData(const QString &eventName, const QByteArray &payload);
    void parseFallbackJsonBody(const QByteArray &body);
    QString formatHttpError(QNetworkReply *reply, const QByteArray &body) const;
};
