#pragma once
#include "ai_types.h"
#include <QtWidgets>
#include <functional>

class AiClient;

struct AiEditorContext {
    QString selection;
    QString fileName;
    QString relativePath;
    QString workspaceRoot;
    int cursorLine = 1;
    int totalLines = 1;
    int totalChars = 0;
    bool largeDocument = false;
    // Lazy document text provider so cursor movements never copy huge logs unnecessarily.
    std::function<QString()> loadDocumentText;
};

struct AiToolExecutionResult {
    QString summary; // Compact human-readable trace shown in chat UI
    QString output;  // Payload returned to the AI model
};

class AiPanel : public QWidget {
    Q_OBJECT
public:
    explicit AiPanel(QWidget *parent = nullptr);
    ~AiPanel() override;

    void setConfig(const AiConfig &cfg);
    AiConfig config() const { return cfg; }
    void setContextProvider(std::function<AiEditorContext()> provider);
    void setToolBackend(const QVector<AiToolDef> &defs,
                        std::function<AiToolExecutionResult(const QString &name, const QJsonObject &args)> executor);
    void refreshContextHint();
    void refreshTheme();

    void sendUserMessage(const QString &userText, const QString &overrideSystemPrompt = {});
    void runPromptTemplate(const AiPromptTemplate &tpl, const QString &extraInput = {});
    void clearConversation();
    void stopGeneration();

    bool isBusy() const;
    QString lastAssistantReply() const { return lastReply; }
    QString lastAssistantReasoning() const { return lastReasoning; }

    // Exposed for unit tests to verify crisp Markdown HTML output.
    static QString renderMarkdownToHtml(const QString &markdown, bool dark);

signals:
    void insertTextRequested(const QString &text);
    void replaceSelectionRequested(const QString &text);
    void createNoteRequested(const QString &text);
    void generateFlowchartRequested();
    void openSettingsRequested(int tabIndex);
    void closeRequested();
    void activeProfileChanged(const QString &profileId);
    void replyCompleted(const QString &reply);
    void replyFailed(const QString &error);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct DisplayEntry {
        QString kind; // "user", "assistant", "tool"
        QString content;
        QString reasoning;
        QString badge;
    };

    AiConfig cfg;
    AiClient *client = nullptr;
    std::function<AiEditorContext()> contextProvider;
    QVector<AiToolDef> toolDefs;
    std::function<AiToolExecutionResult(const QString &name, const QJsonObject &args)> toolExecutor;

    QComboBox *profileCombo = nullptr;
    QComboBox *promptCombo = nullptr;
    QPushButton *runPromptBtn = nullptr;
    QCheckBox *includeSelectionCheck = nullptr;
    QCheckBox *includeDocCheck = nullptr;
    QCheckBox *enableToolsCheck = nullptr;
    QLabel *contextHintLabel = nullptr;
    QTextBrowser *chatView = nullptr;
    QPushButton *insertBtn = nullptr;
    QPushButton *replaceBtn = nullptr;
    QPushButton *newNoteBtn = nullptr;
    QPushButton *copyBtn = nullptr;
    QPlainTextEdit *inputEdit = nullptr;
    QPushButton *sendBtn = nullptr;
    QPushButton *stopBtn = nullptr;
    QLabel *statusLabel = nullptr;

    // Model-facing conversation history (includes tool calls & tool outputs)
    QVector<AiMessage> apiHistory;
    // UI-facing clean transcript entries
    QVector<DisplayEntry> displayEntries;

    QString activeSystemPrompt;
    QString streamingContent;
    QString streamingReasoning;
    QString lastReply;
    QString lastReasoning;
    AiUsage cumulativeUsage;
    int toolRound = 0;
    bool streaming = false;

    void rebuildProfileCombo();
    void rebuildPromptCombo();
    void renderConversation();
    void updateActionButtons();
    void setBusyUi(bool busy);
    void dispatchCurrentRequest();
    void handleQuickLink(const QUrl &url);
    QString buildSystemPromptWithMetadata(const QString &basePrompt, const AiEditorContext &ctx) const;
};

class AiSelectionDialog : public QDialog {
    Q_OBJECT
public:
    enum class Action {
        None = 0,
        ReplaceSelection = 1,
        InsertBelow = 2
    };

    explicit AiSelectionDialog(const AiConfig &config,
                               const AiPromptTemplate &tpl,
                               const QString &selectedText,
                               const QString &documentText = {},
                               QWidget *parent = nullptr);
    ~AiSelectionDialog() override;

    Action chosenAction() const { return action; }
    QString generatedText() const;
    void startGeneration();

private:
    AiConfig cfg;
    AiPromptTemplate promptTpl;
    QString originalSelection;
    QString docText;
    AiClient *client = nullptr;
    Action action = Action::None;

    QComboBox *profileCombo = nullptr;
    QLineEdit *extraInputEdit = nullptr;
    QPushButton *regenerateBtn = nullptr;
    QPushButton *stopBtn = nullptr;
    QPlainTextEdit *originalView = nullptr;
    QPlainTextEdit *reasoningView = nullptr;
    QLabel *reasoningLabel = nullptr;
    QPlainTextEdit *resultEdit = nullptr;
    QLabel *diffStatsLabel = nullptr;
    QLabel *statusLabel = nullptr;
    QPushButton *replaceBtn = nullptr;
    QPushButton *insertBelowBtn = nullptr;
    QPushButton *copyBtn = nullptr;

    void setBusy(bool busy);
    void updateStats();
};
