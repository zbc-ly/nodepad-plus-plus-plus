#include "ai_panel.h"
#include "ai_client.h"
#include "theme.h"
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QString t(const char *s) { return QString::fromUtf8(s); }

QString weekdayCn(int dow) {
    switch (dow) {
    case 1: return t("星期一");
    case 2: return t("星期二");
    case 3: return t("星期三");
    case 4: return t("星期四");
    case 5: return t("星期五");
    case 6: return t("星期六");
    default: return t("星期日");
    }
}

// Render inline Markdown (**bold**, *italic*, ~~strike~~, `code`) safely on already HTML-escaped text.
QString formatInlineMarkdown(const QString &rawLine, bool dark) {
    const QString inlineCodeBg = dark ? t("#1c222d") : t("#ebf2ee");
    const QString inlineCodeFg = dark ? t("#a6e3c2") : t("#1b5438");

    // Extract inline `code` spans first so formatting inside code stays literal.
    QString out;
    QStringList codeHolders;
    int pos = 0;
    const int n = int(rawLine.size());
    while (pos < n) {
        const int tick = int(rawLine.indexOf(u'`', pos));
        if (tick < 0) {
            out += rawLine.mid(pos).toHtmlEscaped();
            break;
        }
        const int close = int(rawLine.indexOf(u'`', tick + 1));
        if (close < 0) {
            out += rawLine.mid(pos).toHtmlEscaped();
            break;
        }
        out += rawLine.mid(pos, tick - pos).toHtmlEscaped();
        const QString codeText = rawLine.mid(tick + 1, close - tick - 1).toHtmlEscaped();
        const QString token = QStringLiteral("\uE000CODE%1\uE001").arg(codeHolders.size());
        codeHolders.append(
            t("<code style=\"background:%1;color:%2;font-family:Consolas,'Microsoft YaHei UI',monospace;font-size:11.5px;\">&nbsp;%3&nbsp;</code>")
                .arg(inlineCodeBg, inlineCodeFg, codeText));
        out += token;
        pos = close + 1;
    }

    // **bold** and __bold__
    static const QRegularExpression boldRe(QStringLiteral("\\*\\*(.+?)\\*\\*"));
    out.replace(boldRe, QStringLiteral("<b>\\1</b>"));
    // ~~strikethrough~~
    static const QRegularExpression strikeRe(QStringLiteral("~~(.+?)~~"));
    out.replace(strikeRe, QStringLiteral("<s>\\1</s>"));
    // *italic* (avoid matching inside words or bold remnants)
    static const QRegularExpression italicRe(QStringLiteral("(?<!\\*)\\*([^\\*\\n]+?)\\*(?!\\*)"));
    out.replace(italicRe, QStringLiteral("<i>\\1</i>"));

    for (int i = 0; i < codeHolders.size(); ++i) {
        out.replace(QStringLiteral("\uE000CODE%1\uE001").arg(i), codeHolders[i]);
    }
    return out;
}

bool isTableDividerLine(const QString &line) {
    const QString s = line.trimmed();
    if (!s.contains(u'-') || !s.contains(u'|')) return false;
    static const QRegularExpression re(QStringLiteral("^\\|?\\s*:?-{2,}:?\\s*(\\|\\s*:?-{2,}:?\\s*)+\\|?$"));
    return re.match(s).hasMatch();
}

QStringList splitTableCells(const QString &line) {
    QString s = line.trimmed();
    if (s.startsWith(u'|')) s.remove(0, 1);
    if (s.endsWith(u'|')) s.chop(1);
    QStringList cells = s.split(u'|');
    for (auto &c : cells) c = c.trimmed();
    return cells;
}

} // namespace

QString AiPanel::renderMarkdownToHtml(const QString &markdown, bool dark) {
    const QString codeBg = dark ? t("#0b0d12") : t("#f2f6f4");
    const QString codeBorder = dark ? t("#262d3a") : t("#d4e1da");
    const QString codeFg = dark ? t("#dce5f2") : t("#1e3128");
    const QString headingCol = dark ? t("#eef3fa") : t("#163827");
    const QString hrCol = dark ? t("#2a303c") : t("#d8e3dd");
    const QString quoteBg = dark ? t("#141922") : t("#f4f8f6");
    const QString quoteBorder = dark ? t("#3b6e56") : t("#78ab91");
    const QString tblBorder = dark ? t("#2d3442") : t("#cfdcd5");
    const QString tblHeadBg = dark ? t("#1b212c") : t("#e7f0eb");

    const QStringList lines = markdown.split(u'\n');
    QString html;
    int i = 0;
    const int n = int(lines.size());

    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6})\\s+(.+)$"));
    static const QRegularExpression hrRe(QStringLiteral("^ {0,3}(?:---+|_{3,}|\\*{3,})\\s*$"));
    static const QRegularExpression checkRe(QStringLiteral("^\\s*[-*+]\\s+\\[([ xX])\\]\\s+(.*)$"));
    static const QRegularExpression ulRe(QStringLiteral("^\\s*[-*+]\\s+(.*)$"));
    static const QRegularExpression olRe(QStringLiteral("^\\s*(\\d+)[.)]\\s+(.*)$"));
    static const QRegularExpression alertHeadRe(QStringLiteral("^\\[!([A-Za-z]+)\\]\\s*$"));

    while (i < n) {
        const QString &line = lines[i];
        const QString trimmed = line.trimmed();

        // Blank line
        if (trimmed.isEmpty()) {
            ++i;
            continue;
        }

        // Fenced code block
        if (trimmed.startsWith(t("```"))) {
            const QString lang = trimmed.mid(3).trimmed();
            QStringList codeLines;
            ++i;
            while (i < n && !lines[i].trimmed().startsWith(t("```"))) {
                codeLines.append(lines[i]);
                ++i;
            }
            if (i < n) ++i;
            const QString langTag = lang.isEmpty()
                ? QString()
                : t("<div style=\"font-size:10px;color:%1;margin-bottom:4px;\">%2</div>")
                      .arg(dark ? t("#7d8999") : t("#61756b"), lang.toHtmlEscaped());
            html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"7\" style=\"margin:6px 0;background:%1;border:1px solid %2;\">"
                      "<tr><td>%3<pre style=\"margin:0;white-space:pre-wrap;font-family:Consolas,'Microsoft YaHei UI',monospace;font-size:11.5px;color:%4;\">%5</pre></td></tr></table>")
                        .arg(codeBg, codeBorder, langTag, codeFg, codeLines.join(u'\n').toHtmlEscaped());
            continue;
        }

        // Horizontal rule
        if (hrRe.match(line).hasMatch()) {
            html += t("<hr style=\"border:0;border-top:1px solid %1;margin:8px 0;\"/>").arg(hrCol);
            ++i;
            continue;
        }

        // Heading
        const auto hm = headingRe.match(line);
        if (hm.hasMatch()) {
            const int level = int(hm.capturedLength(1));
            const int px = level == 1 ? 16 : level == 2 ? 14 : level == 3 ? 13 : 12;
            html += t("<div style=\"font-size:%1px;font-weight:700;color:%2;margin:8px 0 4px 0;\">%3</div>")
                        .arg(px)
                        .arg(headingCol, formatInlineMarkdown(hm.captured(2).trimmed(), dark));
            ++i;
            continue;
        }

        // Markdown table
        if (line.contains(u'|') && i + 1 < n && isTableDividerLine(lines[i + 1])) {
            const QStringList headers = splitTableCells(line);
            i += 2;
            QVector<QStringList> rows;
            while (i < n && lines[i].contains(u'|') && !lines[i].trimmed().isEmpty()) {
                rows.append(splitTableCells(lines[i]));
                ++i;
            }
            html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"5\" style=\"margin:6px 0;border-collapse:collapse;border:1px solid %1;font-size:11.5px;\">")
                        .arg(tblBorder);
            html += t("<tr style=\"background:%1;\">").arg(tblHeadBg);
            for (const auto &h : headers) {
                html += t("<th align=\"left\" style=\"border:1px solid %1;font-weight:600;\">%2</th>")
                            .arg(tblBorder, formatInlineMarkdown(h, dark));
            }
            html += t("</tr>");
            for (const auto &r : rows) {
                html += t("<tr>");
                for (int c = 0; c < headers.size(); ++c) {
                    const QString cell = c < r.size() ? r[c] : QString();
                    html += t("<td style=\"border:1px solid %1;\">%2</td>")
                                .arg(tblBorder, formatInlineMarkdown(cell, dark));
                }
                html += t("</tr>");
            }
            html += t("</table>");
            continue;
        }

        // Blockquote or GitHub Alert (> [!WARNING] ...)
        if (trimmed.startsWith(u'>')) {
            QStringList qLines;
            while (i < n && lines[i].trimmed().startsWith(u'>')) {
                QString ql = lines[i].trimmed().mid(1);
                if (ql.startsWith(u' ')) ql.remove(0, 1);
                qLines.append(ql);
                ++i;
            }
            QString alertType;
            if (!qLines.isEmpty()) {
                const auto am = alertHeadRe.match(qLines.first().trimmed());
                if (am.hasMatch()) {
                    alertType = am.captured(1).toUpper();
                    qLines.removeFirst();
                }
            }
            QString accent = quoteBorder;
            QString boxBg = quoteBg;
            QString badgeTitle;
            if (!alertType.isEmpty()) {
                if (alertType == t("WARNING")) {
                    accent = dark ? t("#e0a44c") : t("#c47a18");
                    boxBg = dark ? t("#241d13") : t("#fdf6ea");
                    badgeTitle = t("⚠ 警告");
                } else if (alertType == t("CAUTION")) {
                    accent = dark ? t("#e06c6c") : t("#b83a3a");
                    boxBg = dark ? t("#261517") : t("#fdf0f0");
                    badgeTitle = t("⛔ 危险");
                } else if (alertType == t("TIP")) {
                    accent = dark ? t("#5ec28c") : t("#23734a");
                    boxBg = dark ? t("#13231b") : t("#eef8f2");
                    badgeTitle = t("💡 建议");
                } else if (alertType == t("IMPORTANT")) {
                    accent = dark ? t("#8b84e8") : t("#5b4cc4");
                    boxBg = dark ? t("#191729") : t("#f3f1fd");
                    badgeTitle = t("★ 重要");
                } else {
                    accent = dark ? t("#64a5dc") : t("#2b6ca3");
                    boxBg = dark ? t("#131d28") : t("#eef5fc");
                    badgeTitle = alertType == t("REMARK") ? t("📝 备注") : t("ℹ 提示");
                }
            }
            QStringList bodyHtml;
            for (const auto &ql : qLines) bodyHtml.append(formatInlineMarkdown(ql, dark));
            const QString headerHtml = badgeTitle.isEmpty()
                ? QString()
                : t("<div style=\"font-weight:700;color:%1;margin-bottom:3px;\">%2</div>").arg(accent, badgeTitle);
            html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\" style=\"margin:6px 0;background:%1;border-left:3px solid %2;\">"
                      "<tr><td>%3%4</td></tr></table>")
                        .arg(boxBg, accent, headerHtml, bodyHtml.join(t("<br/>")));
            continue;
        }

        // Checklist / Bullet list
        if (checkRe.match(line).hasMatch() || ulRe.match(line).hasMatch()) {
            html += t("<div style=\"margin:4px 0 4px 4px;\">");
            while (i < n) {
                const auto cm = checkRe.match(lines[i]);
                if (cm.hasMatch()) {
                    const bool done = cm.captured(1).compare(t("x"), Qt::CaseInsensitive) == 0;
                    const QString mark = done ? t("☑") : t("☐");
                    html += t("<div style=\"margin:2px 0;\"><span style=\"color:%1;font-weight:600;\">%2</span> %3</div>")
                                .arg(done ? (dark ? t("#6fd9a3") : t("#24754d")) : (dark ? t("#8a95a6") : t("#5c7066")),
                                     mark,
                                     formatInlineMarkdown(cm.captured(2), dark));
                    ++i;
                    continue;
                }
                const auto um = ulRe.match(lines[i]);
                if (um.hasMatch()) {
                    html += t("<div style=\"margin:2px 0;\">• %1</div>").arg(formatInlineMarkdown(um.captured(1), dark));
                    ++i;
                    continue;
                }
                break;
            }
            html += t("</div>");
            continue;
        }

        // Ordered list
        if (olRe.match(line).hasMatch()) {
            html += t("<div style=\"margin:4px 0 4px 4px;\">");
            while (i < n) {
                const auto om = olRe.match(lines[i]);
                if (!om.hasMatch()) break;
                html += t("<div style=\"margin:2px 0;\"><b>%1.</b> %2</div>")
                            .arg(om.captured(1), formatInlineMarkdown(om.captured(2), dark));
                ++i;
            }
            html += t("</div>");
            continue;
        }

        // Regular paragraph (group consecutive plain lines)
        QStringList paraLines;
        while (i < n) {
            const QString &pl = lines[i];
            const QString pt = pl.trimmed();
            if (pt.isEmpty() || pt.startsWith(t("```")) || pt.startsWith(u'>')
                || headingRe.match(pl).hasMatch() || hrRe.match(pl).hasMatch()
                || checkRe.match(pl).hasMatch() || ulRe.match(pl).hasMatch() || olRe.match(pl).hasMatch()
                || (pl.contains(u'|') && i + 1 < n && isTableDividerLine(lines[i + 1]))) {
                break;
            }
            paraLines.append(formatInlineMarkdown(pl, dark));
            ++i;
        }
        html += t("<div style=\"margin:4px 0;\">%1</div>").arg(paraLines.join(t("<br/>")));
    }

    return html;
}

AiPanel::AiPanel(QWidget *parent)
    : QWidget(parent), client(new AiClient(this)) {
    setObjectName(t("aiSidebar"));
    setMinimumWidth(290);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 2, 6, 2);
    outer->setSpacing(0);

    auto *card = new QFrame(this);
    card->setObjectName(t("aiCard"));
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(6);
    outer->addWidget(card, 1);

    // Header row
    auto *header = new QHBoxLayout;
    header->setContentsMargins(2, 0, 0, 0);
    header->setSpacing(4);
    auto *title = new QLabel(t("AI 助手"));
    title->setObjectName(t("aiTitle"));
    header->addWidget(title);

    profileCombo = new QComboBox(card);
    profileCombo->setObjectName(t("aiProfileCombo"));
    profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(profileCombo, qOverload<int>(&QComboBox::activated), this, [this](int idx) {
        if (idx < 0) return;
        const QString id = profileCombo->itemData(idx).toString();
        if (!id.isEmpty() && id != cfg.activeProfileId) {
            cfg.activeProfileId = id;
            emit activeProfileChanged(id);
        }
    });
    header->addWidget(profileCombo, 1);

    auto makeHeaderBtn = [&](const QString &obj, const QString &iconKey, const QString &tip) {
        auto *b = new QToolButton(card);
        b->setObjectName(obj);
        b->setIcon(Theme::icon(iconKey));
        b->setToolTip(tip);
        b->setFixedSize(24, 24);
        header->addWidget(b);
        return b;
    };
    auto *settingsBtn = makeHeaderBtn(t("aiSettingsBtn"), t("settings"), t("AI 模型与 Prompt 设置"));
    connect(settingsBtn, &QToolButton::clicked, this, [this] { emit openSettingsRequested(0); });
    auto *clearBtn = makeHeaderBtn(t("aiClearBtn"), t("trash"), t("清空当前对话"));
    connect(clearBtn, &QToolButton::clicked, this, &AiPanel::clearConversation);
    auto *closeBtn = makeHeaderBtn(t("aiCloseBtn"), t("关闭"), t("关闭 AI 助手面板  Ctrl+Shift+Y"));
    connect(closeBtn, &QToolButton::clicked, this, &AiPanel::closeRequested);
    layout->addLayout(header);

    // Quick prompt template bar
    auto *tplRow = new QHBoxLayout;
    tplRow->setSpacing(4);
    promptCombo = new QComboBox(card);
    promptCombo->setObjectName(t("aiPromptCombo"));
    promptCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    tplRow->addWidget(promptCombo, 1);
    runPromptBtn = new QPushButton(t("套用模板"), card);
    runPromptBtn->setObjectName(t("aiRunPromptBtn"));
    runPromptBtn->setToolTip(t("使用所选 Prompt 模板结合当前文档/选区一键运行"));
    connect(runPromptBtn, &QPushButton::clicked, this, [this] {
        const QString tplId = promptCombo->currentData().toString();
        for (const auto &tpl : cfg.prompts) {
            if (tpl.id == tplId) {
                const QString extra = inputEdit->toPlainText().trimmed();
                inputEdit->clear();
                runPromptTemplate(tpl, extra);
                return;
            }
        }
    });
    tplRow->addWidget(runPromptBtn);
    layout->addLayout(tplRow);

    // Smart context & workspace tools strip (ALL ON by default so AI understands the note immediately!)
    auto *ctxRow = new QHBoxLayout;
    ctxRow->setSpacing(5);
    includeSelectionCheck = new QCheckBox(t("选区"), card);
    includeSelectionCheck->setObjectName(t("aiIncludeSelection"));
    includeSelectionCheck->setProperty("pill", true);
    includeSelectionCheck->setChecked(true);
    includeSelectionCheck->setToolTip(t("选中正文时优先附带选中内容"));

    includeDocCheck = new QCheckBox(t("当前文档"), card);
    includeDocCheck->setObjectName(t("aiIncludeDocument"));
    includeDocCheck->setProperty("pill", true);
    includeDocCheck->setChecked(true);
    includeDocCheck->setToolTip(t("自动读取当前笔记；超大日志会按提问日期（如本月/周报）或末尾最新记录智能截取"));

    enableToolsCheck = new QCheckBox(t("工作区工具"), card);
    enableToolsCheck->setObjectName(t("aiEnableTools"));
    enableToolsCheck->setProperty("pill", true);
    enableToolsCheck->setChecked(true);
    enableToolsCheck->setToolTip(t("允许 AI 按需检索并读取当前工作区内的其他笔记与大文档指定行（只读安全）"));

    connect(includeSelectionCheck, &QCheckBox::toggled, this, [this](bool) { refreshContextHint(); });
    connect(includeDocCheck, &QCheckBox::toggled, this, [this](bool) { refreshContextHint(); });
    connect(enableToolsCheck, &QCheckBox::toggled, this, [this](bool) { refreshContextHint(); });

    contextHintLabel = new QLabel(card);
    contextHintLabel->setObjectName(t("aiContextHint"));
    contextHintLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    ctxRow->addWidget(includeSelectionCheck);
    ctxRow->addWidget(includeDocCheck);
    ctxRow->addWidget(enableToolsCheck);
    ctxRow->addWidget(contextHintLabel, 1);
    layout->addLayout(ctxRow);

    // Conversation view
    chatView = new QTextBrowser(card);
    chatView->setObjectName(t("aiChatView"));
    chatView->setOpenLinks(false);
    chatView->setOpenExternalLinks(false);
    chatView->setReadOnly(true);
    connect(chatView, &QTextBrowser::anchorClicked, this, &AiPanel::handleQuickLink);
    layout->addWidget(chatView, 1);

    // Reply action bar
    auto *actRow = new QHBoxLayout;
    actRow->setSpacing(4);
    insertBtn = new QPushButton(t("插入光标处"), card);
    insertBtn->setObjectName(t("aiInsertBtn"));
    replaceBtn = new QPushButton(t("替换选区"), card);
    replaceBtn->setObjectName(t("aiReplaceBtn"));
    newNoteBtn = new QPushButton(t("新建临时笔记"), card);
    newNoteBtn->setObjectName(t("aiNewNoteBtn"));
    copyBtn = new QPushButton(t("复制"), card);
    copyBtn->setObjectName(t("aiCopyBtn"));
    for (auto *b : {insertBtn, replaceBtn, newNoteBtn, copyBtn}) {
        b->setStyleSheet(t("QPushButton{padding:3px 7px;font-size:11px;}"));
        actRow->addWidget(b);
    }
    actRow->addStretch(1);
    connect(insertBtn, &QPushButton::clicked, this, [this] {
        if (!lastReply.isEmpty()) emit insertTextRequested(lastReply);
    });
    connect(replaceBtn, &QPushButton::clicked, this, [this] {
        if (!lastReply.isEmpty()) emit replaceSelectionRequested(lastReply);
    });
    connect(newNoteBtn, &QPushButton::clicked, this, [this] {
        if (!lastReply.isEmpty()) emit createNoteRequested(lastReply);
    });
    connect(copyBtn, &QPushButton::clicked, this, [this] {
        if (!lastReply.isEmpty()) {
            QGuiApplication::clipboard()->setText(lastReply);
            statusLabel->setText(t("已复制最新回复到剪贴板"));
        }
    });
    layout->addLayout(actRow);

    // Input box & send/stop
    inputEdit = new QPlainTextEdit(card);
    inputEdit->setObjectName(t("aiInput"));
    inputEdit->setPlaceholderText(t("直接提问，如“根据当前记录生成本月月报”或“查下工作区 docker 命令”…（Ctrl+Enter 发送）"));
    inputEdit->setFixedHeight(74);
    inputEdit->installEventFilter(this);
    layout->addWidget(inputEdit);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setSpacing(6);
    statusLabel = new QLabel(t("就绪"), card);
    statusLabel->setObjectName(t("aiStatusLabel"));
    statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bottomRow->addWidget(statusLabel, 1);

    stopBtn = new QPushButton(t("停止"), card);
    stopBtn->setObjectName(t("aiStopBtn"));
    stopBtn->hide();
    connect(stopBtn, &QPushButton::clicked, this, &AiPanel::stopGeneration);
    bottomRow->addWidget(stopBtn);

    sendBtn = new QPushButton(t("发送"), card);
    sendBtn->setObjectName(t("aiPrimaryBtn"));
    sendBtn->setDefault(true);
    connect(sendBtn, &QPushButton::clicked, this, [this] {
        const QString text = inputEdit->toPlainText().trimmed();
        if (text.isEmpty()) return;
        inputEdit->clear();
        sendUserMessage(text);
    });
    bottomRow->addWidget(sendBtn);
    layout->addLayout(bottomRow);

    // Client signals
    connect(client, &AiClient::chunkReceived, this, [this](const QString &contentDelta, const QString &reasoningDelta) {
        streamingContent.append(contentDelta);
        streamingReasoning.append(reasoningDelta);
        renderConversation();
    });

    connect(client, &AiClient::toolCallsRequested, this, [this](const QVector<AiToolCall> &calls,
                                                                 const QString &assistantText,
                                                                 const QString &reasoning,
                                                                 const AiUsage &usage) {
        cumulativeUsage.promptTokens += usage.promptTokens;
        cumulativeUsage.completionTokens += usage.completionTokens;
        cumulativeUsage.totalTokens += usage.totalTokens;

        AiMessage asstCallMsg;
        asstCallMsg.role = QStringLiteral("assistant");
        asstCallMsg.content = assistantText;
        asstCallMsg.reasoning = reasoning;
        asstCallMsg.toolCalls = calls;
        apiHistory.append(asstCallMsg);

        if (!assistantText.trimmed().isEmpty() || !reasoning.trimmed().isEmpty()) {
            displayEntries.append({QStringLiteral("assistant"), assistantText, reasoning, t("调用本地工具前")});
        }

        streamingContent.clear();
        streamingReasoning.clear();

        constexpr int maxToolRounds = 5;
        if (!toolExecutor || toolRound >= maxToolRounds) {
            // Stop looping and ask model for final answer without tools.
            AiMessage limitMsg;
            limitMsg.role = QStringLiteral("tool");
            limitMsg.toolCallId = calls.first().id;
            limitMsg.toolName = calls.first().name;
            limitMsg.content = t("已达到工具调用轮数上限，请直接基于已有信息回答用户。");
            apiHistory.append(limitMsg);
            toolRound = maxToolRounds;
            dispatchCurrentRequest();
            return;
        }

        ++toolRound;
        for (const auto &tc : calls) {
            const QJsonObject argsObj = QJsonDocument::fromJson(tc.arguments.toUtf8()).object();
            statusLabel->setText(t("正在执行本地工具：%1…").arg(tc.name));
            const AiToolExecutionResult execRes = toolExecutor(tc.name, argsObj);
            displayEntries.append({
                QStringLiteral("tool"),
                execRes.summary.isEmpty() ? (tc.name + t(" 执行完成")) : execRes.summary,
                QString(),
                tc.name
            });

            AiMessage toolMsg;
            toolMsg.role = QStringLiteral("tool");
            toolMsg.toolCallId = tc.id;
            toolMsg.toolName = tc.name;
            toolMsg.content = execRes.output;
            apiHistory.append(toolMsg);
        }

        renderConversation();
        dispatchCurrentRequest();
    });

    connect(client, &AiClient::chatFinished, this, [this](const QString &fullContent, const QString &fullReasoning, const AiUsage &usage) {
        streaming = false;
        setBusyUi(false);

        cumulativeUsage.promptTokens += usage.promptTokens;
        cumulativeUsage.completionTokens += usage.completionTokens;
        cumulativeUsage.totalTokens += usage.totalTokens;

        AiMessage msg;
        msg.role = QStringLiteral("assistant");
        msg.content = fullContent;
        msg.reasoning = fullReasoning;
        apiHistory.append(msg);

        const AiProfile *prof = cfg.activeProfile();
        const QString modelTag = prof ? prof->name : QString();
        displayEntries.append({QStringLiteral("assistant"), fullContent, fullReasoning, modelTag});

        lastReply = fullContent;
        lastReasoning = fullReasoning;
        streamingContent.clear();
        streamingReasoning.clear();
        renderConversation();
        updateActionButtons();
        if (cumulativeUsage.totalTokens > 0) {
            statusLabel->setText(t("完成 · Tokens %1（入 %2 / 出 %3）")
                                     .arg(cumulativeUsage.totalTokens)
                                     .arg(cumulativeUsage.promptTokens)
                                     .arg(cumulativeUsage.completionTokens));
        } else {
            statusLabel->setText(t("已完成"));
        }
        emit replyCompleted(fullContent);
    });

    connect(client, &AiClient::chatFailed, this, [this](const QString &err) {
        streaming = false;
        setBusyUi(false);
        if (!streamingContent.isEmpty()) {
            displayEntries.append({
                QStringLiteral("assistant"),
                streamingContent + t("\n\n> [!WARNING]\n> 生成中断：") + err,
                streamingReasoning,
                t("已中断")
            });
            lastReply = streamingContent;
        } else {
            displayEntries.append({
                QStringLiteral("assistant"),
                t("> [!WARNING]\n> 请求失败：") + err,
                QString(),
                t("错误")
            });
        }
        streamingContent.clear();
        streamingReasoning.clear();
        renderConversation();
        updateActionButtons();
        statusLabel->setText(err.section(u'\n', 0, 0));
        statusLabel->setToolTip(err);
        emit replyFailed(err);
    });

    updateActionButtons();
    renderConversation();
}

AiPanel::~AiPanel() {
    if (client) client->cancel();
}

void AiPanel::setConfig(const AiConfig &next) {
    cfg = next;
    rebuildProfileCombo();
    rebuildPromptCombo();
    refreshContextHint();
}

void AiPanel::setContextProvider(std::function<AiEditorContext()> provider) {
    contextProvider = std::move(provider);
    refreshContextHint();
}

void AiPanel::setToolBackend(const QVector<AiToolDef> &defs,
                             std::function<AiToolExecutionResult(const QString &name, const QJsonObject &args)> executor) {
    toolDefs = defs;
    toolExecutor = std::move(executor);
}

void AiPanel::refreshContextHint() {
    if (!contextProvider) {
        contextHintLabel->setText(QString());
        return;
    }
    const AiEditorContext ctx = contextProvider();
    QStringList parts;
    if (includeSelectionCheck->isChecked() && !ctx.selection.trimmed().isEmpty()) {
        parts.append(t("选区 %1 字").arg(ctx.selection.size()));
    }
    if (includeDocCheck->isChecked() && ctx.totalChars > 0) {
        if (ctx.totalChars > cfg.maxContextChars) {
            parts.append(t("智能截取(%1万字)").arg(QString::number(ctx.totalChars / 10000.0, 'f', 1)));
        } else {
            parts.append(t("全文 %1 字").arg(ctx.totalChars));
        }
    }
    contextHintLabel->setText(parts.isEmpty() ? t("纯对话") : parts.join(t(" · ")));
    contextHintLabel->setToolTip(ctx.fileName.isEmpty()
                                     ? QString()
                                     : t("当前文件：%1（共 %2 行 / %3 字符，光标在第 %4 行）")
                                           .arg(ctx.fileName)
                                           .arg(ctx.totalLines)
                                           .arg(ctx.totalChars)
                                           .arg(ctx.cursorLine));
}

void AiPanel::refreshTheme() {
    renderConversation();
}

bool AiPanel::isBusy() const {
    return streaming || (client && client->isBusy());
}

void AiPanel::rebuildProfileCombo() {
    QSignalBlocker b(profileCombo);
    profileCombo->clear();
    int activeIdx = 0;
    for (int i = 0; i < cfg.profiles.size(); ++i) {
        const auto &p = cfg.profiles[i];
        profileCombo->addItem(p.name, p.id);
        profileCombo->setItemData(i, p.model, Qt::ToolTipRole);
        if (p.id == cfg.activeProfileId) activeIdx = i;
    }
    if (profileCombo->count() > 0) profileCombo->setCurrentIndex(activeIdx);
}

void AiPanel::rebuildPromptCombo() {
    QSignalBlocker b(promptCombo);
    promptCombo->clear();
    for (const auto &tpl : cfg.prompts) {
        if (tpl.category == QStringLiteral("chat") || tpl.category == QStringLiteral("both")) {
            promptCombo->addItem(tpl.name, tpl.id);
        }
    }
    runPromptBtn->setEnabled(promptCombo->count() > 0 && !isBusy());
}

QString AiPanel::buildSystemPromptWithMetadata(const QString &basePrompt, const AiEditorContext &ctx) const {
    const QDate today = QDate::currentDate();
    QStringList meta;
    meta.append(t("当前系统日期：%1（%2）").arg(today.toString(QStringLiteral("yyyy-MM-dd")), weekdayCn(today.dayOfWeek())));
    if (!ctx.fileName.isEmpty()) {
        meta.append(t("当前打开文件：%1（共 %2 行，%3 字符，光标位于第 %4 行）")
                        .arg(ctx.relativePath.isEmpty() ? ctx.fileName : ctx.relativePath)
                        .arg(ctx.totalLines)
                        .arg(ctx.totalChars)
                        .arg(ctx.cursorLine));
    }
    return basePrompt.trimmed() + t("\n\n【当前环境信息】\n") + meta.join(u'\n');
}

void AiPanel::sendUserMessage(const QString &userText, const QString &overrideSystemPrompt) {
    if (isBusy()) return;
    const AiProfile *prof = cfg.activeProfile();
    if (!prof || prof->baseUrl.trimmed().isEmpty() || prof->model.trimmed().isEmpty()) {
        statusLabel->setText(t("请先在 AI 设置中配置服务商与模型"));
        emit openSettingsRequested(0);
        return;
    }

    AiEditorContext ctx;
    if (contextProvider) ctx = contextProvider();

    QStringList ctxBlocks;
    QStringList badgeParts;

    if (includeSelectionCheck->isChecked() && !ctx.selection.trimmed().isEmpty()) {
        QString sel = ctx.selection;
        if (sel.size() > cfg.maxContextChars) sel = sel.left(cfg.maxContextChars) + t("\n…(选区已截断)");
        ctxBlocks.append(t("【当前选中内容】\n") + sel);
        badgeParts.append(t("选区 %1 字").arg(ctx.selection.size()));
    }

    if (includeDocCheck->isChecked() && ctx.totalChars > 0 && ctx.loadDocumentText) {
        const QString fullText = ctx.loadDocumentText();
        const AiSmartContext smart = Ai::extractSmartDocumentContext(
            fullText,
            ctx.fileName,
            userText,
            ctx.cursorLine,
            cfg.maxContextChars);
        if (!smart.content.trimmed().isEmpty()) {
            ctxBlocks.append(t("【当前文档：%1】\n%2")
                                 .arg(ctx.fileName.isEmpty() ? t("未命名") : ctx.fileName, smart.content));
            badgeParts.append((ctx.fileName.isEmpty() ? t("当前文档") : ctx.fileName) + t(" · ") + smart.summary);
        }
    }

    const QString composed = ctxBlocks.isEmpty()
        ? userText
        : (ctxBlocks.join(t("\n\n")) + t("\n\n【用户请求】\n") + userText);

    const QString badge = badgeParts.isEmpty() ? QString() : (t("📎 ") + badgeParts.join(t("  |  ")));
    displayEntries.append({QStringLiteral("user"), userText, QString(), badge});

    AiMessage apiUserMsg;
    apiUserMsg.role = QStringLiteral("user");
    apiUserMsg.content = composed;
    apiHistory.append(apiUserMsg);

    activeSystemPrompt = buildSystemPromptWithMetadata(
        overrideSystemPrompt.isEmpty() ? cfg.systemPrompt : overrideSystemPrompt,
        ctx);
    toolRound = 0;
    cumulativeUsage = AiUsage{};
    streaming = true;
    streamingContent.clear();
    streamingReasoning.clear();
    setBusyUi(true);
    if (!badgeParts.isEmpty()) contextHintLabel->setText(badgeParts.last());
    renderConversation();
    dispatchCurrentRequest();
}

void AiPanel::dispatchCurrentRequest() {
    const AiProfile *prof = cfg.activeProfile();
    if (!prof) return;

    AiRequest req;
    req.profile = *prof;
    req.temperature = prof->temperature;
    req.maxTokens = prof->maxTokens;
    req.systemPrompt = activeSystemPrompt;
    req.messages = apiHistory;
    req.stream = true;
    if (enableToolsCheck->isChecked() && toolExecutor && !toolDefs.isEmpty() && toolRound < 5) {
        req.tools = toolDefs;
    }

    statusLabel->setText(toolRound > 0
                             ? t("正在整理工具结果（%1）…").arg(prof->model)
                             : t("正在请求 %1…").arg(prof->model));
    client->sendChat(req, cfg.proxy);
}

void AiPanel::runPromptTemplate(const AiPromptTemplate &tpl, const QString &extraInput) {
    if (isBusy()) return;
    AiEditorContext ctx;
    if (contextProvider) ctx = contextProvider();
    // If template references {{selection}} explicitly and selection is present, render it;
    // otherwise smart document context in sendUserMessage automatically supplies date-matched or full doc!
    QString rendered = Ai::renderPromptTemplate(tpl.userPromptTemplate, ctx.selection, QString(), extraInput);
    if (rendered.isEmpty()) rendered = tpl.name;
    // Ensure document context is enabled for chat templates like 本月月报 / 本周周报.
    if (tpl.category == QStringLiteral("chat") && !includeDocCheck->isChecked()) {
        includeDocCheck->setChecked(true);
    }
    sendUserMessage(rendered, tpl.systemPrompt);
}

void AiPanel::handleQuickLink(const QUrl &url) {
    if (isBusy()) return;
    if (url.scheme() != QStringLiteral("nodepad-ai")) return;
    const QString action = url.host();
    if (action == QStringLiteral("monthly")) {
        for (const auto &tpl : cfg.prompts) {
            if (tpl.id == QStringLiteral("tpl_monthly_report")) { runPromptTemplate(tpl); return; }
        }
        sendUserMessage(t("请根据当前文档中的本月工作记录，整理一份结构清晰、可直接提交的本月月报。"));
    } else if (action == QStringLiteral("weekly")) {
        for (const auto &tpl : cfg.prompts) {
            if (tpl.id == QStringLiteral("tpl_weekly_report")) { runPromptTemplate(tpl); return; }
        }
        sendUserMessage(t("请根据当前文档中的本周工作记录，整理一份本周周报。"));
    } else if (action == QStringLiteral("summarize")) {
        sendUserMessage(t("请总结当前文档的核心内容、关键结论和待办事项。"));
    } else if (action == QStringLiteral("flowchart")) {
        emit generateFlowchartRequested();
    }
}

void AiPanel::clearConversation() {
    stopGeneration();
    apiHistory.clear();
    displayEntries.clear();
    streamingContent.clear();
    streamingReasoning.clear();
    lastReply.clear();
    lastReasoning.clear();
    updateActionButtons();
    renderConversation();
    refreshContextHint();
    statusLabel->setText(t("已清空对话"));
}

void AiPanel::stopGeneration() {
    if (!isBusy()) return;
    client->cancel();
    streaming = false;
    if (!streamingContent.isEmpty()) {
        AiMessage msg;
        msg.role = QStringLiteral("assistant");
        msg.content = streamingContent;
        msg.reasoning = streamingReasoning;
        apiHistory.append(msg);
        displayEntries.append({QStringLiteral("assistant"), streamingContent, streamingReasoning, t("已手动停止")});
        lastReply = streamingContent;
        lastReasoning = streamingReasoning;
    }
    streamingContent.clear();
    streamingReasoning.clear();
    setBusyUi(false);
    updateActionButtons();
    renderConversation();
    statusLabel->setText(t("已停止生成"));
}

void AiPanel::setBusyUi(bool busy) {
    sendBtn->setVisible(!busy);
    stopBtn->setVisible(busy);
    runPromptBtn->setEnabled(!busy && promptCombo->count() > 0);
    profileCombo->setEnabled(!busy);
}

void AiPanel::updateActionButtons() {
    const bool hasReply = !lastReply.trimmed().isEmpty() && !streaming;
    insertBtn->setEnabled(hasReply);
    replaceBtn->setEnabled(hasReply);
    newNoteBtn->setEnabled(hasReply);
    copyBtn->setEnabled(hasReply);
}

void AiPanel::renderConversation() {
    const bool dark = Theme::isDark();
    const QString bg = dark ? t("#0d0f13") : t("#ffffff");
    const QString textCol = dark ? t("#e2e7ef") : t("#1f2d26");
    const QString userBg = dark ? t("#182c23") : t("#eaf4ee");
    const QString userBorder = dark ? t("#2d5240") : t("#c2dccd");
    const QString userRoleCol = dark ? t("#7ee0ae") : t("#1d5a3c");
    const QString asstBg = dark ? t("#151820") : t("#f8faf9");
    const QString asstBorder = dark ? t("#262c38") : t("#dce5df");
    const QString asstRoleCol = dark ? t("#9cb4d6") : t("#3b5247");
    const QString toolBg = dark ? t("#141a24") : t("#f1f6fa");
    const QString toolBorder = dark ? t("#273549") : t("#cddde9");
    const QString toolFg = dark ? t("#8ebae6") : t("#295880");
    const QString reasonBg = dark ? t("#12151b") : t("#f3f5f8");
    const QString reasonFg = dark ? t("#8d97a8") : t("#5a6978");
    const QString muted = dark ? t("#7d8796") : t("#687a70");
    const QString linkCol = dark ? t("#7be0ad") : t("#1f6443");

    QString html = t("<html><body style=\"background:%1;color:%2;font-family:'Microsoft YaHei UI',sans-serif;font-size:12.5px;line-height:1.58;margin:4px;\">")
                       .arg(bg, textCol);

    if (displayEntries.isEmpty() && !streaming) {
        html += t("<div style=\"color:%1;text-align:center;padding:24px 10px 14px 10px;\">"
                  "<div style=\"font-size:14.5px;font-weight:700;color:%2;margin-bottom:6px;\">nodepad+++ 智能工作区助手</div>"
                  "<div style=\"margin-bottom:10px;\">已自动关联当前笔记与工作区只读检索工具；大日志按日期智能精准截取。</div>"
                  "</div>"
                  "<table width=\"100%\" cellspacing=\"6\" cellpadding=\"7\">"
                  "<tr>"
                  "<td width=\"50%\" style=\"background:%3;border:1px solid %4;\"><a href=\"nodepad-ai://monthly\" style=\"color:%5;text-decoration:none;font-weight:600;\">📅 生成本月月报</a><div style=\"font-size:11px;color:%1;margin-top:2px;\">自动提取本月全部日期分段</div></td>"
                  "<td width=\"50%\" style=\"background:%3;border:1px solid %4;\"><a href=\"nodepad-ai://weekly\" style=\"color:%5;text-decoration:none;font-weight:600;\">📋 整理本周周报</a><div style=\"font-size:11px;color:%1;margin-top:2px;\">汇总近 7 天记录与下周计划</div></td>"
                  "</tr><tr>"
                  "<td width=\"50%\" style=\"background:%3;border:1px solid %4;\"><a href=\"nodepad-ai://summarize\" style=\"color:%5;text-decoration:none;font-weight:600;\">✨ 总结当前文档</a><div style=\"font-size:11px;color:%1;margin-top:2px;\">提炼核心要点与待办清单</div></td>"
                  "<td width=\"50%\" style=\"background:%3;border:1px solid %4;\"><a href=\"nodepad-ai://flowchart\" style=\"color:%5;text-decoration:none;font-weight:600;\">🔀 生成流程图</a><div style=\"font-size:11px;color:%1;margin-top:2px;\">文字一键转 Mermaid 画布</div></td>"
                  "</tr></table>")
                    .arg(muted, textCol, asstBg, asstBorder, linkCol);
    } else {
        auto appendEntry = [&](const DisplayEntry &e, bool live) {
            if (e.kind == QStringLiteral("tool")) {
                html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"5\" style=\"margin:0 0 7px 0;background:%1;border:1px solid %2;\">"
                          "<tr><td style=\"font-size:11px;color:%3;\"><b>🔧 %4</b> · %5</td></tr></table>")
                            .arg(toolBg, toolBorder, toolFg, e.badge.toHtmlEscaped(), e.content.toHtmlEscaped());
                return;
            }
            const bool isUser = (e.kind == QStringLiteral("user"));
            const QString roleLabel = isUser
                ? t("你")
                : (live ? t("AI 正在生成…") : (e.badge.isEmpty() ? t("AI 助手") : t("AI · ") + e.badge.toHtmlEscaped()));
            const QString cardBg = isUser ? userBg : asstBg;
            const QString cardBorder = isUser ? userBorder : asstBorder;
            const QString rCol = isUser ? userRoleCol : asstRoleCol;

            html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" style=\"margin:0 0 9px 0;background:%1;border:1px solid %2;\"><tr><td>")
                        .arg(cardBg, cardBorder);
            html += t("<div style=\"font-size:11px;font-weight:700;color:%1;margin-bottom:4px;\">%2</div>")
                        .arg(rCol, roleLabel);
            if (isUser && !e.badge.isEmpty()) {
                html += t("<div style=\"font-size:10.5px;color:%1;margin-bottom:5px;\">%2</div>")
                            .arg(muted, e.badge.toHtmlEscaped());
            }
            if (!e.reasoning.isEmpty()) {
                html += t("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\" style=\"margin:0 0 6px 0;background:%1;border-left:3px solid %2;\">"
                          "<tr><td style=\"color:%3;font-size:11px;\"><div style=\"font-weight:600;margin-bottom:2px;\">思考过程</div>%4</td></tr></table>")
                            .arg(reasonBg, userBorder, reasonFg, e.reasoning.toHtmlEscaped().replace(u'\n', t("<br/>")));
            }
            if (!e.content.isEmpty()) {
                if (isUser) {
                    html += t("<div>%1</div>").arg(e.content.toHtmlEscaped().replace(u'\n', t("<br/>")));
                } else {
                    html += renderMarkdownToHtml(e.content, dark);
                }
            } else if (live && e.reasoning.isEmpty()) {
                html += t("<div style=\"color:%1;\">正在分析文档并生成回答…</div>").arg(muted);
            }
            html += t("</td></tr></table>");
        };

        for (const auto &e : displayEntries) {
            appendEntry(e, false);
        }
        if (streaming) {
            const AiProfile *prof = cfg.activeProfile();
            appendEntry({QStringLiteral("assistant"), streamingContent, streamingReasoning, prof ? prof->name : QString()}, true);
        }
    }

    html += t("</body></html>");
    chatView->setHtml(html);
    if (auto *sb = chatView->verticalScrollBar()) sb->setValue(sb->maximum());
}

bool AiPanel::eventFilter(QObject *watched, QEvent *event) {
    if (watched == inputEdit && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && (ke->modifiers() & Qt::ControlModifier)) {
            if (!isBusy()) sendBtn->click();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

// ---------------- AiSelectionDialog (Phase 2) ----------------

AiSelectionDialog::AiSelectionDialog(const AiConfig &config,
                                     const AiPromptTemplate &tpl,
                                     const QString &selectedText,
                                     const QString &documentText,
                                     QWidget *parent)
    : QDialog(parent),
      cfg(config),
      promptTpl(tpl),
      originalSelection(selectedText),
      docText(documentText),
      client(new AiClient(this)) {
    setObjectName(t("aiSelectionDialog"));
    setWindowTitle(t("AI 选区处理 — ") + tpl.name);
    resize(820, 540);
    Theme::applyWindowFrame(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(6);
    topRow->addWidget(new QLabel(t("模型")));
    profileCombo = new QComboBox(this);
    int activeIdx = 0;
    for (int i = 0; i < cfg.profiles.size(); ++i) {
        profileCombo->addItem(cfg.profiles[i].name + t(" (") + cfg.profiles[i].model + u')', cfg.profiles[i].id);
        if (cfg.profiles[i].id == cfg.activeProfileId) activeIdx = i;
    }
    if (profileCombo->count() > 0) profileCombo->setCurrentIndex(activeIdx);
    topRow->addWidget(profileCombo);

    extraInputEdit = new QLineEdit(this);
    extraInputEdit->setPlaceholderText(t("补充要求（可选，如：更口语化 / 保留英文术语 / 补出异常分支）"));
    topRow->addWidget(extraInputEdit, 1);

    regenerateBtn = new QPushButton(t("重新生成"), this);
    regenerateBtn->setAutoDefault(false);
    connect(regenerateBtn, &QPushButton::clicked, this, &AiSelectionDialog::startGeneration);
    topRow->addWidget(regenerateBtn);

    stopBtn = new QPushButton(t("停止"), this);
    stopBtn->setObjectName(t("aiStopBtn"));
    stopBtn->setAutoDefault(false);
    stopBtn->hide();
    connect(stopBtn, &QPushButton::clicked, this, [this] {
        client->cancel();
        setBusy(false);
        statusLabel->setText(t("已停止生成，可继续编辑右侧结果或重新生成。"));
    });
    topRow->addWidget(stopBtn);
    layout->addLayout(topRow);

    reasoningLabel = new QLabel(t("思考过程"), this);
    reasoningLabel->setObjectName(t("aiSettingsHint"));
    reasoningLabel->hide();
    layout->addWidget(reasoningLabel);

    reasoningView = new QPlainTextEdit(this);
    reasoningView->setReadOnly(true);
    reasoningView->setMaximumHeight(92);
    reasoningView->hide();
    layout->addWidget(reasoningView);

    auto *compareSplit = new QSplitter(Qt::Horizontal, this);
    compareSplit->setChildrenCollapsible(false);

    auto *leftBox = new QWidget(compareSplit);
    auto *leftLay = new QVBoxLayout(leftBox);
    leftLay->setContentsMargins(0, 0, 4, 0);
    leftLay->setSpacing(4);
    leftLay->addWidget(new QLabel(t("原文选区（只读对照）")));
    originalView = new QPlainTextEdit(leftBox);
    originalView->setObjectName(t("aiOriginalView"));
    originalView->setReadOnly(true);
    originalView->setPlainText(originalSelection);
    leftLay->addWidget(originalView, 1);

    auto *rightBox = new QWidget(compareSplit);
    auto *rightLay = new QVBoxLayout(rightBox);
    rightLay->setContentsMargins(4, 0, 0, 0);
    rightLay->setSpacing(4);
    auto *rightHeader = new QHBoxLayout;
    rightHeader->addWidget(new QLabel(t("AI 生成结果（可微调后再写回，支持单步 Ctrl+Z 撤销）")));
    rightHeader->addStretch(1);
    diffStatsLabel = new QLabel(rightBox);
    diffStatsLabel->setObjectName(t("aiSettingsHint"));
    rightHeader->addWidget(diffStatsLabel);
    rightLay->addLayout(rightHeader);

    resultEdit = new QPlainTextEdit(rightBox);
    resultEdit->setObjectName(t("aiResultEdit"));
    resultEdit->setPlaceholderText(t("等待 AI 生成结果…"));
    connect(resultEdit, &QPlainTextEdit::textChanged, this, &AiSelectionDialog::updateStats);
    rightLay->addWidget(resultEdit, 1);

    compareSplit->setSizes({360, 430});
    layout->addWidget(compareSplit, 1);

    auto *bottomRow = new QHBoxLayout;
    bottomRow->setSpacing(6);
    statusLabel = new QLabel(t("准备就绪"), this);
    statusLabel->setObjectName(t("aiStatusLabel"));
    bottomRow->addWidget(statusLabel, 1);

    copyBtn = new QPushButton(t("复制结果"), this);
    copyBtn->setAutoDefault(false);
    connect(copyBtn, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(resultEdit->toPlainText());
        statusLabel->setText(t("已复制到剪贴板"));
    });
    bottomRow->addWidget(copyBtn);

    insertBelowBtn = new QPushButton(t("插入到下方"), this);
    insertBelowBtn->setObjectName(t("aiSelectionInsertBelow"));
    insertBelowBtn->setAutoDefault(false);
    connect(insertBelowBtn, &QPushButton::clicked, this, [this] {
        action = Action::InsertBelow;
        accept();
    });
    bottomRow->addWidget(insertBelowBtn);

    replaceBtn = new QPushButton(t("替换选区"), this);
    replaceBtn->setObjectName(t("aiSelectionReplace"));
    replaceBtn->setDefault(true);
    connect(replaceBtn, &QPushButton::clicked, this, [this] {
        action = Action::ReplaceSelection;
        accept();
    });
    bottomRow->addWidget(replaceBtn);

    auto *cancelBtn = new QPushButton(t("取消"), this);
    cancelBtn->setAutoDefault(false);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(cancelBtn);
    layout->addLayout(bottomRow);

    connect(client, &AiClient::chunkReceived, this, [this](const QString &contentDelta, const QString &reasoningDelta) {
        if (!reasoningDelta.isEmpty()) {
            reasoningLabel->show();
            reasoningView->show();
            reasoningView->moveCursor(QTextCursor::End);
            reasoningView->insertPlainText(reasoningDelta);
        }
        if (!contentDelta.isEmpty()) {
            resultEdit->moveCursor(QTextCursor::End);
            resultEdit->insertPlainText(contentDelta);
        }
    });
    connect(client, &AiClient::chatFinished, this, [this](const QString &, const QString &, const AiUsage &usage) {
        setBusy(false);
        updateStats();
        if (usage.totalTokens > 0) {
            statusLabel->setText(t("生成完成 · Tokens %1").arg(usage.totalTokens));
        } else {
            statusLabel->setText(t("生成完成，确认后可一键替换或插入"));
        }
    });
    connect(client, &AiClient::chatFailed, this, [this](const QString &err) {
        setBusy(false);
        statusLabel->setText(err.section(u'\n', 0, 0));
        statusLabel->setToolTip(err);
    });

    updateStats();
    QTimer::singleShot(0, this, &AiSelectionDialog::startGeneration);
}

AiSelectionDialog::~AiSelectionDialog() {
    if (client) client->cancel();
}

QString AiSelectionDialog::generatedText() const {
    return resultEdit->toPlainText();
}

void AiSelectionDialog::startGeneration() {
    const QString chosenId = profileCombo->currentData().toString();
    AiProfile profile;
    bool found = false;
    for (const auto &p : cfg.profiles) {
        if (p.id == chosenId) {
            profile = p;
            found = true;
            break;
        }
    }
    if (!found && cfg.activeProfile()) {
        profile = *cfg.activeProfile();
        found = true;
    }
    if (!found || profile.baseUrl.trimmed().isEmpty() || profile.model.trimmed().isEmpty()) {
        statusLabel->setText(t("未配置有效的 AI 模型，请先在 AI 设置中填写。"));
        return;
    }

    resultEdit->clear();
    reasoningView->clear();
    reasoningLabel->hide();
    reasoningView->hide();

    const QString userPrompt = Ai::renderPromptTemplate(
        promptTpl.userPromptTemplate,
        originalSelection,
        docText.left(cfg.maxContextChars),
        extraInputEdit->text());

    AiRequest req;
    req.profile = profile;
    req.temperature = profile.temperature;
    req.maxTokens = profile.maxTokens;
    req.systemPrompt = promptTpl.systemPrompt.isEmpty() ? cfg.systemPrompt : promptTpl.systemPrompt;
    req.messages.append(AiMessage{QStringLiteral("user"), userPrompt, {}, {}, {}, {}});
    req.stream = true;

    setBusy(true);
    statusLabel->setText(t("正在调用 %1 生成…").arg(profile.model));
    client->sendChat(req, cfg.proxy);
}

void AiSelectionDialog::setBusy(bool busy) {
    regenerateBtn->setEnabled(!busy);
    stopBtn->setVisible(busy);
    profileCombo->setEnabled(!busy);
    const bool canApply = !busy && !resultEdit->toPlainText().trimmed().isEmpty();
    replaceBtn->setEnabled(canApply);
    insertBelowBtn->setEnabled(canApply);
    copyBtn->setEnabled(canApply);
}

void AiSelectionDialog::updateStats() {
    const int origLen = int(originalSelection.size());
    const int resLen = int(resultEdit->toPlainText().size());
    diffStatsLabel->setText(t("原文 %1 字 → 结果 %2 字").arg(origLen).arg(resLen));
    const bool busy = client && client->isBusy();
    const bool canApply = !busy && !resultEdit->toPlainText().trimmed().isEmpty();
    replaceBtn->setEnabled(canApply);
    insertBelowBtn->setEnabled(canApply);
    copyBtn->setEnabled(canApply);
}
