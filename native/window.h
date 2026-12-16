#pragma once
#include "editor.h"
#include "storage.h"
#include "theme.h"
#include "ai_types.h"
#include <QtConcurrent>
#include <atomic>
#include <memory>
class FindDialog;
class FlowPreview;
class AiClient;
class AiPanel;

struct NoteTab {
    QWidget *widget = nullptr;
    NoteEditor *rich = nullptr;
    TextEditor *plain = nullptr;
    QString path;
    QString sourcePath;
    QString newline = QStringLiteral("\n");
    bool bom = false;
    Storage::Snapshot disk;
    Storage::Snapshot layoutDisk;
    bool markdownSource = false;
    bool draft = false;
    bool deferred = false;
    int mode = -1;
    int cursorPosition = 0, scrollPosition = 0;
    QByteArray encode(QString content) const {
        if(newline==QStringLiteral("\r\n"))content.replace(QStringLiteral("\n"),newline);
        auto bytes=content.toUtf8();
        if(bom)bytes.prepend("\xef\xbb\xbf");
        return bytes;
    }
    bool layoutDirty = false;
    bool autoSavePaused = false;
    QString suggestedFolder;
    QJsonObject importOrigin;
    QTimer *saveTimer = nullptr;
    QTextDocument *document() const { return rich ? rich->document() : plain->document(); }
};

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &rootOverride = {}, bool isolated = false);
    ~MainWindow() override;
    bool openFile(const QString &path);
    bool saveCurrent();
    bool saveTab(NoteTab *note, bool interactive = true);
    NoteTab *current() const;
    void newNote(bool plain, bool temporary = true);
    bool moveFile(const QString &source, const QString &folder);
    bool trashPath(const QString &path);
    QString libraryRoot() const { return root; }
    QTabWidget *tabWidget() const { return tabs; }
    bool workspaceReady() const { return !root.isEmpty(); }
    void applyTheme(Theme::Mode mode);
    void toggleTheme();
    void setAiConfigDirectory(const QString &dir);
    AiConfig currentAiConfig() const { return aiConfig; }
    AiPanel *aiPanel() const { return aiSidebar; }
    void openAiSettings(int initialTab = 0);
    void runAiOnSelection(const AiPromptTemplate &tpl);
    void aiGenerateFlowchart(const QString &initialDescription = {});
    void aiFixFlowchart(int index, const QString &source, const QString &error, const QString &noteName);
signals:
    void workspaceChanged(const QString &root);
protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
private:
    QString root;
    bool isolated = false;
    bool changingWorkspace = false;
    bool centeredLayout = false;
    bool wordWrap = true;
    QFileSystemModel *files = nullptr;
    QTreeView *tree = nullptr;
    QTabWidget *tabs = nullptr;
    QToolButton *moreTabs = nullptr;
    QToolButton *themeToggle = nullptr;
    QAction *sidebarAction = nullptr;
    QAction *outlineAction = nullptr;
    QAction *aiAction = nullptr;
    QAction *focusAction = nullptr;
    QToolButton *exitFocus = nullptr;
    QWidget *outlineSidebar = nullptr;
    AiPanel *aiSidebar = nullptr;
    QString aiConfigDir;
    AiConfig aiConfig;
    AiClient *flowAiClient = nullptr;
    QMenu *bubbleAiMenu = nullptr;
    QToolButton *bubbleAiBtn = nullptr;
    void setupAiPanel();
    void rebuildBubbleAiMenu();
    void runCustomAiOnSelection();
    void insertAiTextAtCursor(const QString &text, bool replaceSelection = false);
    void createTempNoteWithAiText(const QString &text);
    QTreeWidget *outlineTree = nullptr;
    QLineEdit *outlineFilter = nullptr;
    QLabel *outlineCount = nullptr;
    QLabel *outlineEmpty = nullptr;
    QToolButton *outlineSortBtn = nullptr;
    bool outlineReverse = true;
    void updateChrome();
    void refreshOutline();
    void filterOutline();
    void jumpToOutlineItem(QTreeWidgetItem *item);
    void insertDateSeparator();
    void insertTimestamp();
    void insertSectionSeparator();
    QToolButton *bulletListButton = nullptr;
    QToolButton *numberListButton = nullptr;
    QToolButton *checkListButton = nullptr;
    QMenu *bulletPopupMenu = nullptr;
    QMenu *numberPopupMenu = nullptr;
    QFrame *selectionBubble = nullptr;
    QToolButton *bubbleBoldBtn = nullptr;
    QToolButton *bubbleItalicBtn = nullptr;
    QFrame *bubbleRichSep = nullptr;
    QTimer bubbleTimer;
    QMap<NoteListStyle, QAction*> listStyleActions;
    QAction *lightThemeAction = nullptr;
    QAction *darkThemeAction = nullptr;
    QAction *centerLayoutAction = nullptr;
    QAction *wordWrapAction = nullptr;
    QFrame *tabListPopup = nullptr;
    QListWidget *openTabsList = nullptr;
    QLineEdit *openTabsFilter = nullptr;
    QLabel *openTabsCount = nullptr;
    QSplitter *splitter = nullptr;
    QLabel *state = nullptr;
    QLabel *position = nullptr;
    QLabel *objectInfo = nullptr;
    QLineEdit *search = nullptr;
    QListWidget *results = nullptr;
    QToolBar *objects = nullptr;
    QToolBar *images = nullptr;
    QSpinBox *rowHeight = nullptr;
    QSpinBox *columnWidth = nullptr;
    QSpinBox *imageWidthBox = nullptr;
    struct SearchHit {QString path,preview;};
    QFutureWatcher<QList<SearchHit>> *searchJob = nullptr;
    std::shared_ptr<std::atomic_bool> searchCancel;
    QTimer searchTimer;
    QHash<QWidget*,NoteTab*> notes;
    std::unique_ptr<QLockFile> workspaceLock;
    void hideInternalEntries(const QModelIndex &parent);
    void toggleCenteredLayout();
    void applyWordWrap(bool enabled);
    void applyList(NoteListStyle style);
    void insertQuickList(NoteListStyle style, int count = 3);
    void adjustListIndent(int delta);
    void updateListActions();
    void ensureSelectionBubble();
    void updateSelectionBubble();
    bool setRoot(const QString &folder);
    void restoreWorkspace();
    void chooseRoot();
    void chooseFile();
    void setupActions();
    void insertCodeBlock(const QString &language = {});
    void insertFlowchart();
    void showFlowPreview();
    void refreshFlowPreview();
    void activateFlowAtCursor();
    void applyFlowEdit(int index,const QString &expected,const QString &replacement,const QString &noteName);
    FlowPreview *flowPreview = nullptr;
    QDockWidget *flowDock = nullptr;
    QTimer flowTimer;
    QTimer flowCursorTimer;
    bool flowApplying=false;
    void insertAlert(const QString &type);
    void showTabList();
    void refreshTabList();
    void updateStatus();
    void updateObjects();
    void renameCurrent();
    bool saveAs();
    bool resolveConflict(NoteTab *note);
    bool loadEditor(const QString &path,NoteTab *replace=nullptr,int mode=-1);
    void installTab(NoteTab *note,int index);
    void activateTab();
    void selectCurrentFile();
    void toggleSource();
    void restorePosition(NoteTab *note);
    void showNavigator(bool outline);
    void copyCode();
    void showHistory();
    void jumpToResult(QListWidgetItem *item);
    QAction *sourceAction=nullptr;
    QStringList recentClosed,favorites;
    bool saveCopy(NoteTab *note, const QString &destination, bool adopt);
    void updateTab(NoteTab *note);
    void fileContextMenu(const QPoint &point);
    void exportWord();
    void createFolder();
    void trashCurrent();
    void closeTab(int index);
    void remember();
    FindDialog *findDialog = nullptr;
    void openFind(bool replace = false);
    void findNext(bool backwards = false);
    void runSearch();
    void report(const QString &message);
    QAction *action(QMenu *menu, const QString &name, const QKeySequence &shortcut, std::function<void()> callback);
};
