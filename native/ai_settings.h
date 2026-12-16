#pragma once
#include "ai_types.h"
#include <QtWidgets>

class AiClient;

class AiSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit AiSettingsDialog(const AiConfig &initialConfig,
                              int initialTab = 0,
                              QWidget *parent = nullptr);
    ~AiSettingsDialog() override;

    AiConfig resultConfig() const;

private:
    AiConfig working;
    AiClient *client = nullptr;
    QTabWidget *tabWidget = nullptr;

    // Tab 0: Profiles
    QListWidget *profileList = nullptr;
    QLineEdit *profileNameEdit = nullptr;
    QComboBox *presetCombo = nullptr;
    QComboBox *protocolCombo = nullptr;
    QLineEdit *baseUrlEdit = nullptr;
    QLineEdit *apiKeyEdit = nullptr;
    QToolButton *toggleKeyBtn = nullptr;
    QLabel *presetNotesLabel = nullptr;
    QComboBox *modelCombo = nullptr;
    QPushButton *fetchModelsBtn = nullptr;
    QDoubleSpinBox *temperatureSpin = nullptr;
    QSpinBox *maxTokensSpin = nullptr;
    QPushButton *setDefaultBtn = nullptr;
    QPushButton *testConnBtn = nullptr;
    QLabel *testStatusLabel = nullptr;
    bool updatingProfileUi = false;

    // Tab 1: Prompt templates
    QListWidget *promptList = nullptr;
    QLineEdit *promptNameEdit = nullptr;
    QComboBox *promptCategoryCombo = nullptr;
    QPlainTextEdit *promptSystemEdit = nullptr;
    QPlainTextEdit *promptUserEdit = nullptr;
    bool updatingPromptUi = false;

    // Tab 2: Proxy & context
    QComboBox *proxyModeCombo = nullptr;
    QComboBox *proxyTypeCombo = nullptr;
    QLineEdit *proxyHostEdit = nullptr;
    QSpinBox *proxyPortSpin = nullptr;
    QLineEdit *proxyUserEdit = nullptr;
    QLineEdit *proxyPassEdit = nullptr;
    QPlainTextEdit *globalSystemEdit = nullptr;
    QSpinBox *maxContextSpin = nullptr;

    QWidget *buildProfilesTab();
    QWidget *buildPromptsTab();
    QWidget *buildProxyTab();

    void reloadProfileList(int selectRow = -1);
    void loadProfileToForm(int row);
    void saveFormToCurrentProfile();
    void applyPresetToCurrentProfile(const QString &presetId);
    void addProfile();
    void duplicateProfile();
    void deleteProfile();
    void setCurrentProfileDefault();

    void reloadPromptList(int selectRow = -1);
    void loadPromptToForm(int row);
    void saveFormToCurrentPrompt();
    void addPrompt();
    void deletePrompt();
    void resetBuiltInPrompts();

    void updateProxyFieldsEnabled();
    void saveProxyAndGlobalFields();
    AiProfile currentEditingProfile() const;
    AiProxyConfig currentEditingProxy() const;
};
