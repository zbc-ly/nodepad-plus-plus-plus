#include "window.h"
#include "ai_config.h"
#include "ai_panel.h"
#include "ai_settings.h"
#include "theme.h"
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonObject>

namespace {

QString t(const char *s) { return QString::fromUtf8(s); }

bool isHiddenSegment(const QString &relPath) {
    const QStringList parts = QDir::fromNativeSeparators(relPath).split(u'/', Qt::SkipEmptyParts);
    for (const auto &p : parts) {
        if (p.startsWith(u'.')) return true;
    }
    return false;
}

bool isReadableNoteFile(const QString &path) {
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == t("md") || ext == t("txt") || ext == t("sql") || ext == t("json") || ext == t("yaml") || ext == t("yml");
}

QVector<AiToolDef> workspaceToolDefinitions() {
    auto prop = [](const QString &type, const QString &desc) {
        return QJsonObject{
            {QStringLiteral("type"), type},
            {QStringLiteral("description"), desc}
        };
    };

    return {
        {
            QStringLiteral("extract_current_doc_by_date"),
            t("按起止日期精确提取当前打开文档（尤其是大工作日志 TXT/MD）中匹配日期分段的内容。"),
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("object")},
                {QStringLiteral("properties"), QJsonObject{
                    {QStringLiteral("start_date"), prop(QStringLiteral("string"), t("起始日期，格式 YYYY-MM-DD"))},
                    {QStringLiteral("end_date"), prop(QStringLiteral("string"), t("结束日期，格式 YYYY-MM-DD"))}
                }},
                {QStringLiteral("required"), QJsonArray{QStringLiteral("start_date"), QStringLiteral("end_date")}}
            }
        },
        {
            QStringLiteral("read_current_document_lines"),
            t("按 1-based 行号区间读取当前打开文档的精确内容（单次最多 300 行）。"),
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("object")},
                {QStringLiteral("properties"), QJsonObject{
                    {QStringLiteral("start_line"), prop(QStringLiteral("integer"), t("起始行号（从 1 开始）"))},
                    {QStringLiteral("line_count"), prop(QStringLiteral("integer"), t("读取行数，默认 120，最大 300"))}
                }},
                {QStringLiteral("required"), QJsonArray{QStringLiteral("start_line")}}
            }
        },
        {
            QStringLiteral("list_workspace_files"),
            t("列出当前笔记工作区内的 .md / .txt 文件列表，可按子目录或关键字筛选。"),
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("object")},
                {QStringLiteral("properties"), QJsonObject{
                    {QStringLiteral("keyword"), prop(QStringLiteral("string"), t("可选的文件名或路径筛选关键字"))}
                }}
            }
        },
        {
            QStringLiteral("search_workspace"),
            t("在当前工作区所有笔记文件中全文搜索关键词，返回匹配文件名、行号及上下文片段。"),
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("object")},
                {QStringLiteral("properties"), QJsonObject{
                    {QStringLiteral("query"), prop(QStringLiteral("string"), t("要搜索的关键词"))},
                    {QStringLiteral("limit"), prop(QStringLiteral("integer"), t("最多返回条数，默认 12，最大 30"))}
                }},
                {QStringLiteral("required"), QJsonArray{QStringLiteral("query")}}
            }
        },
        {
            QStringLiteral("read_workspace_file"),
            t("只读方式读取当前工作区内指定相对路径的笔记文件（支持按行号分段读取）。"),
            QJsonObject{
                {QStringLiteral("type"), QStringLiteral("object")},
                {QStringLiteral("properties"), QJsonObject{
                    {QStringLiteral("relative_path"), prop(QStringLiteral("string"), t("相对于工作区根目录的文件路径，例如 1-资料/docker命令.txt"))},
                    {QStringLiteral("start_line"), prop(QStringLiteral("integer"), t("起始行号（从 1 开始，默认 1）"))},
                    {QStringLiteral("line_count"), prop(QStringLiteral("integer"), t("读取行数，默认 150，最大 300"))}
                }},
                {QStringLiteral("required"), QJsonArray{QStringLiteral("relative_path")}}
            }
        }
    };
}

QString sliceTextLines(const QString &text, int startLine, int lineCount, int *actualStart, int *actualEnd, int *totalLines) {
    const QStringList lines = text.split(u'\n');
    const int total = int(lines.size());
    if (totalLines) *totalLines = total;
    if (total == 0) {
        if (actualStart) *actualStart = 0;
        if (actualEnd) *actualEnd = 0;
        return {};
    }
    const int s = qBound(1, startLine, total);
    const int count = qBound(1, lineCount, 300);
    const int e = qMin(total, s + count - 1);
    if (actualStart) *actualStart = s;
    if (actualEnd) *actualEnd = e;
    QStringList out;
    out.reserve(e - s + 1);
    for (int i = s; i <= e; ++i) {
        out.append(QStringLiteral("%1: %2").arg(i).arg(lines[i - 1]));
    }
    return out.join(u'\n');
}

} // namespace

void MainWindow::setupAiPanel() {
    if (aiConfigDir.isEmpty()) {
        aiConfigDir = QCoreApplication::applicationDirPath();
    }
    QString warning;
    aiConfig = AiConfigStore::load(aiConfigDir, &warning);

    aiSidebar = new AiPanel(this);
    aiSidebar->setConfig(aiConfig);
    aiSidebar->setContextProvider([this]() -> AiEditorContext {
        AiEditorContext ctx;
        ctx.workspaceRoot = root;
        auto *n = current();
        if (!n) return ctx;
        ctx.fileName = QFileInfo(n->path).fileName();
        ctx.relativePath = root.isEmpty() ? ctx.fileName : QDir(root).relativeFilePath(n->path);
        const QTextCursor cur = n->rich ? n->rich->textCursor() : n->plain->textCursor();
        ctx.cursorLine = cur.blockNumber() + 1;
        ctx.totalLines = n->document()->blockCount();
        ctx.totalChars = qMax(0, n->document()->characterCount() - 1);
        ctx.largeDocument = (ctx.totalChars > aiConfig.maxContextChars);
        if (cur.hasSelection()) {
            ctx.selection = cur.selectedText().replace(QChar::ParagraphSeparator, u'\n');
            ctx.selection.remove(QChar::ObjectReplacementCharacter).remove(QChar(0xfdd0)).remove(QChar(0xfdd1));
        }
        ctx.loadDocumentText = [this]() -> QString {
            auto *active = current();
            if (!active) return {};
            if (active->rich) return active->rich->markdown();
            if (active->plain) return active->plain->toPlainText();
            return {};
        };
        return ctx;
    });

    aiSidebar->setToolBackend(workspaceToolDefinitions(), [this](const QString &name, const QJsonObject &args) -> AiToolExecutionResult {
        AiToolExecutionResult res;

        if (name == QStringLiteral("extract_current_doc_by_date")) {
            auto *n = current();
            if (!n) {
                res.summary = t("当前无打开文档");
                res.output = t("错误：当前没有打开的文档。");
                return res;
            }
            const QDate start = QDate::fromString(args.value(QStringLiteral("start_date")).toString().trimmed(), QStringLiteral("yyyy-MM-dd"));
            const QDate end = QDate::fromString(args.value(QStringLiteral("end_date")).toString().trimmed(), QStringLiteral("yyyy-MM-dd"));
            if (!start.isValid() || !end.isValid()) {
                res.summary = t("日期参数无效");
                res.output = t("错误：请提供有效的 YYYY-MM-DD 日期格式。");
                return res;
            }
            const QString text = n->rich ? n->rich->markdown() : n->plain->toPlainText();
            int count = 0;
            const QString extracted = Ai::extractDateRangeFromText(text, start, end, aiConfig.maxContextChars, &count);
            if (count == 0 || extracted.isEmpty()) {
                res.summary = t("未找到 %1 ~ %2 的日期分段").arg(start.toString(QStringLiteral("yyyy-MM-dd")), end.toString(QStringLiteral("yyyy-MM-dd")));
                res.output = res.summary + t("。可尝试用 read_current_document_lines 查看文档末尾行。");
                return res;
            }
            res.summary = t("已提取 %1 ~ %2（%3 个日期分段，%4 字）")
                              .arg(start.toString(QStringLiteral("yyyy-MM-dd")), end.toString(QStringLiteral("yyyy-MM-dd")))
                              .arg(count)
                              .arg(extracted.size());
            res.output = extracted;
            return res;
        }

        if (name == QStringLiteral("read_current_document_lines")) {
            auto *n = current();
            if (!n) {
                res.summary = t("当前无打开文档");
                res.output = t("错误：当前没有打开的文档。");
                return res;
            }
            const int startLine = args.value(QStringLiteral("start_line")).toInt(1);
            const int lineCount = args.value(QStringLiteral("line_count")).toInt(120);
            const QString text = n->rich ? n->rich->markdown() : n->plain->toPlainText();
            int s = 0, e = 0, total = 0;
            const QString sliced = sliceTextLines(text, startLine, lineCount, &s, &e, &total);
            res.summary = t("已读取当前文档第 %1~%2 行（共 %3 行）").arg(s).arg(e).arg(total);
            res.output = t("文件：%1（共 %2 行，展示第 %3~%4 行）\n%5")
                             .arg(QFileInfo(n->path).fileName())
                             .arg(total)
                             .arg(s)
                             .arg(e)
                             .arg(sliced);
            return res;
        }

        if (root.isEmpty()) {
            res.summary = t("未打开工作区");
            res.output = t("错误：当前未打开任何笔记工作区。");
            return res;
        }

        if (name == QStringLiteral("list_workspace_files")) {
            const QString keyword = args.value(QStringLiteral("keyword")).toString().trimmed();
            QStringList filesFound;
            QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString fullPath = it.next();
                const QString rel = QDir(root).relativeFilePath(fullPath);
                if (isHiddenSegment(rel) || !isReadableNoteFile(fullPath)) continue;
                if (!keyword.isEmpty() && !rel.contains(keyword, Qt::CaseInsensitive)) continue;
                filesFound.append(rel);
                if (filesFound.size() >= 120) break;
            }
            filesFound.sort(Qt::CaseInsensitive);
            res.summary = t("列出工作区文件（共 %1 个）").arg(filesFound.size());
            res.output = filesFound.isEmpty() ? t("工作区中没有匹配的文件。") : filesFound.join(u'\n');
            return res;
        }

        if (name == QStringLiteral("search_workspace")) {
            const QString query = args.value(QStringLiteral("query")).toString().trimmed();
            const int limit = qBound(1, args.value(QStringLiteral("limit")).toInt(12), 30);
            if (query.isEmpty()) {
                res.summary = t("搜索关键词为空");
                res.output = t("错误：query 参数不能为空。");
                return res;
            }
            QStringList hits;
            QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext() && hits.size() < limit) {
                const QString fullPath = it.next();
                const QString rel = QDir(root).relativeFilePath(fullPath);
                if (isHiddenSegment(rel) || !isReadableNoteFile(fullPath)) continue;
                QFile f(fullPath);
                if (f.size() <= 0 || f.size() > 15 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) continue;
                const QString content = QString::fromUtf8(f.readAll());
                const QStringList lines = content.split(u'\n');
                int fileHits = 0;
                for (int idx = 0; idx < lines.size() && hits.size() < limit && fileHits < 3; ++idx) {
                    if (lines[idx].contains(query, Qt::CaseInsensitive)) {
                        const int ctxStart = qMax(0, idx - 1);
                        const int ctxEnd = qMin(int(lines.size()) - 1, idx + 2);
                        QStringList snippet;
                        for (int k = ctxStart; k <= ctxEnd; ++k) {
                            snippet.append(QStringLiteral("  L%1: %2").arg(k + 1).arg(lines[k].left(180)));
                        }
                        hits.append(QStringLiteral("[%1 : 第 %2 行]\n%3").arg(rel).arg(idx + 1).arg(snippet.join(u'\n')));
                        ++fileHits;
                    }
                }
            }
            res.summary = t("搜索工作区“%1”（命中 %2 处）").arg(query).arg(hits.size());
            res.output = hits.isEmpty()
                ? t("在工作区所有笔记中未找到包含“%1”的内容。").arg(query)
                : hits.join(t("\n\n"));
            return res;
        }

        if (name == QStringLiteral("read_workspace_file")) {
            const QString rel = args.value(QStringLiteral("relative_path")).toString().trimmed();
            const int startLine = args.value(QStringLiteral("start_line")).toInt(1);
            const int lineCount = args.value(QStringLiteral("line_count")).toInt(150);
            if (rel.isEmpty() || isHiddenSegment(rel)) {
                res.summary = t("拒绝读取受保护路径");
                res.output = t("错误：文件路径无效或指向受保护目录。");
                return res;
            }
            const QString fullPath = QDir(root).filePath(rel);
            if (!Storage::withinWorkspace(root, fullPath) || !QFileInfo(fullPath).isFile()) {
                res.summary = t("文件不存在：%1").arg(rel);
                res.output = t("错误：工作区内未找到文件 %1，请先调用 list_workspace_files 确认准确路径。").arg(rel);
                return res;
            }
            QFile f(fullPath);
            if (f.size() > 20 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
                res.summary = t("无法读取文件：%1").arg(rel);
                res.output = t("错误：文件过大或无法读取。");
                return res;
            }
            const QString content = QString::fromUtf8(f.readAll());
            int s = 0, e = 0, total = 0;
            const QString sliced = sliceTextLines(content, startLine, lineCount, &s, &e, &total);
            res.summary = t("已读取 %1（第 %2~%3 / 共 %4 行）").arg(rel).arg(s).arg(e).arg(total);
            res.output = t("文件：%1（共 %2 行，展示第 %3~%4 行）\n%5").arg(rel).arg(total).arg(s).arg(e).arg(sliced);
            return res;
        }

        res.summary = t("未知工具：%1").arg(name);
        res.output = t("错误：不支持的工具名称。");
        return res;
    });

    connect(aiSidebar, &AiPanel::insertTextRequested, this, [this](const QString &text) {
        insertAiTextAtCursor(text, false);
    });
    connect(aiSidebar, &AiPanel::replaceSelectionRequested, this, [this](const QString &text) {
        insertAiTextAtCursor(text, true);
    });
    connect(aiSidebar, &AiPanel::createNoteRequested, this, &MainWindow::createTempNoteWithAiText);
    connect(aiSidebar, &AiPanel::generateFlowchartRequested, this, [this] { aiGenerateFlowchart(); });
    connect(aiSidebar, &AiPanel::openSettingsRequested, this, &MainWindow::openAiSettings);
    connect(aiSidebar, &AiPanel::closeRequested, this, [this] {
        if (aiAction) aiAction->setChecked(false);
    });
    connect(aiSidebar, &AiPanel::activeProfileChanged, this, [this](const QString &profileId) {
        aiConfig.activeProfileId = profileId;
        AiConfigStore::save(aiConfigDir, aiConfig);
    });

    aiSidebar->hide();
    if (!warning.isEmpty() && state) {
        state->setText(warning);
    }
}

void MainWindow::setAiConfigDirectory(const QString &dir) {
    aiConfigDir = dir;
    QString warning;
    aiConfig = AiConfigStore::load(aiConfigDir, &warning);
    if (aiSidebar) aiSidebar->setConfig(aiConfig);
    rebuildBubbleAiMenu();
}

void MainWindow::openAiSettings(int initialTab) {
    AiSettingsDialog dialog(aiConfig, initialTab, this);
    if (dialog.exec() != QDialog::Accepted) return;
    aiConfig = dialog.resultConfig();
    QString err;
    if (!AiConfigStore::save(aiConfigDir, aiConfig, &err)) {
        report(t("AI 配置保存失败：") + err);
    } else if (state) {
        state->setText(t("AI 模型与 Prompt 设置已保存"));
    }
    if (aiSidebar) aiSidebar->setConfig(aiConfig);
    rebuildBubbleAiMenu();
}

void MainWindow::rebuildBubbleAiMenu() {
    if (!bubbleAiMenu) return;
    bubbleAiMenu->clear();
    for (const auto &tpl : aiConfig.prompts) {
        if (tpl.category == QStringLiteral("selection") || tpl.category == QStringLiteral("both")) {
            auto *act = bubbleAiMenu->addAction(Theme::icon(t("ai")), tpl.name);
            connect(act, &QAction::triggered, this, [this, tpl] {
                if (selectionBubble) selectionBubble->hide();
                runAiOnSelection(tpl);
            });
        }
    }
    bubbleAiMenu->addSeparator();
    auto *flowAct = bubbleAiMenu->addAction(Theme::icon(t("flow")), t("生成流程图并打开预览"));
    connect(flowAct, &QAction::triggered, this, [this] {
        if (selectionBubble) selectionBubble->hide();
        aiGenerateFlowchart();
    });
    auto *customAct = bubbleAiMenu->addAction(Theme::icon(t("edit")), t("自定义 AI 指令…"));
    connect(customAct, &QAction::triggered, this, [this] {
        if (selectionBubble) selectionBubble->hide();
        runCustomAiOnSelection();
    });
    bubbleAiMenu->addSeparator();
    auto *manageAct = bubbleAiMenu->addAction(Theme::icon(t("settings")), t("管理 Prompt 模板…"));
    connect(manageAct, &QAction::triggered, this, [this] {
        if (selectionBubble) selectionBubble->hide();
        openAiSettings(1);
    });
}

void MainWindow::runAiOnSelection(const AiPromptTemplate &tpl) {
    auto *n = current();
    if (!n) {
        report(t("请先打开一篇笔记并选中需要处理的文本。"));
        return;
    }
    const QTextCursor cur = n->rich ? n->rich->textCursor() : n->plain->textCursor();
    if (!cur.hasSelection()) {
        state->setText(t("请先选中需要让 AI 处理的文本"));
        return;
    }
    QString selected = cur.selectedText().replace(QChar::ParagraphSeparator, u'\n');
    selected.remove(QChar::ObjectReplacementCharacter).remove(QChar(0xfdd0)).remove(QChar(0xfdd1));
    if (selected.trimmed().isEmpty()) {
        state->setText(t("当前选区不包含可处理的文本"));
        return;
    }

    const AiProfile *prof = aiConfig.activeProfile();
    if (!prof || prof->baseUrl.trimmed().isEmpty() || prof->model.trimmed().isEmpty()) {
        openAiSettings(0);
        return;
    }

    QString docText;
    if (n->document()->characterCount() <= aiConfig.maxContextChars) {
        docText = n->rich ? n->rich->markdown() : n->plain->toPlainText();
    }

    AiSelectionDialog dialog(aiConfig, tpl, selected, docText, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString result = dialog.generatedText();
    if (result.trimmed().isEmpty()) return;

    if (dialog.chosenAction() == AiSelectionDialog::Action::ReplaceSelection) {
        insertAiTextAtCursor(result, true);
    } else if (dialog.chosenAction() == AiSelectionDialog::Action::InsertBelow) {
        auto *active = current();
        if (!active) return;
        QTextCursor edit = active->rich ? active->rich->textCursor() : active->plain->textCursor();
        edit.beginEditBlock();
        edit.setPosition(edit.selectionEnd());
        edit.insertText(t("\n\n") + result);
        edit.endEditBlock();
        if (active->rich) {
            active->rich->setTextCursor(edit);
            active->rich->ensureCursorVisible();
            active->rich->setFocus();
        } else {
            active->plain->setTextCursor(edit);
            active->plain->ensureCursorVisible();
            active->plain->setFocus();
        }
        state->setText(t("已将 AI 结果插入到选区下方（Ctrl+Z 可一步撤销）"));
    }
}

void MainWindow::runCustomAiOnSelection() {
    auto *n = current();
    if (!n) return;
    const QTextCursor cur = n->rich ? n->rich->textCursor() : n->plain->textCursor();
    if (!cur.hasSelection()) {
        state->setText(t("请先选中需要处理的文本"));
        return;
    }
    bool ok = false;
    const QString instruction = QInputDialog::getText(
        this,
        t("自定义 AI 指令"),
        t("请输入对选中文本的处理要求："),
        QLineEdit::Normal,
        QString(),
        &ok).trimmed();
    if (!ok || instruction.isEmpty()) return;

    AiPromptTemplate customTpl;
    customTpl.id = QStringLiteral("custom_adhoc");
    customTpl.name = instruction.left(18);
    customTpl.category = QStringLiteral("selection");
    customTpl.systemPrompt = aiConfig.systemPrompt;
    customTpl.userPromptTemplate = instruction + t("\n\n原文：\n{{selection}}{{input}}");
    runAiOnSelection(customTpl);
}

void MainWindow::insertAiTextAtCursor(const QString &text, bool replaceSelection) {
    if (text.isEmpty()) return;
    auto *n = current();
    if (!n) {
        createTempNoteWithAiText(text);
        return;
    }
    QTextCursor cur = n->rich ? n->rich->textCursor() : n->plain->textCursor();
    cur.beginEditBlock();
    if (!replaceSelection && cur.hasSelection()) {
        cur.setPosition(cur.selectionEnd());
    }
    cur.insertText(text);
    cur.endEditBlock();
    if (n->rich) {
        n->rich->setTextCursor(cur);
        n->rich->ensureCursorVisible();
        n->rich->setFocus();
    } else {
        n->plain->setTextCursor(cur);
        n->plain->ensureCursorVisible();
        n->plain->setFocus();
    }
    state->setText(replaceSelection
                       ? t("已替换选中内容（Ctrl+Z 可一步撤销）")
                       : t("已插入 AI 回复到光标处（Ctrl+Z 可一步撤销）"));
}

void MainWindow::createTempNoteWithAiText(const QString &text) {
    if (text.isEmpty()) return;
    newNote(false, true);
    auto *n = current();
    if (!n) return;
    if (n->rich) {
        n->rich->loadMarkdown(text, n->path);
        n->rich->document()->setModified(true);
        n->rich->setFocus();
    } else if (n->plain) {
        n->plain->setPlainText(text);
        n->plain->document()->setModified(true);
        n->plain->setFocus();
    }
    updateTab(n);
    state->setText(t("已用 AI 回复新建临时 Markdown 笔记"));
}
