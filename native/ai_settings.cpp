#include "ai_settings.h"
#include "ai_client.h"
#include "theme.h"
#include <QUuid>

namespace {
QString t(const char *s) { return QString::fromUtf8(s); }
QString genId(const QString &prefix) {
    return prefix + u'_' + QUuid::createUuid().toString(QUuid::Id128).left(10);
}
} // namespace

AiSettingsDialog::AiSettingsDialog(const AiConfig &initialConfig, int initialTab, QWidget *parent)
    : QDialog(parent), working(initialConfig), client(new AiClient(this)) {
    setObjectName(t("aiSettingsDialog"));
    setWindowTitle(t("AI 模型与 Prompt 设置"));
    resize(840, 580);
    Theme::applyWindowFrame(this);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(14, 12, 14, 12);
    rootLayout->setSpacing(10);

    tabWidget = new QTabWidget(this);
    tabWidget->setObjectName(t("aiSettingsTabs"));
    tabWidget->addTab(buildProfilesTab(), t("模型与服务商"));
    tabWidget->addTab(buildPromptsTab(), t("Prompt 模板管理"));
    tabWidget->addTab(buildProxyTab(), t("代理与上下文"));
    tabWidget->setCurrentIndex(qBound(0, initialTab, tabWidget->count() - 1));
    rootLayout->addWidget(tabWidget, 1);

    auto *hintRow = new QHBoxLayout;
    auto *secHint = new QLabel(t("API Key 与代理密码在 Windows 下自动使用 DPAPI 本机加密存储于程序目录 nodepad-ai.json，不会写入笔记工作区。"));
    secHint->setWordWrap(true);
    secHint->setObjectName(t("aiSettingsHint"));
    hintRow->addWidget(secHint, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(t("保存设置"));
    buttons->button(QDialogButtonBox::Cancel)->setText(t("取消"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        saveFormToCurrentProfile();
        saveFormToCurrentPrompt();
        saveProxyAndGlobalFields();
        accept();
    });
    hintRow->addWidget(buttons);
    rootLayout->addLayout(hintRow);

    auto setTestStatus = [this](bool isError, const QString &text) {
        testStatusLabel->setProperty("error", isError);
        testStatusLabel->style()->unpolish(testStatusLabel);
        testStatusLabel->style()->polish(testStatusLabel);
        testStatusLabel->setText(text);
    };

    connect(client, &AiClient::modelsFetched, this, [this, setTestStatus](const QStringList &models) {
        fetchModelsBtn->setEnabled(true);
        const QString currentText = modelCombo->currentText();
        {
            QSignalBlocker b(modelCombo);
            modelCombo->clear();
            modelCombo->addItems(models);
            if (!currentText.isEmpty()) modelCombo->setEditText(currentText);
            else if (!models.isEmpty()) modelCombo->setCurrentIndex(0);
        }
        saveFormToCurrentProfile();
        setTestStatus(false, t("已拉取 %1 个可用模型。").arg(models.size()));
    });
    connect(client, &AiClient::modelsFailed, this, [this, setTestStatus](const QString &err) {
        fetchModelsBtn->setEnabled(true);
        setTestStatus(true, err);
    });
    connect(client, &AiClient::connectionTested, this, [this, setTestStatus](bool ok, const QString &msg) {
        testConnBtn->setEnabled(true);
        setTestStatus(!ok, msg);
    });

    int activeIdx = 0;
    for (int i = 0; i < working.profiles.size(); ++i) {
        if (working.profiles[i].id == working.activeProfileId) {
            activeIdx = i;
            break;
        }
    }
    reloadProfileList(activeIdx);
    reloadPromptList(working.prompts.isEmpty() ? -1 : 0);
}

AiSettingsDialog::~AiSettingsDialog() {
    if (client) client->cancel();
}

AiConfig AiSettingsDialog::resultConfig() const {
    return working;
}

QWidget *AiSettingsDialog::buildProfilesTab() {
    auto *page = new QWidget(this);
    auto *mainRow = new QHBoxLayout(page);
    mainRow->setContentsMargins(10, 10, 10, 10);
    mainRow->setSpacing(12);

    // Left list of profiles
    auto *leftCol = new QVBoxLayout;
    leftCol->setSpacing(6);
    auto *leftTitle = new QLabel(t("已配置模型（★ 为当前默认）"));
    leftCol->addWidget(leftTitle);

    profileList = new QListWidget(page);
    profileList->setObjectName(t("aiProfileList"));
    profileList->setMinimumWidth(210);
    profileList->setMaximumWidth(250);
    connect(profileList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!updatingProfileUi) loadProfileToForm(row);
    });
    leftCol->addWidget(profileList, 1);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(4);
    auto *addBtn = new QPushButton(t("＋ 新增"));
    auto *dupBtn = new QPushButton(t("复制"));
    auto *delBtn = new QPushButton(t("删除"));
    connect(addBtn, &QPushButton::clicked, this, &AiSettingsDialog::addProfile);
    connect(dupBtn, &QPushButton::clicked, this, &AiSettingsDialog::duplicateProfile);
    connect(delBtn, &QPushButton::clicked, this, &AiSettingsDialog::deleteProfile);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(dupBtn);
    btnRow->addWidget(delBtn);
    leftCol->addLayout(btnRow);

    setDefaultBtn = new QPushButton(t("设为默认模型"));
    connect(setDefaultBtn, &QPushButton::clicked, this, &AiSettingsDialog::setCurrentProfileDefault);
    leftCol->addWidget(setDefaultBtn);
    mainRow->addLayout(leftCol);

    // Right form
    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(8);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);

    profileNameEdit = new QLineEdit(page);
    profileNameEdit->setPlaceholderText(t("例如：DeepSeek 日常 / Claude 写方案 / 本地 Ollama"));
    connect(profileNameEdit, &QLineEdit::textEdited, this, [this] { saveFormToCurrentProfile(); });
    form->addRow(t("配置名称"), profileNameEdit);

    presetCombo = new QComboBox(page);
    const auto presets = Ai::builtInPresets();
    for (const auto &p : presets) {
        presetCombo->addItem(p.name, p.id);
    }
    connect(presetCombo, qOverload<int>(&QComboBox::activated), this, [this](int idx) {
        if (idx >= 0) applyPresetToCurrentProfile(presetCombo->itemData(idx).toString());
    });
    form->addRow(t("厂商预设"), presetCombo);

    presetNotesLabel = new QLabel(page);
    presetNotesLabel->setWordWrap(true);
    presetNotesLabel->setObjectName(t("aiSettingsHint"));
    form->addRow(QString(), presetNotesLabel);

    protocolCombo = new QComboBox(page);
    protocolCombo->addItem(t("OpenAI 兼容协议 (/chat/completions)"), Ai::protocolId(AiProtocol::OpenAiCompatible));
    protocolCombo->addItem(t("Anthropic 原生协议 (/messages)"), Ai::protocolId(AiProtocol::Anthropic));
    connect(protocolCombo, qOverload<int>(&QComboBox::activated), this, [this](int) {
        saveFormToCurrentProfile();
    });
    form->addRow(t("接口协议"), protocolCombo);

    baseUrlEdit = new QLineEdit(page);
    baseUrlEdit->setPlaceholderText(t("https://api.deepseek.com/v1"));
    connect(baseUrlEdit, &QLineEdit::textEdited, this, [this] { saveFormToCurrentProfile(); });
    form->addRow(t("Base URL"), baseUrlEdit);

    auto *keyRow = new QHBoxLayout;
    keyRow->setSpacing(4);
    apiKeyEdit = new QLineEdit(page);
    apiKeyEdit->setEchoMode(QLineEdit::Password);
    apiKeyEdit->setPlaceholderText(t("sk-...（本地 Ollama 可留空）"));
    connect(apiKeyEdit, &QLineEdit::textEdited, this, [this] { saveFormToCurrentProfile(); });
    toggleKeyBtn = new QToolButton(page);
    toggleKeyBtn->setText(t("显示"));
    toggleKeyBtn->setCheckable(true);
    connect(toggleKeyBtn, &QToolButton::toggled, this, [this](bool checked) {
        apiKeyEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
        toggleKeyBtn->setText(checked ? t("隐藏") : t("显示"));
    });
    keyRow->addWidget(apiKeyEdit, 1);
    keyRow->addWidget(toggleKeyBtn);
    form->addRow(t("API Key"), keyRow);

    auto *modelRow = new QHBoxLayout;
    modelRow->setSpacing(4);
    modelCombo = new QComboBox(page);
    modelCombo->setEditable(true);
    modelCombo->setInsertPolicy(QComboBox::NoInsert);
    if (modelCombo->lineEdit()) {
        modelCombo->lineEdit()->setPlaceholderText(t("选择或手动输入模型 ID"));
    }
    connect(modelCombo, &QComboBox::currentTextChanged, this, [this](const QString &) {
        if (!updatingProfileUi) saveFormToCurrentProfile();
    });
    fetchModelsBtn = new QPushButton(t("拉取模型"));
    fetchModelsBtn->setAutoDefault(false);
    connect(fetchModelsBtn, &QPushButton::clicked, this, [this] {
        saveFormToCurrentProfile();
        saveProxyAndGlobalFields();
        fetchModelsBtn->setEnabled(false);
        testStatusLabel->setProperty("error", false);
        testStatusLabel->setText(t("正在拉取可用模型列表…"));
        client->fetchModels(currentEditingProfile(), currentEditingProxy());
    });
    modelRow->addWidget(modelCombo, 1);
    modelRow->addWidget(fetchModelsBtn);
    form->addRow(t("模型名称"), modelRow);

    auto *paramRow = new QHBoxLayout;
    paramRow->setSpacing(10);
    temperatureSpin = new QDoubleSpinBox(page);
    temperatureSpin->setRange(0.0, 2.0);
    temperatureSpin->setSingleStep(0.1);
    temperatureSpin->setDecimals(2);
    temperatureSpin->setValue(0.7);
    connect(temperatureSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) {
        if (!updatingProfileUi) saveFormToCurrentProfile();
    });
    maxTokensSpin = new QSpinBox(page);
    maxTokensSpin->setRange(64, 200000);
    maxTokensSpin->setSingleStep(512);
    maxTokensSpin->setValue(4096);
    connect(maxTokensSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) {
        if (!updatingProfileUi) saveFormToCurrentProfile();
    });
    paramRow->addWidget(new QLabel(t("温度")));
    paramRow->addWidget(temperatureSpin);
    paramRow->addSpacing(8);
    paramRow->addWidget(new QLabel(t("最大输出 Token")));
    paramRow->addWidget(maxTokensSpin);
    paramRow->addStretch(1);
    form->addRow(t("推理参数"), paramRow);

    rightCol->addLayout(form);

    auto *testRow = new QHBoxLayout;
    testConnBtn = new QPushButton(t("测试连接"));
    testConnBtn->setAutoDefault(false);
    connect(testConnBtn, &QPushButton::clicked, this, [this] {
        saveFormToCurrentProfile();
        saveProxyAndGlobalFields();
        testConnBtn->setEnabled(false);
        testStatusLabel->setProperty("error", false);
        testStatusLabel->setText(t("正在测试接口连通性…"));
        client->testConnection(currentEditingProfile(), currentEditingProxy());
    });
    testStatusLabel = new QLabel(t("填写 API Key 与模型后可点击“测试连接”验证。"));
    testStatusLabel->setWordWrap(true);
    testStatusLabel->setObjectName(t("aiTestStatus"));
    testRow->addWidget(testConnBtn);
    testRow->addWidget(testStatusLabel, 1);
    rightCol->addLayout(testRow);
    rightCol->addStretch(1);

    mainRow->addLayout(rightCol, 1);
    return page;
}

QWidget *AiSettingsDialog::buildPromptsTab() {
    auto *page = new QWidget(this);
    auto *mainRow = new QHBoxLayout(page);
    mainRow->setContentsMargins(10, 10, 10, 10);
    mainRow->setSpacing(12);

    auto *leftCol = new QVBoxLayout;
    leftCol->setSpacing(6);
    leftCol->addWidget(new QLabel(t("Prompt 模板列表")));
    promptList = new QListWidget(page);
    promptList->setObjectName(t("aiPromptList"));
    promptList->setMinimumWidth(210);
    promptList->setMaximumWidth(250);
    connect(promptList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (!updatingPromptUi) loadPromptToForm(row);
    });
    leftCol->addWidget(promptList, 1);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(4);
    auto *addBtn = new QPushButton(t("＋ 新建"));
    auto *delBtn = new QPushButton(t("删除"));
    auto *resetBtn = new QPushButton(t("恢复内置"));
    addBtn->setAutoDefault(false);
    delBtn->setAutoDefault(false);
    resetBtn->setAutoDefault(false);
    connect(addBtn, &QPushButton::clicked, this, &AiSettingsDialog::addPrompt);
    connect(delBtn, &QPushButton::clicked, this, &AiSettingsDialog::deletePrompt);
    connect(resetBtn, &QPushButton::clicked, this, &AiSettingsDialog::resetBuiltInPrompts);
    btnRow->addWidget(addBtn);
    btnRow->addWidget(delBtn);
    btnRow->addWidget(resetBtn);
    leftCol->addLayout(btnRow);
    mainRow->addLayout(leftCol);

    auto *rightCol = new QVBoxLayout;
    rightCol->setSpacing(8);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);

    promptNameEdit = new QLineEdit(page);
    promptNameEdit->setPlaceholderText(t("例如：转为项目周报 / 审查 SQL 性能"));
    connect(promptNameEdit, &QLineEdit::textEdited, this, [this] { saveFormToCurrentPrompt(); });
    form->addRow(t("模板名称"), promptNameEdit);

    promptCategoryCombo = new QComboBox(page);
    promptCategoryCombo->addItem(t("通用（选区浮动条 + 右侧对话栏）"), QStringLiteral("both"));
    promptCategoryCombo->addItem(t("仅选区浮动条快捷操作"), QStringLiteral("selection"));
    promptCategoryCombo->addItem(t("仅右侧 AI 对话栏"), QStringLiteral("chat"));
    connect(promptCategoryCombo, qOverload<int>(&QComboBox::activated), this, [this](int) {
        saveFormToCurrentPrompt();
    });
    form->addRow(t("适用入口"), promptCategoryCombo);
    rightCol->addLayout(form);

    rightCol->addWidget(new QLabel(t("System Prompt（角色与输出规范）")));
    promptSystemEdit = new QPlainTextEdit(page);
    promptSystemEdit->setMaximumHeight(96);
    connect(promptSystemEdit, &QPlainTextEdit::textChanged, this, [this] {
        if (!updatingPromptUi) saveFormToCurrentPrompt();
    });
    rightCol->addWidget(promptSystemEdit);

    rightCol->addWidget(new QLabel(t("User Prompt 模板（可用占位符：{{selection}} 选区、{{document}} 当前文档、{{input}} 补充要求）")));
    promptUserEdit = new QPlainTextEdit(page);
    connect(promptUserEdit, &QPlainTextEdit::textChanged, this, [this] {
        if (!updatingPromptUi) saveFormToCurrentPrompt();
    });
    rightCol->addWidget(promptUserEdit, 1);

    mainRow->addLayout(rightCol, 1);
    return page;
}

QWidget *AiSettingsDialog::buildProxyTab() {
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(12);

    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);

    proxyModeCombo = new QComboBox(page);
    proxyModeCombo->addItem(t("跟随系统代理（推荐，自动适配 Clash / 系统设置）"), Ai::proxyModeId(AiProxyMode::System));
    proxyModeCombo->addItem(t("不使用代理（直连）"), Ai::proxyModeId(AiProxyMode::None));
    proxyModeCombo->addItem(t("自定义代理服务器"), Ai::proxyModeId(AiProxyMode::Custom));
    const int modeIdx = proxyModeCombo->findData(Ai::proxyModeId(working.proxy.mode));
    proxyModeCombo->setCurrentIndex(modeIdx >= 0 ? modeIdx : 0);
    connect(proxyModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        updateProxyFieldsEnabled();
    });
    form->addRow(t("代理模式"), proxyModeCombo);

    proxyTypeCombo = new QComboBox(page);
    proxyTypeCombo->addItem(t("HTTP 代理"), QStringLiteral("http"));
    proxyTypeCombo->addItem(t("SOCKS5 代理"), QStringLiteral("socks5"));
    const int typeIdx = proxyTypeCombo->findData(working.proxy.type);
    proxyTypeCombo->setCurrentIndex(typeIdx >= 0 ? typeIdx : 0);
    form->addRow(t("代理协议"), proxyTypeCombo);

    auto *hostRow = new QHBoxLayout;
    proxyHostEdit = new QLineEdit(working.proxy.host, page);
    proxyHostEdit->setPlaceholderText(t("127.0.0.1"));
    proxyPortSpin = new QSpinBox(page);
    proxyPortSpin->setRange(1, 65535);
    proxyPortSpin->setValue(working.proxy.port);
    hostRow->addWidget(proxyHostEdit, 1);
    hostRow->addWidget(new QLabel(t("端口")));
    hostRow->addWidget(proxyPortSpin);
    form->addRow(t("代理地址"), hostRow);

    auto *authRow = new QHBoxLayout;
    proxyUserEdit = new QLineEdit(working.proxy.username, page);
    proxyUserEdit->setPlaceholderText(t("用户名（可选）"));
    proxyPassEdit = new QLineEdit(working.proxy.password, page);
    proxyPassEdit->setEchoMode(QLineEdit::Password);
    proxyPassEdit->setPlaceholderText(t("密码（可选）"));
    authRow->addWidget(proxyUserEdit, 1);
    authRow->addWidget(proxyPassEdit, 1);
    form->addRow(t("代理认证"), authRow);

    maxContextSpin = new QSpinBox(page);
    maxContextSpin->setRange(2000, 500000);
    maxContextSpin->setSingleStep(4000);
    maxContextSpin->setSuffix(t(" 字符"));
    maxContextSpin->setValue(working.maxContextChars);
    form->addRow(t("单次文档上下文上限"), maxContextSpin);

    layout->addLayout(form);

    layout->addWidget(new QLabel(t("全局默认 System Prompt（右侧 AI 助手常规对话时使用）")));
    globalSystemEdit = new QPlainTextEdit(working.systemPrompt, page);
    layout->addWidget(globalSystemEdit, 1);

    updateProxyFieldsEnabled();
    return page;
}

void AiSettingsDialog::reloadProfileList(int selectRow) {
    updatingProfileUi = true;
    profileList->clear();
    for (const auto &p : working.profiles) {
        const bool isDefault = (p.id == working.activeProfileId);
        const QString label = (isDefault ? t("★ ") : QString()) + p.name
            + (p.model.isEmpty() ? QString() : t("  (") + p.model + u')');
        profileList->addItem(label);
    }
    const int target = working.profiles.isEmpty()
        ? -1
        : qBound(0, selectRow >= 0 ? selectRow : 0, int(working.profiles.size()) - 1);
    profileList->setCurrentRow(target);
    updatingProfileUi = false;
    loadProfileToForm(target);
}

void AiSettingsDialog::loadProfileToForm(int row) {
    updatingProfileUi = true;
    const bool valid = (row >= 0 && row < working.profiles.size());
    profileNameEdit->setEnabled(valid);
    presetCombo->setEnabled(valid);
    protocolCombo->setEnabled(valid);
    baseUrlEdit->setEnabled(valid);
    apiKeyEdit->setEnabled(valid);
    modelCombo->setEnabled(valid);
    fetchModelsBtn->setEnabled(valid);
    temperatureSpin->setEnabled(valid);
    maxTokensSpin->setEnabled(valid);
    setDefaultBtn->setEnabled(valid);
    testConnBtn->setEnabled(valid);

    if (valid) {
        const auto &p = working.profiles[row];
        profileNameEdit->setText(p.name);
        const int pIdx = presetCombo->findData(p.presetId);
        presetCombo->setCurrentIndex(pIdx >= 0 ? pIdx : presetCombo->count() - 1);
        const int protoIdx = protocolCombo->findData(Ai::protocolId(p.protocol));
        protocolCombo->setCurrentIndex(protoIdx >= 0 ? protoIdx : 0);
        baseUrlEdit->setText(p.baseUrl);
        apiKeyEdit->setText(p.apiKey);

        modelCombo->clear();
        QString notes;
        for (const auto &preset : Ai::builtInPresets()) {
            if (preset.id == p.presetId) {
                modelCombo->addItems(preset.suggestedModels);
                notes = preset.notes;
                break;
            }
        }
        presetNotesLabel->setText(notes);
        modelCombo->setEditText(p.model);
        temperatureSpin->setValue(p.temperature);
        maxTokensSpin->setValue(p.maxTokens);
        setDefaultBtn->setText(p.id == working.activeProfileId ? t("✓ 当前默认模型") : t("设为默认模型"));
    }
    updatingProfileUi = false;
}

void AiSettingsDialog::saveFormToCurrentProfile() {
    if (updatingProfileUi) return;
    const int row = profileList->currentRow();
    if (row < 0 || row >= working.profiles.size()) return;
    auto &p = working.profiles[row];
    p.name = profileNameEdit->text().trimmed().isEmpty() ? t("未命名配置") : profileNameEdit->text().trimmed();
    p.presetId = presetCombo->currentData().toString();
    p.protocol = Ai::protocolFromId(protocolCombo->currentData().toString());
    p.baseUrl = baseUrlEdit->text().trimmed();
    p.apiKey = apiKeyEdit->text().trimmed();
    p.model = modelCombo->currentText().trimmed();
    p.temperature = temperatureSpin->value();
    p.maxTokens = maxTokensSpin->value();

    if (auto *item = profileList->item(row)) {
        const bool isDefault = (p.id == working.activeProfileId);
        item->setText((isDefault ? t("★ ") : QString()) + p.name
                      + (p.model.isEmpty() ? QString() : t("  (") + p.model + u')'));
    }
}

void AiSettingsDialog::applyPresetToCurrentProfile(const QString &presetId) {
    const int row = profileList->currentRow();
    if (row < 0 || row >= working.profiles.size()) return;
    for (const auto &preset : Ai::builtInPresets()) {
        if (preset.id == presetId) {
            auto &p = working.profiles[row];
            p.presetId = preset.id;
            p.name = preset.name;
            p.protocol = preset.protocol;
            p.baseUrl = preset.baseUrl;
            p.model = preset.defaultModel;
            reloadProfileList(row);
            return;
        }
    }
}

void AiSettingsDialog::addProfile() {
    saveFormToCurrentProfile();
    AiProfile p;
    p.id = genId(QStringLiteral("prof"));
    const auto presets = Ai::builtInPresets();
    const int pick = working.profiles.size() < presets.size() ? int(working.profiles.size()) : 0;
    if (!presets.isEmpty()) {
        const auto &preset = presets[pick];
        p.name = preset.name;
        p.presetId = preset.id;
        p.protocol = preset.protocol;
        p.baseUrl = preset.baseUrl;
        p.model = preset.defaultModel;
    } else {
        p.name = t("新模型配置");
    }
    working.profiles.append(p);
    if (working.activeProfileId.isEmpty()) working.activeProfileId = p.id;
    reloadProfileList(int(working.profiles.size()) - 1);
}

void AiSettingsDialog::duplicateProfile() {
    saveFormToCurrentProfile();
    const int row = profileList->currentRow();
    if (row < 0 || row >= working.profiles.size()) return;
    AiProfile copy = working.profiles[row];
    copy.id = genId(QStringLiteral("prof"));
    copy.name += t(" 副本");
    working.profiles.insert(row + 1, copy);
    reloadProfileList(row + 1);
}

void AiSettingsDialog::deleteProfile() {
    const int row = profileList->currentRow();
    if (row < 0 || row >= working.profiles.size()) return;
    if (working.profiles.size() <= 1) {
        QMessageBox::information(this, t("无法删除"), t("至少需要保留一个模型配置。"));
        return;
    }
    const QString removedId = working.profiles[row].id;
    working.profiles.removeAt(row);
    if (working.activeProfileId == removedId && !working.profiles.isEmpty()) {
        working.activeProfileId = working.profiles.first().id;
    }
    reloadProfileList(qMin(row, int(working.profiles.size()) - 1));
}

void AiSettingsDialog::setCurrentProfileDefault() {
    saveFormToCurrentProfile();
    const int row = profileList->currentRow();
    if (row < 0 || row >= working.profiles.size()) return;
    working.activeProfileId = working.profiles[row].id;
    reloadProfileList(row);
}

void AiSettingsDialog::reloadPromptList(int selectRow) {
    updatingPromptUi = true;
    promptList->clear();
    for (const auto &tpl : working.prompts) {
        const QString badge = tpl.builtin ? t("[内置] ") : t("[自定义] ");
        promptList->addItem(badge + tpl.name);
    }
    const int target = working.prompts.isEmpty()
        ? -1
        : qBound(0, selectRow >= 0 ? selectRow : 0, int(working.prompts.size()) - 1);
    promptList->setCurrentRow(target);
    updatingPromptUi = false;
    loadPromptToForm(target);
}

void AiSettingsDialog::loadPromptToForm(int row) {
    updatingPromptUi = true;
    const bool valid = (row >= 0 && row < working.prompts.size());
    promptNameEdit->setEnabled(valid);
    promptCategoryCombo->setEnabled(valid);
    promptSystemEdit->setEnabled(valid);
    promptUserEdit->setEnabled(valid);
    if (valid) {
        const auto &tpl = working.prompts[row];
        promptNameEdit->setText(tpl.name);
        const int cIdx = promptCategoryCombo->findData(tpl.category);
        promptCategoryCombo->setCurrentIndex(cIdx >= 0 ? cIdx : 0);
        promptSystemEdit->setPlainText(tpl.systemPrompt);
        promptUserEdit->setPlainText(tpl.userPromptTemplate);
    } else {
        promptNameEdit->clear();
        promptSystemEdit->clear();
        promptUserEdit->clear();
    }
    updatingPromptUi = false;
}

void AiSettingsDialog::saveFormToCurrentPrompt() {
    if (updatingPromptUi) return;
    const int row = promptList->currentRow();
    if (row < 0 || row >= working.prompts.size()) return;
    auto &tpl = working.prompts[row];
    tpl.name = promptNameEdit->text().trimmed().isEmpty() ? t("未命名模板") : promptNameEdit->text().trimmed();
    tpl.category = promptCategoryCombo->currentData().toString();
    tpl.systemPrompt = promptSystemEdit->toPlainText();
    tpl.userPromptTemplate = promptUserEdit->toPlainText();
    if (auto *item = promptList->item(row)) {
        item->setText((tpl.builtin ? t("[内置] ") : t("[自定义] ")) + tpl.name);
    }
}

void AiSettingsDialog::addPrompt() {
    saveFormToCurrentPrompt();
    AiPromptTemplate tpl;
    tpl.id = genId(QStringLiteral("tpl"));
    tpl.name = t("自定义模板");
    tpl.category = QStringLiteral("both");
    tpl.systemPrompt = t("你是专业的技术写作助手。请直接输出清晰规范的 Markdown 内容。");
    tpl.userPromptTemplate = t("请根据以下内容进行处理：\n\n{{selection}}{{input}}");
    tpl.builtin = false;
    working.prompts.append(tpl);
    reloadPromptList(int(working.prompts.size()) - 1);
}

void AiSettingsDialog::deletePrompt() {
    const int row = promptList->currentRow();
    if (row < 0 || row >= working.prompts.size()) return;
    working.prompts.removeAt(row);
    reloadPromptList(qMin(row, int(working.prompts.size()) - 1));
}

void AiSettingsDialog::resetBuiltInPrompts() {
    saveFormToCurrentPrompt();
    // Keep custom user templates while restoring all built-in templates cleanly.
    QVector<AiPromptTemplate> custom;
    for (const auto &tpl : working.prompts) {
        if (!tpl.builtin) custom.append(tpl);
    }
    working.prompts = Ai::builtInPromptTemplates();
    for (const auto &c : custom) working.prompts.append(c);
    reloadPromptList(0);
}

void AiSettingsDialog::updateProxyFieldsEnabled() {
    const bool custom = (Ai::proxyModeFromId(proxyModeCombo->currentData().toString()) == AiProxyMode::Custom);
    proxyTypeCombo->setEnabled(custom);
    proxyHostEdit->setEnabled(custom);
    proxyPortSpin->setEnabled(custom);
    proxyUserEdit->setEnabled(custom);
    proxyPassEdit->setEnabled(custom);
}

void AiSettingsDialog::saveProxyAndGlobalFields() {
    working.proxy.mode = Ai::proxyModeFromId(proxyModeCombo->currentData().toString());
    working.proxy.type = proxyTypeCombo->currentData().toString();
    working.proxy.host = proxyHostEdit->text().trimmed();
    working.proxy.port = proxyPortSpin->value();
    working.proxy.username = proxyUserEdit->text().trimmed();
    working.proxy.password = proxyPassEdit->text();
    working.systemPrompt = globalSystemEdit->toPlainText().trimmed();
    working.maxContextChars = maxContextSpin->value();
}

AiProfile AiSettingsDialog::currentEditingProfile() const {
    AiProfile p;
    const int row = profileList->currentRow();
    if (row >= 0 && row < working.profiles.size()) p = working.profiles[row];
    p.name = profileNameEdit->text().trimmed();
    p.presetId = presetCombo->currentData().toString();
    p.protocol = Ai::protocolFromId(protocolCombo->currentData().toString());
    p.baseUrl = baseUrlEdit->text().trimmed();
    p.apiKey = apiKeyEdit->text().trimmed();
    p.model = modelCombo->currentText().trimmed();
    p.temperature = temperatureSpin->value();
    p.maxTokens = maxTokensSpin->value();
    return p;
}

AiProxyConfig AiSettingsDialog::currentEditingProxy() const {
    AiProxyConfig cfg;
    cfg.mode = Ai::proxyModeFromId(proxyModeCombo->currentData().toString());
    cfg.type = proxyTypeCombo->currentData().toString();
    cfg.host = proxyHostEdit->text().trimmed();
    cfg.port = proxyPortSpin->value();
    cfg.username = proxyUserEdit->text().trimmed();
    cfg.password = proxyPassEdit->text();
    return cfg;
}
