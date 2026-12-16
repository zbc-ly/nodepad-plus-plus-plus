#pragma once
#include <QtCore>

enum class AiProtocol {
    OpenAiCompatible = 0,
    Anthropic = 1
};

enum class AiProxyMode {
    System = 0,
    None = 1,
    Custom = 2
};

struct AiVendorPreset {
    QString id;
    QString name;
    AiProtocol protocol = AiProtocol::OpenAiCompatible;
    QString baseUrl;
    QString defaultModel;
    QStringList suggestedModels;
    bool needsApiKey = true;
    QString notes;
};

struct AiProfile {
    QString id;
    QString name;
    QString presetId;
    AiProtocol protocol = AiProtocol::OpenAiCompatible;
    QString baseUrl;
    QString apiKey;
    QString model;
    double temperature = 0.7;
    int maxTokens = 8192;
};

struct AiPromptTemplate {
    QString id;
    QString name;
    // "selection", "chat", or "both"
    QString category = QStringLiteral("both");
    QString systemPrompt;
    QString userPromptTemplate;
    bool builtin = false;
};

struct AiProxyConfig {
    AiProxyMode mode = AiProxyMode::System;
    // "http" or "socks5"
    QString type = QStringLiteral("http");
    QString host;
    int port = 7890;
    QString username;
    QString password;
};

struct AiConfig {
    QString activeProfileId;
    QVector<AiProfile> profiles;
    AiProxyConfig proxy;
    QVector<AiPromptTemplate> prompts;
    QString systemPrompt;
    int maxContextChars = 48000;

    const AiProfile *activeProfile() const {
        for (const auto &p : profiles) {
            if (p.id == activeProfileId) return &p;
        }
        return profiles.isEmpty() ? nullptr : &profiles.first();
    }

    AiProfile *activeProfileMutable() {
        for (auto &p : profiles) {
            if (p.id == activeProfileId) return &p;
        }
        return profiles.isEmpty() ? nullptr : &profiles.first();
    }
};

struct AiToolCall {
    QString id;
    QString name;
    QString arguments;
};

struct AiToolDef {
    QString name;
    QString description;
    QJsonObject parameters;
};

struct AiMessage {
    // "system", "user", "assistant", or "tool"
    QString role;
    QString content;
    QString reasoning;
    QString toolCallId;
    QString toolName;
    QVector<AiToolCall> toolCalls;
};

struct AiUsage {
    int promptTokens = 0;
    int completionTokens = 0;
    int totalTokens = 0;
};

struct AiRequest {
    AiProfile profile;
    QVector<AiMessage> messages;
    QString systemPrompt;
    QVector<AiToolDef> tools;
    double temperature = 0.7;
    int maxTokens = 8192;
    bool stream = true;
    int timeoutMs = 120000;
};

struct AiDateSection {
    QDate date;
    QString header;
    int startLine = 1; // 1-based inclusive
    int endLine = 1;   // 1-based inclusive
    int startOffset = 0;
    int endOffset = 0;
};

struct AiSmartContext {
    QString content;
    QString summary;
    bool truncated = false;
};

namespace Ai {

inline QString protocolId(AiProtocol protocol) {
    return protocol == AiProtocol::Anthropic
        ? QStringLiteral("anthropic")
        : QStringLiteral("openai_compatible");
}

inline AiProtocol protocolFromId(const QString &id) {
    if (id.compare(QStringLiteral("anthropic"), Qt::CaseInsensitive) == 0) {
        return AiProtocol::Anthropic;
    }
    return AiProtocol::OpenAiCompatible;
}

inline QString proxyModeId(AiProxyMode mode) {
    switch (mode) {
    case AiProxyMode::None: return QStringLiteral("none");
    case AiProxyMode::Custom: return QStringLiteral("custom");
    case AiProxyMode::System:
    default: return QStringLiteral("system");
    }
}

inline AiProxyMode proxyModeFromId(const QString &id) {
    if (id.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) return AiProxyMode::None;
    if (id.compare(QStringLiteral("custom"), Qt::CaseInsensitive) == 0) return AiProxyMode::Custom;
    return AiProxyMode::System;
}

inline QVector<AiVendorPreset> builtInPresets() {
    return {
        {
            QStringLiteral("deepseek"),
            QStringLiteral("DeepSeek"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://api.deepseek.com/v1"),
            QStringLiteral("deepseek-chat"),
            {QStringLiteral("deepseek-chat"), QStringLiteral("deepseek-reasoner")},
            true,
            QStringLiteral("官方 API，deepseek-reasoner 支持思考过程展示")
        },
        {
            QStringLiteral("openai"),
            QStringLiteral("OpenAI"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://api.openai.com/v1"),
            QStringLiteral("gpt-4o-mini"),
            {QStringLiteral("gpt-4o-mini"), QStringLiteral("gpt-4o"), QStringLiteral("gpt-4.1"), QStringLiteral("gpt-4.1-mini"), QStringLiteral("o3-mini")},
            true,
            QStringLiteral("OpenAI 官方或兼容中转接口")
        },
        {
            QStringLiteral("anthropic"),
            QStringLiteral("Claude (Anthropic 原生)"),
            AiProtocol::Anthropic,
            QStringLiteral("https://api.anthropic.com/v1"),
            QStringLiteral("claude-sonnet-4-20250514"),
            {QStringLiteral("claude-sonnet-4-20250514"), QStringLiteral("claude-3-7-sonnet-latest"), QStringLiteral("claude-3-5-haiku-latest")},
            true,
            QStringLiteral("Anthropic Messages API 原生协议")
        },
        {
            QStringLiteral("qwen"),
            QStringLiteral("通义千问 (阿里云百炼)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://dashscope.aliyuncs.com/compatible-mode/v1"),
            QStringLiteral("qwen-plus"),
            {QStringLiteral("qwen-plus"), QStringLiteral("qwen-max"), QStringLiteral("qwen-turbo"), QStringLiteral("qwq-plus"), QStringLiteral("qwen-coder-plus")},
            true,
            QStringLiteral("阿里云 DashScope OpenAI 兼容端点")
        },
        {
            QStringLiteral("zhipu"),
            QStringLiteral("智谱 GLM"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://open.bigmodel.cn/api/paas/v4"),
            QStringLiteral("glm-4-plus"),
            {QStringLiteral("glm-4-plus"), QStringLiteral("glm-4-air"), QStringLiteral("glm-4-flash"), QStringLiteral("glm-z1-air")},
            true,
            QStringLiteral("智谱开放平台 API")
        },
        {
            QStringLiteral("moonshot"),
            QStringLiteral("Kimi (Moonshot)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://api.moonshot.cn/v1"),
            QStringLiteral("moonshot-v1-32k"),
            {QStringLiteral("moonshot-v1-8k"), QStringLiteral("moonshot-v1-32k"), QStringLiteral("moonshot-v1-128k")},
            true,
            QStringLiteral("Moonshot AI 官方接口")
        },
        {
            QStringLiteral("doubao"),
            QStringLiteral("豆包 (火山方舟)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://ark.cn-beijing.volces.com/api/v3"),
            QStringLiteral("doubao-1-5-pro-32k-250115"),
            {QStringLiteral("doubao-1-5-pro-32k-250115"), QStringLiteral("doubao-1-5-thinking-pro-250415")},
            true,
            QStringLiteral("火山方舟模型 ID 或推理接入点 ID (ep-...)")
        },
        {
            QStringLiteral("siliconflow"),
            QStringLiteral("硅基流动 (SiliconFlow)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://api.siliconflow.cn/v1"),
            QStringLiteral("deepseek-ai/DeepSeek-V3"),
            {QStringLiteral("deepseek-ai/DeepSeek-V3"), QStringLiteral("deepseek-ai/DeepSeek-R1"), QStringLiteral("Qwen/Qwen2.5-72B-Instruct")},
            true,
            QStringLiteral("国内聚合推理平台")
        },
        {
            QStringLiteral("gemini_compat"),
            QStringLiteral("Google Gemini (OpenAI 兼容)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://generativelanguage.googleapis.com/v1beta/openai"),
            QStringLiteral("gemini-2.5-flash"),
            {QStringLiteral("gemini-2.5-flash"), QStringLiteral("gemini-2.5-pro"), QStringLiteral("gemini-2.0-flash")},
            true,
            QStringLiteral("Google AI Studio 官方 OpenAI 兼容接口")
        },
        {
            QStringLiteral("openrouter"),
            QStringLiteral("OpenRouter"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://openrouter.ai/api/v1"),
            QStringLiteral("anthropic/claude-sonnet-4"),
            {QStringLiteral("anthropic/claude-sonnet-4"), QStringLiteral("openai/gpt-4o-mini"), QStringLiteral("google/gemini-2.5-pro"), QStringLiteral("deepseek/deepseek-chat")},
            true,
            QStringLiteral("统一聚合多家海外模型")
        },
        {
            QStringLiteral("ollama"),
            QStringLiteral("Ollama (本地模型)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("http://127.0.0.1:11434/v1"),
            QStringLiteral("qwen2.5:7b"),
            {QStringLiteral("qwen2.5:7b"), QStringLiteral("deepseek-r1:8b"), QStringLiteral("llama3.1:8b")},
            false,
            QStringLiteral("纯本地离线推理，无需 API Key")
        },
        {
            QStringLiteral("lmstudio"),
            QStringLiteral("LM Studio (本地模型)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("http://127.0.0.1:1234/v1"),
            QStringLiteral("local-model"),
            {QStringLiteral("local-model")},
            false,
            QStringLiteral("本地 LM Studio Local Server，无需 API Key")
        },
        {
            QStringLiteral("custom_openai"),
            QStringLiteral("自定义 (OpenAI 兼容 / OneAPI)"),
            AiProtocol::OpenAiCompatible,
            QStringLiteral("https://api.example.com/v1"),
            QStringLiteral("gpt-4o-mini"),
            {},
            true,
            QStringLiteral("支持 OneAPI / NewAPI / 企业私有网关")
        },
        {
            QStringLiteral("custom_anthropic"),
            QStringLiteral("自定义 (Anthropic 兼容)"),
            AiProtocol::Anthropic,
            QStringLiteral("https://api.anthropic.com/v1"),
            QStringLiteral("claude-sonnet-4-20250514"),
            {},
            true,
            QStringLiteral("支持自定义 Anthropic Messages 代理地址")
        }
    };
}

inline QVector<AiPromptTemplate> builtInPromptTemplates() {
    return {
        {
            QStringLiteral("tpl_monthly_report"),
            QStringLiteral("本月月报"),
            QStringLiteral("chat"),
            QStringLiteral("你是研发项目管理助手。请直接基于提供的本月工作记录整理一份可直接汇报的 Markdown 月报，包含：本月核心成果（按模块/项目归类，必要时用表格汇总）、关键问题与解决记录、风险与待推进事项（使用 > [!WARNING] 提醒框）、下月待办计划（- [ ] 待办清单）。不要输出空白模板或客套话，严格基于实际记录归纳。"),
            QStringLiteral("请根据当前文档中的本月工作记录，整理一份结构清晰、可直接提交的本月月报。{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_weekly_report"),
            QStringLiteral("本周周报"),
            QStringLiteral("chat"),
            QStringLiteral("你是研发项目管理助手。请直接基于提供的本周工作记录整理一份适合向上汇报的 Markdown 周报，包含：本周进展（表格或分点）、问题与风险（使用 > [!WARNING] 提醒框）、下周计划（- [ ] 待办清单）。严格基于实际记录归纳，不编造未出现的内容。"),
            QStringLiteral("请根据当前文档中的本周工作记录整理一份清晰专业的本周周报。{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_polish"),
            QStringLiteral("润色改写"),
            QStringLiteral("both"),
            QStringLiteral("你是专业的技术文档与办公写作编辑。保持原意与关键数据不变，使表达更清晰、精炼、专业。直接输出改写后的正文，不要添加多余开场白。"),
            QStringLiteral("请润色以下内容：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_concise"),
            QStringLiteral("精简提炼"),
            QStringLiteral("both"),
            QStringLiteral("你擅长提炼核心要点。请去除冗余表述，输出重点突出、结构清晰的精简版本，直接输出正文。"),
            QStringLiteral("请精简并提炼以下内容的要点：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_expand"),
            QStringLiteral("扩写补充"),
            QStringLiteral("selection"),
            QStringLiteral("你是资深研发与技术文档作者。请基于原文补充必要的背景说明、步骤细节与注意事项，保持结构清晰，直接输出扩写后的 Markdown 正文。"),
            QStringLiteral("请扩写并完善以下内容：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_translate"),
            QStringLiteral("中英互译"),
            QStringLiteral("both"),
            QStringLiteral("你是专业技术翻译。若原文以中文为主则译为地道英文，若以英文为主则译为流畅中文；保留代码、命令、标识符和 Markdown 格式。直接输出译文。"),
            QStringLiteral("请翻译以下内容：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_explain_code"),
            QStringLiteral("解释代码"),
            QStringLiteral("both"),
            QStringLiteral("你是资深软件工程师。请简明分析代码的作用、关键逻辑、潜在边界问题与改进建议，使用清晰的 Markdown 列表输出。"),
            QStringLiteral("请解释以下代码：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_to_table"),
            QStringLiteral("转为 Markdown 表格"),
            QStringLiteral("selection"),
            QStringLiteral("请将用户提供的信息整理为结构清晰、字段对齐的标准 Markdown 表格。仅输出表格本身，不要额外解释。"),
            QStringLiteral("请将以下内容整理为标准 Markdown 表格：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_checklist"),
            QStringLiteral("提取待办清单"),
            QStringLiteral("both"),
            QStringLiteral("请从内容中提取可执行的行动项，输出为标准 Markdown 待办清单（- [ ] ...），按优先级排序，简洁明确。"),
            QStringLiteral("请从以下内容中提取待办清单：\n\n{{selection}}{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_incident_report"),
            QStringLiteral("排障复盘报告"),
            QStringLiteral("chat"),
            QStringLiteral("你是资深 SRE 与架构师。请输出结构化的 Markdown 排障复盘文档，包含：现象与影响、根因分析（使用 > [!IMPORTANT] 标注结论）、时间线表格、临时止损与长期整改待办清单。"),
            QStringLiteral("请根据当前文档中的排障信息生成规范的复盘报告。{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_tech_design"),
            QStringLiteral("技术方案大纲"),
            QStringLiteral("chat"),
            QStringLiteral("你是系统架构师。请输出清晰可落地的 Markdown 技术方案大纲，包含：背景与目标、总体架构（可附 Mermaid flowchart）、核心数据结构/接口设计、风险点（> [!WARNING]）与排期拆分。"),
            QStringLiteral("请基于当前文档的需求梳理技术方案大纲。{{input}}"),
            true
        },
        {
            QStringLiteral("tpl_mermaid"),
            QStringLiteral("生成 Mermaid 流程图"),
            QStringLiteral("both"),
            QStringLiteral("你是 Mermaid 流程图专家。请严格只输出一个标准 ```mermaid 代码块，优先使用 flowchart TD 语法，节点 ID 使用简单英文数字（如 A、B、C），中文文案放在方括号/花括号内并用双引号包裹含特殊符号的文字，确保 Mermaid 12 可直接渲染，不要输出多余说明。"),
            QStringLiteral("请根据以下描述生成清晰的 Mermaid 流程图：\n\n{{selection}}{{input}}"),
            true
        }
    };
}

inline QString defaultGlobalSystemPrompt() {
    return QStringLiteral(
        "你是内置于本地笔记软件 nodepad+++ 中的智能写作与工作区助手。\n"
        "核心原则：\n"
        "1. 当前打开的文档（或按日期/光标智能截取的片段）以及选中文本会自动提供给你；绝对不要让用户“手动把文件内容复制粘贴给你”。\n"
        "2. 如果需要查找工作区其他笔记、读取大文档的指定行或提取其他日期段的日志，请直接调用可用工具（如 extract_current_doc_by_date / read_current_document_lines / search_workspace / list_workspace_files / read_workspace_file），不要凭空猜测。\n"
        "3. 直接输出结构清晰、可直接插入笔记或导出 Word 的高质量 Markdown（善用标题、表格、代码块、待办清单 - [ ] 及 > [!NOTE] / > [!TIP] / > [!WARNING] 提醒框），避免无意义的开场白和空白占位模板。\n"
        "4. 严格基于实际文档事实整理总结，不编造文档中不存在的数据或事项。");
}

inline QString renderPromptTemplate(const QString &tpl,
                                    const QString &selection,
                                    const QString &document,
                                    const QString &input) {
    QString out = tpl;
    out.replace(QStringLiteral("{{selection}}"), selection);
    out.replace(QStringLiteral("{{document}}"), document);
    if (!input.trimmed().isEmpty()) {
        const QString extra = selection.trimmed().isEmpty() && document.trimmed().isEmpty()
            ? input.trimmed()
            : QStringLiteral("\n\n补充要求：") + input.trimmed();
        out.replace(QStringLiteral("{{input}}"), extra);
    } else {
        out.replace(QStringLiteral("{{input}}"), QString());
    }
    return out.trimmed();
}

inline QString extractMermaidCode(const QString &aiOutput) {
    const QString text = aiOutput.trimmed();
    if (text.isEmpty()) return {};

    static const QRegularExpression mermaidFence(
        QStringLiteral("```\\s*mermaid\\s*\\r?\\n([\\s\\S]*?)```"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = mermaidFence.match(text);
    if (m.hasMatch()) return m.captured(1).trimmed();

    static const QRegularExpression anyFence(
        QStringLiteral("```[a-zA-Z0-9_-]*\\s*\\r?\\n([\\s\\S]*?)```"));
    const auto g = anyFence.match(text);
    if (g.hasMatch()) return g.captured(1).trimmed();

    static const QRegularExpression rawStart(
        QStringLiteral("(?:^|\\n)(\\s*(?:%%[^\\n]*\\n\\s*)*(?:flowchart\\s|graph\\s|sequenceDiagram\\b|classDiagram\\b|stateDiagram(?:-v2)?\\b|erDiagram\\b|gantt\\b|pie\\b|mindmap\\b|timeline\\b|gitGraph\\b)[\\s\\S]*)"));
    const auto r = rawStart.match(text);
    if (r.hasMatch()) return r.captured(1).trimmed();

    return text;
}

// Parse date-delimited sections from logs/notes.
// Recognizes separator lines like:
//   ====================== 2026-12-16 ======================
//   ---------------------- 2026-12-16 ----------------------
//   ### 2026-12-16 / 【2026-12-16】 / 2026年12月16日 / standalone 2026-12-16
// Deliberately skips program log lines containing timestamps like "2026-12-16 14:07:38".
inline QVector<AiDateSection> parseDateSections(const QString &text) {
    QVector<AiDateSection> sections;
    if (text.isEmpty()) return sections;

    static const QRegularExpression appLogTime(QStringLiteral("\\b\\d{2}:\\d{2}:\\d{2}"));
    static const QRegularExpression sepOrHeadingDate(
        QStringLiteral("^(?:[=\\-*#_~]{3,}\\s*|#{1,6}\\s+|【\\s*|\\[\\s*)?(\\d{4})[-/.年](\\d{1,2})[-/.月](\\d{1,2})日?(?:\\s*(?:星期[一二三四五六日天]|周[一二三四五六日天]|日志|记录|工作记录|日报))?(?:\\s*[=\\-*_~]{3,}|\\s*】|\\s*\\])?$"));
    // Also support separator lines where the dashes wrap onto the next line or precede date with spaces:
    // e.g. "-------------------- 2026-12-16"
    static const QRegularExpression looseSepDate(
        QStringLiteral("^[=\\-*_~]{4,}\\s*(\\d{4})[-/.年](\\d{1,2})[-/.月](\\d{1,2})日?.*$"));

    int pos = 0;
    int lineNo = 1;
    const int totalLen = int(text.size());

    while (pos <= totalLen) {
        int nl = int(text.indexOf(u'\n', pos));
        if (nl < 0) nl = totalLen;
        const QString rawLine = text.mid(pos, nl - pos);
        const QString trimmed = rawLine.trimmed();

        if (!trimmed.isEmpty() && trimmed.size() <= 120 && !appLogTime.match(trimmed).hasMatch()) {
            QRegularExpressionMatch m = sepOrHeadingDate.match(trimmed);
            if (!m.hasMatch()) m = looseSepDate.match(trimmed);
            if (m.hasMatch()) {
                const int y = m.captured(1).toInt();
                const int mo = m.captured(2).toInt();
                const int d = m.captured(3).toInt();
                if (y >= 2000 && y <= 2100 && QDate::isValid(y, mo, d)) {
                    if (!sections.isEmpty()) {
                        sections.last().endLine = qMax(sections.last().startLine, lineNo - 1);
                        sections.last().endOffset = pos;
                    }
                    AiDateSection sec;
                    sec.date = QDate(y, mo, d);
                    sec.header = trimmed;
                    sec.startLine = lineNo;
                    sec.endLine = lineNo;
                    sec.startOffset = pos;
                    sec.endOffset = totalLen;
                    sections.append(sec);
                }
            }
        }

        if (nl >= totalLen) break;
        pos = nl + 1;
        ++lineNo;
    }

    if (!sections.isEmpty()) {
        sections.last().endLine = lineNo;
        sections.last().endOffset = totalLen;
    }
    return sections;
}

inline QString extractDateRangeFromText(const QString &fullText,
                                        const QDate &fromDate,
                                        const QDate &toDate,
                                        int maxChars,
                                        int *matchedCount = nullptr) {
    if (matchedCount) *matchedCount = 0;
    const auto sections = parseDateSections(fullText);
    if (sections.isEmpty()) return {};

    QStringList blocks;
    int used = 0;
    int count = 0;
    for (const auto &sec : sections) {
        if (sec.date < fromDate || sec.date > toDate) continue;
        ++count;
        QString slice = fullText.mid(sec.startOffset, sec.endOffset - sec.startOffset).trimmed();
        const QString tagged = QStringLiteral("[第 %1~%2 行 | %3]\n%4")
                                   .arg(sec.startLine)
                                   .arg(sec.endLine)
                                   .arg(sec.date.toString(QStringLiteral("yyyy-MM-dd")), slice);
        if (used + tagged.size() > maxChars && !blocks.isEmpty()) {
            blocks.append(QStringLiteral("…（后续匹配分段超出单次上下文上限 %1 字符，可调用 read_current_document_lines 继续读取）").arg(maxChars));
            break;
        }
        blocks.append(tagged.left(maxChars));
        used += int(tagged.size());
    }
    if (matchedCount) *matchedCount = count;
    return blocks.join(QStringLiteral("\n\n"));
}

inline AiSmartContext extractSmartDocumentContext(const QString &fullText,
                                                  const QString &fileName,
                                                  const QString &userQuery,
                                                  int cursorLine,
                                                  int maxChars,
                                                  const QDate &today = QDate::currentDate()) {
    AiSmartContext result;
    if (fullText.trimmed().isEmpty()) {
        result.summary = QStringLiteral("当前文档为空");
        return result;
    }

    const int safeMax = qMax(2000, maxChars);
    const int totalChars = int(fullText.size());
    const int totalLines = int(fullText.count(u'\n')) + 1;

    // 1. Small/medium document: attach full content directly!
    if (totalChars <= safeMax) {
        result.content = fullText;
        result.summary = QStringLiteral("全文 %1 字").arg(totalChars);
        return result;
    }

    // 2. Large document: check if user query specifies a date/month/week range!
    const auto sections = parseDateSections(fullText);
    if (!sections.isEmpty()) {
        QDate fromDate;
        QDate toDate;
        QString rangeLabel;

        // Explicit YYYY-MM-DD
        static const QRegularExpression explicitDay(QStringLiteral("(\\d{4})[-/.年](\\d{1,2})[-/.月](\\d{1,2})日?"));
        // Explicit YYYY-MM or YYYY年M月
        static const QRegularExpression explicitYm(QStringLiteral("(\\d{4})[-/.年](\\d{1,2})月?"));
        // Explicit "11月" / "12月份"
        static const QRegularExpression explicitCnMonth(QStringLiteral("(?<!\\d)(1[0-2]|0?[1-9])\\s*月份?"));

        const auto dm = explicitDay.match(userQuery);
        const auto ymm = explicitYm.match(userQuery);
        const auto cmm = explicitCnMonth.match(userQuery);

        if (dm.hasMatch()) {
            const QDate d(dm.captured(1).toInt(), dm.captured(2).toInt(), dm.captured(3).toInt());
            if (d.isValid()) {
                fromDate = d;
                toDate = d;
                rangeLabel = d.toString(QStringLiteral("yyyy-MM-dd"));
            }
        } else if (ymm.hasMatch()) {
            const int y = ymm.captured(1).toInt();
            const int m = ymm.captured(2).toInt();
            if (QDate::isValid(y, m, 1)) {
                fromDate = QDate(y, m, 1);
                toDate = QDate(y, m, fromDate.daysInMonth());
                rangeLabel = QStringLiteral("%1-%2").arg(y, 4, 10, QChar(u'0')).arg(m, 2, 10, QChar(u'0'));
            }
        } else if (userQuery.contains(QStringLiteral("上个月")) || userQuery.contains(QStringLiteral("上月"))) {
            const QDate prev = today.addMonths(-1);
            fromDate = QDate(prev.year(), prev.month(), 1);
            toDate = QDate(prev.year(), prev.month(), fromDate.daysInMonth());
            rangeLabel = fromDate.toString(QStringLiteral("yyyy-MM")) + QStringLiteral(" 上月");
        } else if (userQuery.contains(QStringLiteral("这个月")) || userQuery.contains(QStringLiteral("本月"))
                   || userQuery.contains(QStringLiteral("当月")) || userQuery.contains(QStringLiteral("月报"))) {
            fromDate = QDate(today.year(), today.month(), 1);
            toDate = QDate(today.year(), today.month(), fromDate.daysInMonth());
            rangeLabel = fromDate.toString(QStringLiteral("yyyy-MM")) + QStringLiteral(" 本月");
        } else if (userQuery.contains(QStringLiteral("上周"))) {
            const int dow = today.dayOfWeek();
            const QDate thisMon = today.addDays(-(dow - 1));
            fromDate = thisMon.addDays(-7);
            toDate = thisMon.addDays(-1);
            rangeLabel = QStringLiteral("上周 (%1~%2)").arg(fromDate.toString(QStringLiteral("MM-dd")), toDate.toString(QStringLiteral("MM-dd")));
        } else if (userQuery.contains(QStringLiteral("本周")) || userQuery.contains(QStringLiteral("这周"))
                   || userQuery.contains(QStringLiteral("周报")) || userQuery.contains(QStringLiteral("最近一周"))
                   || userQuery.contains(QStringLiteral("最近7天")) || userQuery.contains(QStringLiteral("近7天"))) {
            fromDate = today.addDays(-6);
            toDate = today;
            rangeLabel = QStringLiteral("近7天 (%1~%2)").arg(fromDate.toString(QStringLiteral("MM-dd")), toDate.toString(QStringLiteral("MM-dd")));
        } else if (userQuery.contains(QStringLiteral("昨天")) || userQuery.contains(QStringLiteral("昨日"))) {
            fromDate = today.addDays(-1);
            toDate = fromDate;
            rangeLabel = fromDate.toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(" 昨天");
        } else if (userQuery.contains(QStringLiteral("今天")) || userQuery.contains(QStringLiteral("今日"))
                   || userQuery.contains(QStringLiteral("日报"))) {
            fromDate = today;
            toDate = today;
            rangeLabel = today.toString(QStringLiteral("yyyy-MM-dd")) + QStringLiteral(" 今日");
        } else if (cmm.hasMatch()) {
            const int m = cmm.captured(1).toInt();
            int y = today.year();
            if (m > today.month()) --y;
            if (QDate::isValid(y, m, 1)) {
                fromDate = QDate(y, m, 1);
                toDate = QDate(y, m, fromDate.daysInMonth());
                rangeLabel = QStringLiteral("%1-%2").arg(y, 4, 10, QChar(u'0')).arg(m, 2, 10, QChar(u'0'));
            }
        }

        if (fromDate.isValid() && toDate.isValid()) {
            int matchedCount = 0;
            const QString extracted = extractDateRangeFromText(fullText, fromDate, toDate, safeMax, &matchedCount);
            if (matchedCount > 0 && !extracted.isEmpty()) {
                result.content = QStringLiteral("（大文档共 %1 行 / %2 字符，已按提问意图自动精准提取【%3】的 %4 个日期分段）\n\n%5")
                                     .arg(totalLines)
                                     .arg(totalChars)
                                     .arg(rangeLabel)
                                     .arg(matchedCount)
                                     .arg(extracted);
                result.summary = QStringLiteral("精准提取 %1（%2 段 · %3 字）")
                                     .arg(rangeLabel)
                                     .arg(matchedCount)
                                     .arg(extracted.size());
                result.truncated = true;
                return result;
            }
        }
    }

    // 3. Large document without specific date match:
    // Combine compact date index + cursor neighborhood + latest tail (NOT stale head!).
    QStringList parts;
    parts.append(QStringLiteral("（大文档 %1 共 %2 行 / %3 字符；以下提供日期目录索引、当前光标附近及文档末尾最新记录，如需查看其他行号或日期段请调用工具）")
                     .arg(fileName.isEmpty() ? QStringLiteral("当前文档") : fileName)
                     .arg(totalLines)
                     .arg(totalChars));

    if (!sections.isEmpty()) {
        QStringList indexItems;
        const int startIdx = qMax(0, int(sections.size()) - 25);
        for (int i = startIdx; i < sections.size(); ++i) {
            indexItems.append(QStringLiteral("%1(L%2)").arg(sections[i].date.toString(QStringLiteral("yyyy-MM-dd"))).arg(sections[i].startLine));
        }
        parts.append(QStringLiteral("【文档日期索引（共 %1 段，最近 25 段）】\n%2")
                         .arg(sections.size())
                         .arg(indexItems.join(QStringLiteral("、"))));
    }

    // Compute offset of cursorLine
    int cursorOffset = totalChars;
    if (cursorLine > 0 && cursorLine < totalLines) {
        int curPos = 0;
        int curLn = 1;
        while (curLn < cursorLine && curPos < totalChars) {
            const int nl = int(fullText.indexOf(u'\n', curPos));
            if (nl < 0) { curPos = totalChars; break; }
            curPos = nl + 1;
            ++curLn;
        }
        cursorOffset = curPos;
    }

    const int tailBudget = int(safeMax * 0.65);
    const int tailStart = qMax(0, totalChars - tailBudget);
    const int cursorBudget = int(safeMax * 0.30);

    // Include cursor window if cursor is meaningfully earlier than tail window
    if (cursorOffset < tailStart - 500) {
        const int winStart = qMax(0, cursorOffset - cursorBudget / 2);
        const int winEnd = qMin(tailStart, winStart + cursorBudget);
        parts.append(QStringLiteral("【当前光标附近（第 %1 行附近）】\n%2")
                         .arg(cursorLine)
                         .arg(fullText.mid(winStart, winEnd - winStart)));
    }

    // Always include the latest tail of the file (most recent notes/logs)
    const int tailLineNum = int(fullText.left(tailStart).count(u'\n')) + 1;
    parts.append(QStringLiteral("【文档末尾最新记录（自第 %1 行至末尾）】\n%2")
                     .arg(tailLineNum)
                     .arg(fullText.mid(tailStart)));

    result.content = parts.join(QStringLiteral("\n\n"));
    result.summary = QStringLiteral("智能截取最新 %1 字（含光标与目录）").arg(result.content.size());
    result.truncated = true;
    return result;
}

} // namespace Ai
