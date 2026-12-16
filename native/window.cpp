#include "window.h"
#include "history.h"
#include "docx.h"
#include "finddialog.h"
#include "filetree.h"
#include "flowpreview.h"
#include "ai_client.h"
#include "ai_panel.h"
#include "theme.h"
#include "notebooktabs.h"
namespace {
QString t(const char *s) { return QString::fromUtf8(s); }
QString querySnippet(const QString &path, const QString &query, const std::atomic_bool &cancelled) {
    QFile file(path);
    const qint64 totalSize = file.size();
    if (totalSize <= 0 || totalSize > 50 * 1024 * 1024 || !file.open(QIODevice::ReadOnly)) return {};
    constexpr qint64 chunkSize = 256 * 1024;
    auto snippet=[&](const QString &text){
        const auto at=text.indexOf(query,0,Qt::CaseInsensitive);
        if(at<0)return QString();
        const auto start=qMax<qsizetype>(0,at-16);
        return (start?t("…"):QString())+text.mid(start,72).simplified();
    };
    if(totalSize<=chunkSize)return snippet(QString::fromUtf8(file.readAll()));
    const qsizetype minOverlap = qMax<qsizetype>(64, query.toUtf8().size() * 4);
    QByteArray tail;
    while (!file.atEnd()) {
        if (cancelled.load(std::memory_order_relaxed)) return {};
        const QByteArray chunk = file.read(chunkSize);
        if (chunk.isEmpty()) break;
        QByteArray combined = tail + chunk;
        qsizetype safeEnd = combined.size();
        if (!file.atEnd()) {
            while (safeEnd > tail.size() && (static_cast<unsigned char>(combined[safeEnd - 1]) & 0xC0) == 0x80) --safeEnd;
            if (safeEnd > tail.size() && static_cast<unsigned char>(combined[safeEnd - 1]) >= 0xC0) --safeEnd;
        }
        if(auto match=snippet(QString::fromUtf8(combined.constData(),safeEnd));!match.isEmpty())return match;
        if (file.atEnd()) break;
        qsizetype keepFrom = qMax<qsizetype>(0, safeEnd - minOverlap);
        while (keepFrom > 0 && (static_cast<unsigned char>(combined[keepFrom]) & 0xC0) == 0x80) --keepFrom;
        tail = combined.mid(keepFrom);
    }
    return {};
}
}

MainWindow::MainWindow(const QString &rootOverride,bool isolatedMode) : isolated(isolatedMode) {
    Theme::ensureInitialized();
    setObjectName(t("mainWindow"));setWindowTitle(t("nodepad+++"));resize(1300,850);
    setWindowIcon(QIcon(QDir(QCoreApplication::applicationDirPath()).filePath(t("icon.ico"))));
    splitter=new QSplitter;splitter->setHandleWidth(5);splitter->setChildrenCollapsible(false);
    auto sidebar=new QWidget;sidebar->setObjectName(t("workspaceSidebar"));sidebar->setMinimumWidth(180);
    auto outerSide=new QVBoxLayout(sidebar);outerSide->setContentsMargins(6,2,0,2);outerSide->setSpacing(0);
    auto sideCard=new QFrame;sideCard->setObjectName(t("sidebarCard"));
    auto sideLayout=new QVBoxLayout(sideCard);sideLayout->setContentsMargins(7,3,7,4);sideLayout->setSpacing(4);
    outerSide->addWidget(sideCard,1);
    auto headerRow=new QHBoxLayout;headerRow->setContentsMargins(0,0,0,0);headerRow->setSpacing(6);
    auto switchWorkspace=new QToolButton;
    switchWorkspace->setObjectName(t("switchWorkspace"));
    switchWorkspace->setIcon(Theme::icon(t("folder")));
    switchWorkspace->setToolTip(t("切换工作区  Ctrl+Shift+O"));
    switchWorkspace->setFixedSize(25,25);
    connect(switchWorkspace,&QToolButton::clicked,this,[this]{chooseRoot();});
    headerRow->addWidget(switchWorkspace);
    auto workspaceName=new QLabel;
    workspaceName->setObjectName(t("workspaceName"));
    workspaceName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    headerRow->addWidget(workspaceName,1);
    auto sideNewTxt=new QToolButton;
    sideNewTxt->setObjectName(t("newTextButton"));
    sideNewTxt->setIcon(Theme::icon(t("plus")));
    sideNewTxt->setText(t("TXT"));
    sideNewTxt->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    sideNewTxt->setToolTip(t("新建纯文本文件  Ctrl+Shift+N"));
    connect(sideNewTxt,&QToolButton::clicked,this,[this]{newNote(true);});
    headerRow->addWidget(sideNewTxt);
    sideLayout->addLayout(headerRow);
    search=new QLineEdit;search->setObjectName(t("workspaceSearch"));search->setPlaceholderText(t("搜索笔记  Ctrl+K"));search->addAction(Theme::icon(t("搜索")),QLineEdit::LeadingPosition);search->setClearButtonEnabled(true);sideLayout->addWidget(search);
    auto fileTree=new FileTree;tree=fileTree;tree->setObjectName(t("fileTree"));tree->setAcceptDrops(true);tree->setDropIndicatorShown(true);fileTree->moveFile=[this](const QString &source,const QString &folder){return moveFile(source,folder);};tree->setContextMenuPolicy(Qt::CustomContextMenu);connect(tree,&QTreeView::customContextMenuRequested,this,&MainWindow::fileContextMenu);
    tree->setHeaderHidden(true);tree->setEditTriggers(QAbstractItemView::NoEditTriggers);tree->setUniformRowHeights(true);tree->setIndentation(15);tree->setTextElideMode(Qt::ElideMiddle);
    files=new QFileSystemModel(this);files->setIconProvider(Theme::fileIcons());files->setReadOnly(true);files->setFilter(QDir::AllDirs|QDir::Files|QDir::NoDotAndDotDot);
    files->setNameFilters({t("*.html"),t("*.htm"),t("*.md"),t("*.txt")});files->setNameFilterDisables(false);tree->setModel(files);for(int i=1;i<4;++i)tree->hideColumn(i);
    connect(files,&QFileSystemModel::directoryLoaded,this,[this](const QString &loadedPath){
        hideInternalEntries(files->index(loadedPath));
        if(auto n=current();n&&QFileInfo(n->path).absolutePath()==loadedPath)selectCurrentFile();
    });
    connect(files,&QFileSystemModel::rowsInserted,this,[this](const QModelIndex &parent,int,int){hideInternalEntries(parent);});
    sideLayout->addWidget(tree,1);results=new QListWidget;results->hide();sideLayout->addWidget(results,1);
    tabs=new NotebookTabs;tabs->setObjectName(t("noteTabs"));tabs->setTabsClosable(true);tabs->setMovable(true);tabs->setElideMode(Qt::ElideMiddle);
    moreTabs=new QToolButton;moreTabs->setObjectName(t("moreTabsButton"));moreTabs->setText(t("⋯"));moreTabs->setToolTip(t("已打开文件列表"));moreTabs->setFixedSize(27,26);
    auto corner=new QWidget;auto controls=new QHBoxLayout(corner);
    controls->setContentsMargins(3,0,0,0);controls->setSpacing(2);
    exitFocus=new QToolButton;exitFocus->setText(t("退出专注  F11"));exitFocus->hide();
    controls->addWidget(exitFocus);controls->addWidget(moreTabs);
    tabs->setCornerWidget(corner,Qt::TopRightCorner);
    connect(moreTabs,&QToolButton::clicked,this,&MainWindow::showTabList);
    connect(tabs->tabBar(),&QTabBar::tabMoved,this,[this]{remember();});
    tabs->installEventFilter(this);tabs->tabBar()->installEventFilter(this);
    auto editorWorkspace=new QWidget;editorWorkspace->setObjectName(t("editorWorkspace"));
    auto editorLayout=new QVBoxLayout(editorWorkspace);editorLayout->setContentsMargins(0,2,6,2);editorLayout->setSpacing(0);editorLayout->addWidget(tabs,1);

    outlineSidebar=new QWidget;outlineSidebar->setObjectName(t("outlineSidebar"));outlineSidebar->setMinimumWidth(200);
    auto outerOutline=new QVBoxLayout(outlineSidebar);outerOutline->setContentsMargins(0,2,6,2);outerOutline->setSpacing(0);
    auto outlineCard=new QFrame;outlineCard->setObjectName(t("outlineCard"));
    auto outlineLayout=new QVBoxLayout(outlineCard);outlineLayout->setContentsMargins(7,5,7,5);outlineLayout->setSpacing(5);
    outerOutline->addWidget(outlineCard,1);
    auto outlineHeader=new QHBoxLayout;outlineHeader->setContentsMargins(2,0,0,0);outlineHeader->setSpacing(3);
    auto outlineTitle=new QLabel(t("文档目录"));outlineTitle->setObjectName(t("outlineTitle"));
    outlineCount=new QLabel(t("0 项"));outlineCount->setObjectName(t("outlineCount"));
    outlineHeader->addWidget(outlineTitle);outlineHeader->addWidget(outlineCount);outlineHeader->addStretch(1);
    auto makeOutlineBtn=[&](const QString &obj,const QString &iconKey,const QString &tip,bool checkable=false){
        auto b=new QToolButton;b->setObjectName(obj);b->setIcon(Theme::icon(iconKey));b->setToolTip(tip);b->setFixedSize(24,24);b->setCheckable(checkable);outlineHeader->addWidget(b);return b;
    };
    auto outlineDateBtn=makeOutlineBtn(t("outlineInsertDate"),t("calendar"),t("插入今日日期分隔线  Ctrl+Shift+D"));
    connect(outlineDateBtn,&QToolButton::clicked,this,&MainWindow::insertDateSeparator);
    outlineSortBtn=makeOutlineBtn(t("outlineSort"),t("sort"),t("当前：最新优先 · 点击切换为文档正序"),true);
    outlineSortBtn->setChecked(outlineReverse);
    connect(outlineSortBtn,&QToolButton::toggled,this,[this](bool checked){
        outlineReverse=checked;
        outlineSortBtn->setToolTip(checked?t("当前：最新优先 · 点击切换为文档正序"):t("当前：文档正序 · 点击切换为最新优先"));
        refreshOutline();remember();
    });
    auto outlineRefreshBtn=makeOutlineBtn(t("outlineRefresh"),t("refresh"),t("重新汇总当前文件目录"));
    connect(outlineRefreshBtn,&QToolButton::clicked,this,&MainWindow::refreshOutline);
    auto outlineCloseBtn=makeOutlineBtn(t("outlineClose"),t("关闭"),t("关闭目录面板  Ctrl+Shift+I"));
    connect(outlineCloseBtn,&QToolButton::clicked,this,[this]{if(outlineAction)outlineAction->setChecked(false);});
    outlineLayout->addLayout(outlineHeader);
    outlineFilter=new QLineEdit;outlineFilter->setObjectName(t("outlineFilter"));outlineFilter->setPlaceholderText(t("筛选日期或标题…"));
    outlineFilter->addAction(Theme::icon(t("搜索")),QLineEdit::LeadingPosition);outlineFilter->setClearButtonEnabled(true);
    connect(outlineFilter,&QLineEdit::textChanged,this,&MainWindow::filterOutline);
    outlineLayout->addWidget(outlineFilter);
    outlineTree=new QTreeWidget;outlineTree->setObjectName(t("outlineTree"));
    outlineTree->setColumnCount(2);outlineTree->setHeaderHidden(true);outlineTree->setRootIsDecorated(true);
    outlineTree->setUniformRowHeights(true);outlineTree->setIndentation(14);outlineTree->setTextElideMode(Qt::ElideRight);
    outlineTree->header()->setStretchLastSection(false);
    outlineTree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    outlineTree->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    connect(outlineTree,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem *item,int){jumpToOutlineItem(item);});
    connect(outlineTree,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item,int){jumpToOutlineItem(item);});
    outlineLayout->addWidget(outlineTree,1);
    outlineEmpty=new QLabel(t("当前文件暂无目录\n可右键“插入日期分隔线”或“小节分隔线”"));
    outlineEmpty->setObjectName(t("outlineEmpty"));outlineEmpty->setAlignment(Qt::AlignCenter);outlineEmpty->setWordWrap(true);outlineEmpty->hide();
    outlineLayout->addWidget(outlineEmpty,1);
    outlineSidebar->hide();
    setupAiPanel();

    splitter->addWidget(sidebar);splitter->addWidget(editorWorkspace);splitter->addWidget(outlineSidebar);splitter->addWidget(aiSidebar);splitter->setSizes({244,1056,256,340});splitter->setStretchFactor(1,1);setCentralWidget(splitter);
    state=new QLabel(t("已就绪"));state->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);position=new QLabel;statusBar()->addWidget(state,1);statusBar()->addPermanentWidget(position);
    installEventFilter(this);
    bubbleTimer.setSingleShot(true);bubbleTimer.setInterval(45);connect(&bubbleTimer,&QTimer::timeout,this,&MainWindow::updateSelectionBubble);
    setupActions();
    flowTimer.setSingleShot(true);flowTimer.setInterval(450);connect(&flowTimer,&QTimer::timeout,this,&MainWindow::refreshFlowPreview);
    flowCursorTimer.setSingleShot(true);flowCursorTimer.setInterval(0);connect(&flowCursorTimer,&QTimer::timeout,this,&MainWindow::activateFlowAtCursor);
    connect(tree,&QTreeView::clicked,this,[this](const QModelIndex &index){if(!files->isDir(index))openFile(files->filePath(index));});
    connect(results,&QListWidget::itemClicked,this,&MainWindow::jumpToResult);
    connect(tabs,&QTabWidget::tabCloseRequested,this,&MainWindow::closeTab);
    connect(tabs,&QTabWidget::currentChanged,this,&MainWindow::activateTab);
    connect(tabs->tabBar(),&QTabBar::tabBarDoubleClicked,this,[this](int index){if(index>=0){tabs->setCurrentIndex(index);renameCurrent();}});
    searchTimer.setSingleShot(true);searchTimer.setInterval(250);
    connect(search,&QLineEdit::textChanged,this,[this]{if(searchCancel)searchCancel->store(true,std::memory_order_relaxed);searchTimer.setInterval(250);searchTimer.start();});
    connect(&searchTimer,&QTimer::timeout,this,&MainWindow::runSearch);
    searchJob=new QFutureWatcher<QList<SearchHit>>(this);connect(searchJob,&QFutureWatcher<QList<SearchHit>>::finished,this,[this]{
        if(searchJob->property("query").toString()!=search->text()||searchJob->property("root").toString()!=root){searchTimer.setInterval(30);searchTimer.start();return;}
        results->clear();
        for(const auto &hit:searchJob->result()){
            auto label=QDir(root).relativeFilePath(hit.path);
            if(!hit.preview.isEmpty())label+=u'\n'+hit.preview;
            auto item=new QListWidgetItem(label,results);
            item->setData(Qt::UserRole,hit.path);
            item->setData(Qt::UserRole+1,search->text().trimmed());
            item->setToolTip(label+u'\n'+QDir::toNativeSeparators(hit.path));
        }
        state->setText(t("找到 %1 个文件").arg(results->count()));
    });
    if(!rootOverride.isEmpty()&&setRoot(rootOverride))restoreWorkspace();
    updateObjects();
}
MainWindow::~MainWindow() {
    // Signal cancellation first so any in-flight file scan exits immediately.
    if(flowAiClient)flowAiClient->cancel();
    if(searchCancel)searchCancel->store(true,std::memory_order_relaxed);
    if(searchJob&&searchJob->isRunning())searchJob->waitForFinished();
    qDeleteAll(notes);
}

QAction *MainWindow::action(QMenu *menu,const QString &name,const QKeySequence &shortcut,std::function<void()> callback) {
    auto a=menu->addAction(Theme::icon(name),name);if(!shortcut.isEmpty())a->setShortcut(shortcut);connect(a,&QAction::triggered,this,[callback]{callback();});return a;
}
void MainWindow::setupActions() {
    auto header=new QWidget;
    header->setObjectName(t("commandHeader"));
    auto row=new QHBoxLayout(header);
    row->setContentsMargins(6,3,6,3);row->setSpacing(3);
    auto menus=new QMenuBar;
    menus->setObjectName(t("mainMenu"));
    menus->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    auto addMenu=[this,menus](const QString &label,Qt::Key key){
        auto menu=menus->addMenu(label);
        new QShortcut(QKeySequence(Qt::AltModifier|key),this,[menus,menu]{
            if(menus->isVisible())menus->setActiveAction(menu->menuAction());
        });
        return menu;
    };
    auto file=addMenu(t("文件"),Qt::Key_F);
    auto edit=addMenu(t("编辑"),Qt::Key_E);
    auto view=addMenu(t("视图"),Qt::Key_V);
    auto insert=addMenu(t("插入"),Qt::Key_I);
    auto help=addMenu(t("帮助"),Qt::Key_H);
    row->addWidget(menus);
    auto divider=new QFrame;divider->setObjectName(t("headerDivider"));divider->setFixedSize(1,17);
    row->addWidget(divider);
    auto bar=new QToolBar(t("常用"));
    bar->setObjectName(t("mainTools"));bar->setMovable(false);
    bar->setIconSize(QSize(17,17));bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    row->addWidget(bar,1);
    bar->installEventFilter(this);
    setMenuWidget(header);
    bar->addAction(action(file,t("＋ 新建图文笔记"),QKeySequence::New,[this]{newNote(false);}));
    action(file,t("新建文本文件"),QKeySequence(t("Ctrl+Shift+N")),[this]{newNote(true);});
    action(file,t("切换工作区…"),QKeySequence(t("Ctrl+Shift+O")),[this]{chooseRoot();});
    action(file,t("收藏或取消收藏"),QKeySequence(t("Ctrl+D")),[this]{
        auto n=current();if(!n)return;
        if(n->draft||!QFileInfo::exists(n->path)){state->setText(t("保存到正式目录后即可收藏"));return;}
        const auto path=QDir(root).relativeFilePath(n->path);
        if(favorites.removeAll(path))state->setText(t("已取消收藏"));
        else{favorites.prepend(path);state->setText(t("已置顶到快速打开列表 · Ctrl+P"));}
        remember();
    });
    action(file,t("快速打开…"),QKeySequence(t("Ctrl+P")),[this]{showNavigator(false);});
    action(file,t("重新打开关闭的标签"),QKeySequence(t("Ctrl+Alt+T")),[this]{
        while(!recentClosed.isEmpty())if(openFile(recentClosed.takeFirst()))return;
        state->setText(t("没有可恢复的标签"));
    });
    action(file,t("本地历史版本…"),QKeySequence(t("Ctrl+Alt+H")),[this]{showHistory();});
    action(file,t("打开文件…"),QKeySequence::Open,[this]{chooseFile();});
    bar->addAction(action(file,t("保存"),QKeySequence::Save,[this]{saveCurrent();}));
    action(file,t("另存为…"),QKeySequence::SaveAs,[this]{saveAs();});
    auto word=action(file,t("导出 Word（.docx）…"),QKeySequence(t("Ctrl+Shift+W")),[this]{exportWord();});
    bar->addAction(word);
    action(file,t("重命名"),QKeySequence(t("F2")),[this]{renameCurrent();});
    action(file,t("新建文件夹"),{},[this]{createFolder();});
    action(file,t("移到回收站"),{},[this]{trashCurrent();});
    action(file,t("打开回收站"),{},[this]{const auto folder=QDir(root).filePath(t(".nodepad/trash"));if(!root.isEmpty()&&Storage::withinWorkspace(root,folder)&&QDir().mkpath(folder))QDesktopServices::openUrl(QUrl::fromLocalFile(folder));});
    action(file,t("关闭标签"),QKeySequence::Close,[this]{closeTab(tabs->currentIndex());});
    action(file,t("退出"),QKeySequence::Quit,[this]{close();});
    bar->addSeparator();
    bar->addAction(action(edit,t("撤销"),QKeySequence::Undo,[this]{auto n=current();if(n){if(n->rich){n->rich->clearObjects();n->rich->undo();}else n->plain->undo();}}));
    bar->addAction(action(edit,t("重做"),QKeySequence::Redo,[this]{auto n=current();if(n){if(n->rich){n->rich->clearObjects();n->rich->redo();}else n->plain->redo();}}));
    for(auto pair:QList<QPair<QString,QKeySequence>>{{t("剪切"),QKeySequence::Cut},{t("复制"),QKeySequence::Copy},{t("粘贴"),QKeySequence::Paste},{t("全选"),QKeySequence::SelectAll}}) {
        action(edit,pair.first,pair.second,[this,name=pair.first]{auto n=current();if(!n)return;if(name==t("复制")&&n->rich&&n->rich->copyCells())return;QObject *w=n->widget;const char *method=name==t("剪切")?"cut":name==t("复制")?"copy":name==t("粘贴")?"paste":"selectAll";QMetaObject::invokeMethod(w,method);});
    }
    action(edit,t("查找…"),QKeySequence::Find,[this]{openFind();});
    action(edit,t("替换…"),QKeySequence(t("Ctrl+H")),[this]{openFind(true);});
    action(edit,t("查找下一个"),QKeySequence::FindNext,[this]{findNext();});
    action(edit,t("查找上一个"),QKeySequence::FindPrevious,[this]{findNext(true);});
    action(edit,t("搜索笔记库"),QKeySequence(t("Ctrl+K")),[this]{focusAction->setChecked(false);sidebarAction->setChecked(true);search->setFocus();search->selectAll();});
    bar->addSeparator();
    auto format=[this](bool bold){auto n=current();if(!n||!n->rich)return;QTextCharFormat f;if(bold)f.setFontWeight(n->rich->fontWeight()==QFont::Bold?QFont::Normal:QFont::Bold);else f.setFontItalic(!n->rich->fontItalic());n->rich->mergeCurrentCharFormat(f);n->rich->setFocus();};
    bar->addAction(action(edit,t("加粗"),QKeySequence::Bold,[format]{format(true);}));bar->addAction(action(edit,t("斜体"),QKeySequence::Italic,[format]{format(false);}));

    auto listMenu=insert->addMenu(Theme::icon(t("list-bullet")),t("项目符号与编号"));
    auto bulletPopup=new QMenu(this);bulletPopupMenu=bulletPopup;
    auto numberPopup=new QMenu(this);numberPopupMenu=numberPopup;
    auto addListStyle=[&](QMenu *popup,const QString &iconName,const QString &title,NoteListStyle st,const QKeySequence &sc=QKeySequence()){
        auto a=listMenu->addAction(iconName.isEmpty()?QIcon():Theme::icon(iconName),title);
        a->setCheckable(true);
        if(!sc.isEmpty())a->setShortcut(sc);
        connect(a,&QAction::triggered,this,[this,st]{applyList(st);});
        if(popup)popup->addAction(a);
        listStyleActions.insert(st,a);
        return a;
    };
    addListStyle(bulletPopup,t("list-bullet"),t("●  实心圆点"),NoteListStyle::Disc,QKeySequence(t("Ctrl+Shift+L")));
    addListStyle(bulletPopup,t("list-circle"),t("○  空心圆圈"),NoteListStyle::Circle);
    addListStyle(bulletPopup,t("list-square"),t("■  实心方块"),NoteListStyle::Square);
    listMenu->addSeparator();
    addListStyle(numberPopup,t("list-number"),t("1. 2. 3.  阿拉伯数字"),NoteListStyle::Decimal,QKeySequence(t("Ctrl+Shift+7")));
    addListStyle(numberPopup,{},t("a. b. c.  小写字母"),NoteListStyle::LowerAlpha);
    addListStyle(numberPopup,{},t("A. B. C.  大写字母"),NoteListStyle::UpperAlpha);
    addListStyle(numberPopup,{},t("i. ii. iii.  小写罗马数字"),NoteListStyle::LowerRoman);
    addListStyle(numberPopup,{},t("I. II. III.  大写罗马数字"),NoteListStyle::UpperRoman);
    listMenu->addSeparator();
    auto checkStyleAct=addListStyle(bulletPopup,t("list-check"),t("☑  待办复选列表"),NoteListStyle::Checklist,QKeySequence(t("Ctrl+Shift+C")));
    Q_UNUSED(checkStyleAct);
    listMenu->addSeparator();
    auto quickBullet3=listMenu->addAction(Theme::icon(t("plus")),t("直接新增 3 条圆点列表"));
    connect(quickBullet3,&QAction::triggered,this,[this]{insertQuickList(NoteListStyle::Disc,3);});
    auto quickNum3=listMenu->addAction(Theme::icon(t("plus")),t("直接新增 3 条数字列表 (1. 2. 3.)"));
    connect(quickNum3,&QAction::triggered,this,[this]{insertQuickList(NoteListStyle::Decimal,3);});
    auto quickAlpha3=listMenu->addAction(Theme::icon(t("plus")),t("直接新增 3 条字母列表 (a. b. c.)"));
    connect(quickAlpha3,&QAction::triggered,this,[this]{insertQuickList(NoteListStyle::LowerAlpha,3);});
    auto quickCheck3=listMenu->addAction(Theme::icon(t("plus")),t("直接新增 3 条待办清单"));
    connect(quickCheck3,&QAction::triggered,this,[this]{insertQuickList(NoteListStyle::Checklist,3);});
    bulletPopup->addSeparator();
    bulletPopup->addAction(quickBullet3);
    bulletPopup->addAction(quickCheck3);
    numberPopup->addSeparator();
    numberPopup->addAction(quickNum3);
    numberPopup->addAction(quickAlpha3);
    listMenu->addSeparator();
    auto toggleCheckAct=listMenu->addAction(t("切换当前待办完成状态"));
    connect(toggleCheckAct,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich){n->rich->toggleChecklistAtCursor();n->rich->setFocus();updateListActions();}});
    listMenu->addSeparator();
    auto indentMoreAct=listMenu->addAction(Theme::icon(t("indent-more")),t("增加列表缩进 (Tab)"));
    connect(indentMoreAct,&QAction::triggered,this,[this]{adjustListIndent(1);});
    auto indentLessAct=listMenu->addAction(Theme::icon(t("indent-less")),t("减少列表缩进 (Shift+Tab)"));
    connect(indentLessAct,&QAction::triggered,this,[this]{adjustListIndent(-1);});
    auto clearListAct=listMenu->addAction(Theme::icon(t("关闭")),t("取消列表"));
    connect(clearListAct,&QAction::triggered,this,[this]{applyList(NoteListStyle::None);});
    for(auto popup:{bulletPopup,numberPopup}){
        popup->addSeparator();
        popup->addAction(indentMoreAct);
        popup->addAction(indentLessAct);
        popup->addSeparator();
        popup->addAction(clearListAct);
    }

    bulletListButton=new QToolButton;bulletListButton->setObjectName(t("bulletListButton"));
    bulletListButton->setIcon(Theme::icon(t("list-bullet")));bulletListButton->setText(t("项目"));
    bulletListButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);bulletListButton->setCheckable(true);
    bulletListButton->setPopupMode(QToolButton::MenuButtonPopup);bulletListButton->setMenu(bulletPopup);
    bulletListButton->setToolTip(t("项目符号列表 (Ctrl+Shift+L) · 点击箭头选择圆点/空心圆/方块或直接新增多条"));
    connect(bulletListButton,&QToolButton::clicked,this,[this]{applyList(NoteListStyle::Disc);});
    bar->addWidget(bulletListButton);

    numberListButton=new QToolButton;numberListButton->setObjectName(t("numberListButton"));
    numberListButton->setIcon(Theme::icon(t("list-number")));numberListButton->setText(t("编号"));
    numberListButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);numberListButton->setCheckable(true);
    numberListButton->setPopupMode(QToolButton::MenuButtonPopup);numberListButton->setMenu(numberPopup);
    numberListButton->setToolTip(t("有序编号列表 (Ctrl+Shift+7) · 点击箭头选择 1. / a. / A. / i. / I. 或直接新增多条"));
    connect(numberListButton,&QToolButton::clicked,this,[this]{applyList(NoteListStyle::Decimal);});
    bar->addWidget(numberListButton);

    checkListButton=new QToolButton;checkListButton->setObjectName(t("checkListButton"));
    checkListButton->setIcon(Theme::icon(t("list-check")));checkListButton->setText(t("待办"));
    checkListButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);checkListButton->setCheckable(true);
    checkListButton->setToolTip(t("待办复选列表 (Ctrl+Shift+C) · 点击行首方框可勾选完成"));
    connect(checkListButton,&QToolButton::clicked,this,[this]{applyList(NoteListStyle::Checklist);});
    bar->addWidget(checkListButton);
    bar->addSeparator();

    bar->addAction(action(insert,t("图片…"),{},[this]{auto n=current();if(!n||!n->rich)return;auto path=Storage::chooseFile(this,t("插入图片"),root,{t("*.png"),t("*.jpg"),t("*.jpeg"),t("*.gif"),t("*.webp"),t("*.bmp")});if(!path.isEmpty())n->rich->insertImageFile(path);}));
    bar->addAction(action(insert,t("表格…"),{},[this]{auto n=current();if(!n||!n->rich)return;QDialog dialog(this);dialog.setWindowTitle(t("插入表格"));QFormLayout layout(&dialog);QSpinBox rows,cols;rows.setRange(1,100);rows.setValue(4);cols.setRange(1,30);cols.setValue(5);layout.addRow(t("行数"),&rows);layout.addRow(t("列数"),&cols);QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout.addRow(&buttons);connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()==QDialog::Accepted)n->rich->insertTable(rows.value(),cols.value());}));
    bar->addAction(action(insert,t("代码块"),QKeySequence(t("Ctrl+Shift+K")),[this]{insertCodeBlock();}));
    bar->addAction(action(insert,t("流程图"),{},[this]{insertFlowchart();}));
    insert->addSeparator();
    action(insert,t("日期分隔线"),QKeySequence(t("Ctrl+Shift+D")),[this]{insertDateSeparator();});
    action(insert,t("当前时间"),{},[this]{insertTimestamp();});
    action(insert,t("小节分隔线"),{},[this]{insertSectionSeparator();});
    action(edit,t("复制当前代码块"),QKeySequence(t("Ctrl+Alt+C")),[this]{copyCode();});
    sourceAction=action(view,t("Markdown 源码模式"),QKeySequence(t("Ctrl+/")),[this]{toggleSource();});
    sourceAction->setCheckable(true);sourceAction->setEnabled(false);
    action(view,t("快速大纲弹窗…"),QKeySequence(t("Ctrl+Alt+O")),[this]{showNavigator(true);});
    action(view,t("流程图预览"),QKeySequence(t("Ctrl+Shift+M")),[this]{showFlowPreview();});
    auto alerts=insert->addMenu(Theme::icon(t("警告框")),t("警告框"));for(const auto &pair:QList<QPair<QString,QString>>{{t("备注"),t("REMARK")},{t("提示"),t("NOTE")},{t("建议"),t("TIP")},{t("重要"),t("IMPORTANT")},{t("警告"),t("WARNING")},{t("危险"),t("CAUTION")}})action(alerts,pair.first,pair.second==t("WARNING")?QKeySequence(t("Ctrl+Shift+A")):QKeySequence(),[this,type=pair.second]{insertAlert(type);});
    auto alertButton=new QToolButton;alertButton->setIcon(Theme::icon(t("警告框")));alertButton->setToolTip(t("插入备注、提示、建议、重要、警告或危险框"));alertButton->setPopupMode(QToolButton::InstantPopup);alertButton->setMenu(alerts);bar->addWidget(alertButton);
    bar->addSeparator();
    centerLayoutAction=action(view,t("居中版心阅读"),QKeySequence(t("Ctrl+Shift+R")),[this]{toggleCenteredLayout();});
    centerLayoutAction->setCheckable(true);bar->addAction(centerLayoutAction);
    auto themeMenu=view->addMenu(Theme::icon(t("theme-dark")),t("外观主题"));
    auto themeGroup=new QActionGroup(this);themeGroup->setExclusive(true);
    lightThemeAction=themeMenu->addAction(Theme::icon(t("theme-light")),t("清朗亮系"));lightThemeAction->setCheckable(true);
    darkThemeAction=themeMenu->addAction(Theme::icon(t("theme-dark")),t("曜石暗系"));darkThemeAction->setCheckable(true);
    themeGroup->addAction(lightThemeAction);themeGroup->addAction(darkThemeAction);
    connect(lightThemeAction,&QAction::triggered,this,[this]{applyTheme(Theme::Mode::Light);});
    connect(darkThemeAction,&QAction::triggered,this,[this]{applyTheme(Theme::Mode::Dark);});
    themeMenu->addSeparator();
    auto toggleThemeAct=action(themeMenu,t("切换亮/暗主题"),QKeySequence(t("Ctrl+Shift+T")),[this]{toggleTheme();});
    toggleThemeAct->setObjectName(t("toggleThemeAction"));
    view->addSeparator();
    wordWrapAction=action(view,t("自动换行"),QKeySequence(t("Alt+Z")),[this]{applyWordWrap(!wordWrap);});
    wordWrapAction->setObjectName(t("wordWrapAction"));
    wordWrapAction->setCheckable(true);
    applyWordWrap(true);
    sidebarAction=view->addAction(Theme::icon(t("显示/隐藏文件树")),t("显示文件树"));
    sidebarAction->setShortcut(QKeySequence(t("Ctrl+Shift+E")));
    sidebarAction->setCheckable(true);sidebarAction->setChecked(true);
    connect(sidebarAction,&QAction::toggled,this,[this]{
        if(focusAction->isChecked()){
            QSignalBlocker guard(sidebarAction);
            sidebarAction->setChecked(true);
            focusAction->setChecked(false);
        }else updateChrome();
    });
    outlineAction=view->addAction(Theme::icon(t("outline")),t("显示文档目录"));
    outlineAction->setObjectName(t("outlinePanelAction"));
    outlineAction->setShortcut(QKeySequence(t("Ctrl+Shift+I")));
    outlineAction->setCheckable(true);outlineAction->setChecked(false);
    connect(outlineAction,&QAction::toggled,this,[this](bool checked){
        if(checked&&focusAction->isChecked()){
            QSignalBlocker guard(outlineAction);
            outlineAction->setChecked(true);
            focusAction->setChecked(false);
        } else updateChrome();
        if(checked)refreshOutline();
        remember();
    });
    aiAction=view->addAction(Theme::icon(t("ai")),t("显示 AI 助手"));
    aiAction->setObjectName(t("aiPanelAction"));
    aiAction->setShortcut(QKeySequence(t("Ctrl+Shift+Y")));
    aiAction->setCheckable(true);aiAction->setChecked(false);
    connect(aiAction,&QAction::toggled,this,[this](bool checked){
        if(checked&&focusAction->isChecked()){
            QSignalBlocker guard(aiAction);
            aiAction->setChecked(true);
            focusAction->setChecked(false);
        } else updateChrome();
        if(checked&&aiSidebar)aiSidebar->refreshContextHint();
        remember();
    });
    auto aiSubMenu=edit->addMenu(Theme::icon(t("ai")),t("AI 助手"));
    action(aiSubMenu,t("对选区运行自定义 AI 指令…"),QKeySequence(t("Ctrl+Shift+G")),[this]{runCustomAiOnSelection();});
    action(aiSubMenu,t("AI 生成 Mermaid 流程图…"),{},[this]{aiGenerateFlowchart();});
    aiSubMenu->addSeparator();
    action(aiSubMenu,t("AI 模型与 Prompt 设置…"),{},[this]{openAiSettings(0);});
    action(aiSubMenu,t("管理 Prompt 模板…"),{},[this]{openAiSettings(1);});
    focusAction=view->addAction(Theme::icon(t("focus")),t("专注编辑"));
    focusAction->setCheckable(true);focusAction->setShortcut(QKeySequence(t("F11")));
    connect(focusAction,&QAction::toggled,this,&MainWindow::updateChrome);
    connect(exitFocus,&QToolButton::clicked,focusAction,&QAction::trigger);
    for(auto a:{sidebarAction,outlineAction,aiAction,focusAction}){
        auto button=new QToolButton;button->setDefaultAction(a);
        button->setToolTip(a->text()+t("  ")+a->shortcut().toString());
        button->setFixedSize(28,27);
        row->addWidget(button);
    }
    action(view,t("放大"),QKeySequence::ZoomIn,[this]{auto n=current();if(n){if(n->rich)n->rich->zoomIn();else n->plain->zoomIn();}});
    action(view,t("缩小"),QKeySequence::ZoomOut,[this]{auto n=current();if(n){if(n->rich)n->rich->zoomOut();else n->plain->zoomOut();}});
    action(view,t("打开本地目录"),{},[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(root));});
    action(help,t("关于 nodepad+++"),{},[this]{QMessageBox::about(this,t("nodepad+++ 0.21.0"),t("C++ / Qt 原生本地笔记\n图文笔记：MD + .nodepad 统一辅助目录 + 布局文件\n旧 HTML 编辑后另存 MD 副本，原件保留。\n表格：拖动选择区域，Shift 连选，Ctrl 加选。\n边界可拖动；行高为最小高度，内容会自然撑开。\n截图保留原图；单击后拖动右下角缩放。\nQt 6.8.3，动态链接（LGPLv3）。"));});

    objects=addToolBar(t("表格操作"));objects->setObjectName(t("contextCardBar"));objects->setMovable(false);objects->setIconSize(QSize(16,16));
    objectInfo=new QLabel;objectInfo->setObjectName(t("contextBadge"));objects->addWidget(objectInfo);
    auto tableButton=[this](const QString &label,const QString &tip,std::function<void(NoteEditor*)> callback){auto a=objects->addAction(label);a->setToolTip(tip);connect(a,&QAction::triggered,this,[this,callback]{auto n=current();if(n&&n->rich){callback(n->rich);n->rich->setFocus();updateObjects();}});};
    tableButton(t("整行"),t("选中当前整行"),[](auto e){e->selectRows();});
    tableButton(t("整列"),t("选中当前整列"),[](auto e){e->selectColumns();});
    tableButton(t("全表"),t("全选整张表格"),[](auto e){e->selectTable();});
    objects->addSeparator();
    for(auto op:QList<QPair<QPair<QString,QString>,QString>>{{{t("+上行"),t("在上方插入行")},t("above")},{{t("+下行"),t("在下方插入行")},t("below")},{{t("−删行"),t("删除选中行")},t("rows")},{{t("+左列"),t("在左侧插入列")},t("left")},{{t("+右列"),t("在右侧插入列")},t("right")},{{t("−删列"),t("删除选中列")},t("columns")}})
        tableButton(op.first.first,op.first.second,[code=op.second](auto e){e->changeStructure(code);});
    objects->addSeparator();
    for(const auto &al:QList<QPair<QString,Qt::Alignment>>{{t("align-left"),Qt::AlignLeft},{t("align-center"),Qt::AlignHCenter},{t("align-right"),Qt::AlignRight}}){
        auto a=objects->addAction(Theme::icon(al.first),QString());
        a->setToolTip(al.second==Qt::AlignLeft?t("选区左对齐"):al.second==Qt::AlignHCenter?t("选区水平居中"):t("选区右对齐"));
        connect(a,&QAction::triggered,this,[this,alignVal=al.second]{if(auto n=current();n&&n->rich)n->rich->alignCells(alignVal);});
    }
    auto valign=new QComboBox;valign->addItems({t("顶部对齐"),t("垂直居中"),t("底部对齐")});valign->setToolTip(t("单元格垂直对齐"));objects->addWidget(valign);
    connect(valign,qOverload<int>(&QComboBox::activated),this,[this](int index){if(auto n=current();n&&n->rich)n->rich->verticalAlignCells(index==0?QTextCharFormat::AlignTop:index==1?QTextCharFormat::AlignMiddle:QTextCharFormat::AlignBottom);});
    objects->addSeparator();
    objects->addWidget(new QLabel(t(" 高 ")));rowHeight=new QSpinBox;rowHeight->setObjectName(t("rowHeight"));rowHeight->setRange(20,1500);rowHeight->setValue(32);rowHeight->setSuffix(t(" px"));objects->addWidget(rowHeight);
    connect(rowHeight,&QSpinBox::editingFinished,this,[this]{if(auto n=current();n&&n->rich&&n->rich->activeTable())n->rich->setSelectedRowHeight(rowHeight->value());});
    objects->addWidget(new QLabel(t(" 宽 ")));columnWidth=new QSpinBox;columnWidth->setRange(24,3000);columnWidth->setValue(150);columnWidth->setSuffix(t(" px"));objects->addWidget(columnWidth);
    connect(columnWidth,&QSpinBox::editingFinished,this,[this]{if(auto n=current();n&&n->rich&&n->rich->activeTable())n->rich->setSelectedColumnWidth(columnWidth->value());});
    auto applySize=objects->addAction(t("应用尺寸"));applySize->setToolTip(t("将行高和列宽应用到当前选中行列"));
    connect(applySize,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich){n->rich->setSelectedRowHeight(rowHeight->value());n->rich->setSelectedColumnWidth(columnWidth->value());}});
    auto moreTableMenu=new QMenu(this);
    auto padAction=moreTableMenu->addAction(t("设置单元格内边距…"));
    connect(padAction,&QAction::triggered,this,[this]{auto n=current();if(!n||!n->rich)return;bool ok=false;const int v=QInputDialog::getInt(this,t("单元格内边距"),t("内边距 (0-40 px)："),6,0,40,1,&ok);if(ok)n->rich->setSelectedPadding(v);});
    moreTableMenu->addSeparator();
    for(const auto &ta:QList<QPair<QString,Qt::Alignment>>{{t("整表靠左"),Qt::AlignLeft},{t("整表居中"),Qt::AlignHCenter},{t("整表靠右"),Qt::AlignRight}}){
        connect(moreTableMenu->addAction(ta.first),&QAction::triggered,this,[this,a=ta.second]{if(auto n=current();n&&n->rich)n->rich->alignTable(a);});
    }
    moreTableMenu->addSeparator();
    auto delTable=moreTableMenu->addAction(Theme::icon(t("删除")),t("删除整张表格"));
    connect(delTable,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich)n->rich->changeStructure(t("table"));});
    auto moreTableBtn=new QToolButton;moreTableBtn->setText(t("更多 ▾"));moreTableBtn->setPopupMode(QToolButton::InstantPopup);moreTableBtn->setMenu(moreTableMenu);objects->addWidget(moreTableBtn);

    images=addToolBar(t("图片尺寸"));images->setObjectName(t("contextCardBar"));images->setMovable(false);
    auto imageInfo=new QLabel;imageInfo->setObjectName(t("imageDisplayInfo"));
    images->addWidget(imageInfo);
    images->addWidget(new QLabel(t("  宽度 ")));imageWidthBox=new QSpinBox;imageWidthBox->setRange(16,10000);imageWidthBox->setSuffix(t(" px"));images->addWidget(imageWidthBox);
    auto resize=images->addAction(t("应用宽度"));connect(resize,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich)n->rich->setImageWidth(imageWidthBox->value());});
    images->addSeparator();
    auto actual=images->addAction(t("1:1 清晰显示"));actual->setToolTip(t("一个原图像素对应一个屏幕像素，避免屏幕缩放把截图放大"));connect(actual,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich)n->rich->setImagePixelActualSize();});
    auto original=images->addAction(t("恢复原始尺寸"));connect(original,&QAction::triggered,this,[this]{if(auto n=current();n&&n->rich)n->rich->restoreImageSize();});
    new QShortcut(QKeySequence(t("Ctrl+Tab")),this,[this]{if(tabs->count())tabs->setCurrentIndex((tabs->currentIndex()+1)%tabs->count());});
    for(auto a:bar->actions())if(auto button=qobject_cast<QToolButton*>(bar->widgetForAction(a))) {
        if(a->text().isEmpty())continue;
        if(a->shortcut()==QKeySequence::New){button->setText(t("新建"));button->setIcon(Theme::icon(t("新建笔记")));button->setObjectName(t("newNoteButton"));button->setToolTip(t("新建图文笔记  Ctrl+N"));}
        else if(a==word||a->shortcut()==QKeySequence::Save){
            button->setProperty("compactLabel",true);
            if(a==word)button->setText(t("导出"));
            button->setToolTip(a->text()+t("  ")+a->shortcut().toString());
        }
        else if(a->text()!=t("保存")){button->setToolButtonStyle(Qt::ToolButtonIconOnly);button->setToolTip(a->text()+(a->shortcut().isEmpty()?QString():t("  ")+a->shortcut().toString(QKeySequence::NativeText)));}
    }
    themeToggle=new QToolButton;
    themeToggle->setObjectName(t("themeToggleButton"));themeToggle->setFixedSize(28,27);
    connect(themeToggle,&QToolButton::clicked,this,&MainWindow::toggleTheme);
    row->addWidget(themeToggle);
    // Keep document shortcuts active when the header is hidden in focus mode.
    for(auto menu:menus->findChildren<QMenu*>())
        for(auto a:menu->actions())if(!a->shortcut().isEmpty())addAction(a);
    applyTheme(Theme::currentMode());
}

void MainWindow::updateChrome(){
    const bool focus=focusAction->isChecked();
    const bool sidebar=!focus&&sidebarAction->isChecked();
    const bool outline=!focus&&outlineAction&&outlineAction->isChecked();
    const bool ai=!focus&&aiAction&&aiAction->isChecked();
    menuWidget()->setVisible(!focus);
    statusBar()->setVisible(!focus);
    exitFocus->setVisible(focus);
    splitter->widget(0)->setVisible(sidebar);
    if(outlineSidebar)outlineSidebar->setVisible(outline);
    if(aiSidebar)aiSidebar->setVisible(ai);
    splitter->widget(1)->layout()->setContentsMargins(sidebar?0:6,2,(outline||ai)?0:6,2);
    updateObjects();
    if(auto n=current())n->widget->setFocus();
}
void MainWindow::hideInternalEntries(const QModelIndex &parent) {
    if(!files||!tree)return;
    const int count=files->rowCount(parent);
    for(int row=0;row<count;++row){
        const QModelIndex idx=files->index(row,0,parent);
        if(files->fileName(idx).startsWith(u'.'))tree->setRowHidden(row,parent,true);
    }
}
void MainWindow::toggleCenteredLayout() {
    centeredLayout=!centeredLayout;
    if(centerLayoutAction){QSignalBlocker b(centerLayoutAction);centerLayoutAction->setChecked(centeredLayout);}
    for(auto n:notes){
        if(n->rich)n->rich->setCenteredReading(centeredLayout);
        else if(n->plain)n->plain->setCenteredReading(centeredLayout);
    }
    remember();
}
void MainWindow::applyWordWrap(bool enabled) {
    wordWrap=enabled;
    if(wordWrapAction){
        QSignalBlocker b(wordWrapAction);
        wordWrapAction->setChecked(wordWrap);
        wordWrapAction->setIcon(wordWrap?Theme::icon(t("check")):QIcon());
    }
    for(auto n:notes){
        if(n->rich)n->rich->setWordWrapEnabled(wordWrap);
        else if(n->plain)n->plain->setWordWrapEnabled(wordWrap);
    }
    remember();
}
void MainWindow::applyList(NoteListStyle style) {
    auto n=current();if(!n)return;
    if(n->rich){
        n->rich->applyListStyle(style,true);
        n->rich->setFocus();
    } else if(n->plain){
        n->plain->applyListStyle(style,n->markdownSource);
        n->plain->setFocus();
    }
    updateListActions();
    if(selectionBubble&&selectionBubble->isVisible())bubbleTimer.start();
}
void MainWindow::insertQuickList(NoteListStyle style, int count) {
    auto n=current();if(!n)return;
    if(n->rich){
        n->rich->insertListItems(style,count);
        n->rich->setFocus();
    } else if(n->plain){
        n->plain->insertListItems(style,count,n->markdownSource);
        n->plain->setFocus();
    }
    updateListActions();
}
void MainWindow::ensureSelectionBubble() {
    if(selectionBubble)return;
    selectionBubble=new QFrame(this);
    selectionBubble->setObjectName(t("selectionBubbleBar"));
    selectionBubble->setAttribute(Qt::WA_StyledBackground,true);
    selectionBubble->setFocusPolicy(Qt::NoFocus);
    auto row=new QHBoxLayout(selectionBubble);
    row->setContentsMargins(6,4,6,4);
    row->setSpacing(3);
    auto makeSep=[&]{auto s=new QFrame;s->setObjectName(t("bubbleSep"));s->setFrameShape(QFrame::VLine);s->setFocusPolicy(Qt::NoFocus);row->addWidget(s);return s;};
    auto makeBtn=[&](const QString &obj,const QString &iconKey,const QString &label,const QString &tip,auto cb){
        auto b=new QToolButton;
        if(!obj.isEmpty())b->setObjectName(obj);
        b->setIcon(Theme::icon(iconKey));
        b->setIconSize(QSize(15,15));
        b->setFocusPolicy(Qt::NoFocus);
        if(!label.isEmpty()){b->setText(label);b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);}
        b->setToolTip(tip);
        connect(b,&QToolButton::clicked,this,cb);
        row->addWidget(b);
        return b;
    };
    bubbleBoldBtn=makeBtn(t("bubbleBoldBtn"),t("bold"),{},t("加粗 (Ctrl+B)"),[this]{if(auto n=current();n&&n->rich){QTextCharFormat f;f.setFontWeight(n->rich->fontWeight()==QFont::Bold?QFont::Normal:QFont::Bold);n->rich->mergeCurrentCharFormat(f);n->rich->setFocus();}});
    bubbleItalicBtn=makeBtn(t("bubbleItalicBtn"),t("italic"),{},t("斜体 (Ctrl+I)"),[this]{if(auto n=current();n&&n->rich){QTextCharFormat f;f.setFontItalic(!n->rich->fontItalic());n->rich->mergeCurrentCharFormat(f);n->rich->setFocus();}});
    bubbleRichSep=makeSep();

    auto bBullet=makeBtn(t("bubbleBulletBtn"),t("list-bullet"),t("项目"),t("转为圆点列表 · 点箭头切换圆圈/方块"),[this]{applyList(NoteListStyle::Disc);});
    bBullet->setPopupMode(QToolButton::MenuButtonPopup);
    bBullet->setMenu(bulletPopupMenu);

    auto bNum=makeBtn(t("bubbleNumberBtn"),t("list-number"),t("编号"),t("转为 1. 2. 3. 编号 · 点箭头切换字母/罗马"),[this]{applyList(NoteListStyle::Decimal);});
    bNum->setPopupMode(QToolButton::MenuButtonPopup);
    bNum->setMenu(numberPopupMenu);

    makeBtn(t("bubbleCheckBtn"),t("list-check"),t("待办"),t("转为待办复选清单"),[this]{applyList(NoteListStyle::Checklist);});
    makeSep();
    makeBtn(t("bubbleCodeBtn"),t("code"),{},t("转为代码块 (Ctrl+Shift+K)"),[this]{insertCodeBlock();if(selectionBubble)selectionBubble->hide();});
    makeSep();
    bubbleAiMenu=new QMenu(this);
    rebuildBubbleAiMenu();
    bubbleAiBtn=new QToolButton;
    bubbleAiBtn->setObjectName(t("bubbleAiBtn"));
    bubbleAiBtn->setIcon(Theme::icon(t("ai")));
    bubbleAiBtn->setIconSize(QSize(15,15));
    bubbleAiBtn->setText(t("AI"));
    bubbleAiBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bubbleAiBtn->setFocusPolicy(Qt::NoFocus);
    bubbleAiBtn->setPopupMode(QToolButton::InstantPopup);
    bubbleAiBtn->setMenu(bubbleAiMenu);
    bubbleAiBtn->setToolTip(t("AI 选区快捷处理（润色 / 精简 / 翻译 / 转表格 / 生成流程图）"));
    row->addWidget(bubbleAiBtn);
    selectionBubble->hide();
}
void MainWindow::updateSelectionBubble() {
    auto n=current();
    if(!n||!isVisible()||(findDialog&&findDialog->isVisible())||(QGuiApplication::mouseButtons()&Qt::LeftButton)){
        if(selectionBubble)selectionBubble->hide();
        return;
    }
    if(n->rich&&n->rich->selectedCells().size()>1){
        if(selectionBubble)selectionBubble->hide();
        return;
    }
    const QTextCursor cur=n->rich?n->rich->textCursor():n->plain->textCursor();
    if(!cur.hasSelection()){
        if(selectionBubble)selectionBubble->hide();
        return;
    }
    QString selText=cur.selectedText();
    selText.remove(QChar::ObjectReplacementCharacter).remove(QChar(0xfdd0)).remove(QChar(0xfdd1));
    if(selText.trimmed().isEmpty()){
        if(selectionBubble)selectionBubble->hide();
        return;
    }
    ensureSelectionBubble();
    const bool isRich=(n->rich!=nullptr);
    bubbleBoldBtn->setVisible(isRich);
    bubbleItalicBtn->setVisible(isRich);
    bubbleRichSep->setVisible(isRich);
    selectionBubble->adjustSize();

    QWidget *vp=n->rich?n->rich->viewport():n->plain->viewport();
    QTextCursor startCur(cur),endCur(cur);
    startCur.setPosition(cur.selectionStart());
    endCur.setPosition(cur.selectionEnd());
    const QRect r1=n->rich?n->rich->cursorRect(startCur):n->plain->cursorRect(startCur);
    const QRect r2=n->rich?n->rich->cursorRect(endCur):n->plain->cursorRect(endCur);
    const QPoint p1=vp->mapTo(this,r1.topLeft());
    const QPoint p2=vp->mapTo(this,r2.bottomRight());
    const QRect vpInWin(vp->mapTo(this,QPoint(0,0)),vp->size());

    const int topY=qMin(p1.y(),vp->mapTo(this,r2.topLeft()).y());
    const int botY=qMax(vp->mapTo(this,r1.bottomRight()).y(),p2.y());
    if(botY<vpInWin.top()||topY>vpInWin.bottom()){
        selectionBubble->hide();
        return;
    }
    const int centerX=(r1.top()==r2.top())?((p1.x()+p2.x())/2):(vpInWin.left()+qMin(220,vpInWin.width()/3));
    const int bw=selectionBubble->width(),bh=selectionBubble->height();
    const int x=qBound(vpInWin.left()+8,centerX-bw/2,qMax(vpInWin.left()+8,vpInWin.right()-bw-12));
    int y=topY-bh-10;
    if(y<qMax(44,vpInWin.top()+4))y=qMin(vpInWin.bottom()-bh-6,botY+10);
    selectionBubble->move(x,y);
    selectionBubble->show();
    selectionBubble->raise();
}
void MainWindow::adjustListIndent(int delta) {
    auto n=current();if(!n)return;
    if(n->rich){
        n->rich->indentList(delta);
        n->rich->setFocus();
    } else if(n->plain){
        n->plain->indentSelection(delta);
        n->plain->setFocus();
    }
    updateListActions();
}
void MainWindow::updateListActions() {
    auto n=current();
    const NoteListStyle st=(n&&n->rich)?n->rich->currentListStyle():NoteListStyle::None;
    for(auto it=listStyleActions.cbegin();it!=listStyleActions.cend();++it){
        QSignalBlocker b(it.value());
        it.value()->setChecked(it.key()==st);
    }
    if(bulletListButton){
        QSignalBlocker b(bulletListButton);
        const bool isBullet=(st==NoteListStyle::Disc||st==NoteListStyle::Circle||st==NoteListStyle::Square);
        bulletListButton->setChecked(isBullet);
        bulletListButton->setIcon(Theme::icon(st==NoteListStyle::Circle?t("list-circle"):st==NoteListStyle::Square?t("list-square"):t("list-bullet")));
    }
    if(numberListButton){
        QSignalBlocker b(numberListButton);
        const bool isOrdered=(st==NoteListStyle::Decimal||st==NoteListStyle::LowerAlpha||st==NoteListStyle::UpperAlpha||st==NoteListStyle::LowerRoman||st==NoteListStyle::UpperRoman);
        numberListButton->setChecked(isOrdered);
    }
    if(checkListButton){
        QSignalBlocker b(checkListButton);
        checkListButton->setChecked(st==NoteListStyle::Checklist);
    }
}
void MainWindow::toggleTheme() {
    applyTheme(Theme::isDark()?Theme::Mode::Light:Theme::Mode::Dark);
}
void MainWindow::applyTheme(Theme::Mode mode) {
    Theme::apply(mode);
    Theme::applyWindowFrame(this);
    const bool dark=Theme::isDark();
    if(lightThemeAction){QSignalBlocker b(lightThemeAction);lightThemeAction->setChecked(!dark);}
    if(darkThemeAction){QSignalBlocker b(darkThemeAction);darkThemeAction->setChecked(dark);}
    if(themeToggle){
        themeToggle->setIcon(Theme::icon(dark?t("theme-light"):t("theme-dark")));
        themeToggle->setText(dark?t(" 亮系"):t(" 暗系"));
        themeToggle->setToolTip(dark?t("当前：曜石暗系 · 点击切换清朗亮系 (Ctrl+Shift+T)"):t("当前：清朗亮系 · 点击切换曜石暗系 (Ctrl+Shift+T)"));
    }
    for(auto n:notes){
        if(n->rich)n->rich->refreshTheme();
        else if(n->plain)n->plain->refreshTheme();
        updateTab(n);
    }
    if(findDialog)findDialog->refreshTheme();
    if(flowPreview)flowPreview->refreshTheme();
    if(aiSidebar)aiSidebar->refreshTheme();
    if(outlineSidebar&&outlineSidebar->isVisible())refreshOutline();
    if(tree&&tree->viewport())tree->viewport()->update();
    if(tabs&&tabs->tabBar())tabs->tabBar()->update();
    remember();
}
NoteTab *MainWindow::current() const { auto n=notes.value(tabs->currentWidget());return n&&!n->deferred?n:nullptr; }
void MainWindow::report(const QString &message) { state->setText(message);QMessageBox::warning(this,t("nodepad+++"),message); }
bool MainWindow::setRoot(const QString &folder) {
    const QString selected=QFileInfo(folder).canonicalFilePath();
    if(selected.isEmpty()||!QFileInfo(selected).isDir()){report(t("请选择已存在的工作区文件夹。"));return false;}
    const auto meta=QDir(selected).filePath(t(".nodepad"));
    if(!Storage::withinWorkspace(selected,meta)||!Storage::withinWorkspace(selected,QDir(meta).filePath(t("state.ini")))||!Storage::withinWorkspace(selected,QDir(meta).filePath(t("workspace.lock")))||!Storage::withinWorkspace(selected,QDir(meta).filePath(t("settings")))||!QDir().mkpath(meta)){report(t("工作区状态目录无效或不可写。"));return false;}
    std::unique_ptr<QLockFile> next;
    if(!isolated){next=std::make_unique<QLockFile>(QDir(meta).filePath(t("workspace.lock")));if(!next->tryLock(0)){report(t("该工作区已被其他 nodepad+++ 窗口使用，或目录不可写。"));return false;}}
    if(searchCancel)searchCancel->store(true,std::memory_order_relaxed);
    favorites.clear();recentClosed.clear();search->clear();results->clear();
    workspaceLock=std::move(next);root=selected;Storage::useWorkspace(root);Storage::configureSettings(root);
    if(auto label=findChild<QLabel*>(t("workspaceName"))){label->setText(QFileInfo(root).fileName().isEmpty()?QDir::toNativeSeparators(root):QFileInfo(root).fileName());label->setToolTip(QDir::toNativeSeparators(root));}
    if(!isolated){QString organizeError;if(!Storage::organizeWorkspace(root,&organizeError))report(t("辅助目录整理未完成；原内容已保留，下次启动会重试。\n")+organizeError);}
    files->setRootPath(root);tree->setRootIndex(files->index(root));hideInternalEntries(files->index(root));tree->expandToDepth(0);setWindowTitle(t("nodepad+++"));emit workspaceChanged(root);return true;
}
void MainWindow::restoreWorkspace() {
    if(isolated||root.isEmpty())return;
    QSettings settings(QDir(root).filePath(t(".nodepad/state.ini")),QSettings::IniFormat);
    QScopedValueRollback<bool> guard(changingWorkspace,true);
    const QString savedTheme=settings.value(t("theme")).toString();
    if(savedTheme==t("dark"))applyTheme(Theme::Mode::Dark);
    else if(savedTheme==t("light"))applyTheme(Theme::Mode::Light);
    const bool savedCentered=settings.value(t("centeredLayout"),false).toBool();
    if(savedCentered!=centeredLayout)toggleCenteredLayout();
    applyWordWrap(settings.value(t("wordWrap"),true).toBool());
    favorites=settings.value(t("favorites")).toStringList();
    auto paths=settings.value(t("tabs")).toStringList();
    const auto drafts=QDir(root).filePath(t(".nodepad/drafts"));
    if(Storage::withinWorkspace(root,drafts)){for(const auto &name:QDir(drafts).entryList({t("*.md"),t("*.txt")},QDir::Files)) {const auto path=QDir(drafts).filePath(name);if(!paths.contains(path))paths.append(path);}}
    const auto draftFolders=settings.value(t("draftFolders")).toMap();
    restoreGeometry(settings.value(t("geometry")).toByteArray());
    const int sidebarWidth=settings.value(t("sidebarWidth"),244).toInt();
    const int outlineWidth=settings.value(t("outlineWidth"),256).toInt();
    const int aiWidth=settings.value(t("aiWidth"),340).toInt();
    outlineReverse=settings.value(t("outlineReverse"),true).toBool();
    if(outlineSortBtn){
        QSignalBlocker sb(outlineSortBtn);
        outlineSortBtn->setChecked(outlineReverse);
        outlineSortBtn->setToolTip(outlineReverse?t("当前：最新优先 · 点击切换为文档正序"):t("当前：文档正序 · 点击切换为最新优先"));
    }
    const bool sidebarVis=settings.value(t("sidebarVisible"),true).toBool();
    const bool outlineVis=settings.value(t("outlineVisible"),false).toBool();
    const bool aiVis=settings.value(t("aiVisible"),false).toBool();
    const int editorW=qMax(1,width()-(sidebarVis?sidebarWidth:0)-(outlineVis?outlineWidth:0)-(aiVis?aiWidth:0)-splitter->handleWidth()*3);
    splitter->setSizes({sidebarWidth,editorW,outlineWidth,aiWidth});
    sidebarAction->setChecked(sidebarVis);
    if(outlineAction)outlineAction->setChecked(outlineVis);
    if(aiAction)aiAction->setChecked(aiVis);
    const auto views=settings.value(t("views")).toMap();
    const auto active=settings.value(t("active")).toString();
    paths.removeDuplicates();
    int index=0;
    {
        QSignalBlocker block(tabs);
        for(const auto &path:paths){
            if(!Storage::withinWorkspace(root,path)||!QFileInfo(path).isFile())continue;
            auto n=new NoteTab;
            n->path=n->sourcePath=path;n->widget=new QWidget;n->deferred=true;
            n->draft=QFileInfo(path).absolutePath().compare(drafts,Qt::CaseInsensitive)==0;
            n->suggestedFolder=draftFolders.value(path,root).toString();
            const auto v=views.value(path).toMap();
            n->mode=v.value(t("mode"),-1).toInt();
            n->cursorPosition=v.value(t("cursor")).toInt();n->scrollPosition=v.value(t("scroll")).toInt();
            if(path==active)index=tabs->count();
            installTab(n,tabs->count());updateTab(n);
        }
        tabs->setCurrentIndex(index);
    }
    if(auto n=notes.value(tabs->currentWidget());n&&!loadEditor(n->path,n,n->mode)){
        closeTab(tabs->currentIndex());
        changingWorkspace=false;
        activateTab();
    }
}
void MainWindow::chooseRoot() {
    const auto folder=Storage::chooseWorkspace(this,root);if(folder.isEmpty()||folder==root)return;
    for(auto n:notes.values())if(!saveTab(n))return;
    remember();{QScopedValueRollback<bool> guard(changingWorkspace,true);while(tabs->count())closeTab(0);if(!setRoot(folder)){restoreWorkspace();return;}}restoreWorkspace();
}
void MainWindow::chooseFile() {auto path=Storage::chooseFile(this,t("打开文件"),root,{t("*.html"),t("*.htm"),t("*.md"),t("*.txt")});if(!path.isEmpty())openFile(path);}
bool MainWindow::openFile(const QString &path) {return loadEditor(path);}
bool MainWindow::loadEditor(const QString &path,NoteTab *replace,int mode) {
    if(root.isEmpty()||!Storage::withinWorkspace(root,path)){report(t("只能打开当前工作区内的笔记。请先切换工作区。"));return false;}
    const QString absolute=QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());if(!replace)for(auto n:notes)if(n->path.compare(absolute,Qt::CaseInsensitive)==0||n->sourcePath.compare(absolute,Qt::CaseInsensitive)==0){
        tabs->setCurrentWidget(n->widget);return current()==n;
    }
    if(!QFileInfo::exists(absolute))return false;
    if(QFileInfo(absolute).size()>50*1024*1024){report(t("当前版本最多打开 50 MB 文档。"));return false;}
    QString error;const QByteArray bytes=Storage::read(absolute,&error);if(!error.isEmpty()){report(error);return false;}
    if(QFileInfo(absolute).suffix().compare(t("html"),Qt::CaseInsensitive)==0||QFileInfo(absolute).suffix().compare(t("htm"),Qt::CaseInsensitive)==0){
        const auto converted=QFileInfo(absolute).dir().filePath(QFileInfo(absolute).completeBaseName()+t("（MD版）.md"));
        if(QFileInfo::exists(converted)){const auto meta=Storage::readLayout(converted,Storage::read(converted));const auto hash=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());if(meta.value(t("importSourcePath")).toString()==absolute&&meta.value(t("importSourceHash")).toString()==hash)return loadEditor(converted,replace,mode);}
    }
    QByteArray utf8=bytes;const bool bom=utf8.startsWith("\xef\xbb\xbf");if(bom)utf8.remove(0,3);
    QStringDecoder decode(QStringDecoder::Utf8);QString content=decode(utf8);if(decode.hasError()){report(t("该文件不是有效 UTF-8，暂不自动转换编码，原文件未改动。"));return false;}
    int index=tabs->count();
    if(replace){
        index=tabs->indexOf(replace->widget);
        QSignalBlocker block(tabs);
        if(!replace->deferred){
            replace->saveTimer->stop();
            disconnect(replace->document(),nullptr,this,nullptr);
            disconnect(replace->widget,nullptr,this,nullptr);
        }
        notes.remove(replace->widget);tabs->removeTab(index);replace->widget->deleteLater();
    }
    auto n=replace?replace:new NoteTab;
    const auto folder=n->suggestedFolder;
    const int pos=n->cursorPosition,scroll=n->scrollPosition;
    *n=NoteTab{};n->mode=mode;n->cursorPosition=pos;n->scrollPosition=scroll;
    n->draft=QFileInfo(absolute).absolutePath().compare(QDir(root).filePath(t(".nodepad/drafts")),Qt::CaseInsensitive)==0;n->suggestedFolder=folder.isEmpty()?root:folder;n->path=absolute;n->sourcePath=absolute;n->bom=bom;n->newline=content.contains(t("\r\n"))?t("\r\n"):t("\n");content.replace(t("\r\n"),t("\n"));n->disk=Storage::fromBytes(bytes);
    const bool markdown=QFileInfo(path).suffix().compare(t("md"),Qt::CaseInsensitive)==0;
    const auto storedLayout=markdown?Storage::readLayout(path,bytes,&n->layoutDisk,n->disk.hash):QJsonObject();
    for(const auto &key:{t("importSourcePath"),t("importSourceHash")})if(storedLayout.contains(key))n->importOrigin.insert(key,storedLayout.value(key));
    const bool largeMarkdown=markdown&&(content.size()>1000000||content.count(u'\n')>30000);
    if(QFileInfo(path).suffix().compare(t("txt"),Qt::CaseInsensitive)==0||(markdown&&(mode==1||(mode<0&&largeMarkdown)))) {
        n->markdownSource=markdown;
        n->plain=new TextEditor;n->widget=n->plain;n->plain->setObjectName(t("plainEditor"));
        QFont plainFont;plainFont.setFamilies({t("Consolas"),t("Microsoft YaHei UI")});plainFont.setPointSize(11);plainFont.setStyleStrategy(QFont::PreferAntialias);plainFont.setHintingPreference(QFont::PreferFullHinting);
        n->plain->setFont(plainFont);n->plain->setPlainText(content);n->plain->document()->setModified(false);
        n->plain->setWordWrapEnabled(largeMarkdown?false:wordWrap);
        if(centeredLayout)n->plain->setCenteredReading(true);
        connect(n->plain,&QPlainTextEdit::cursorPositionChanged,this,&MainWindow::updateStatus);
        connect(n->plain,&QPlainTextEdit::selectionChanged,this,[this]{bubbleTimer.start();if(aiSidebar&&aiSidebar->isVisible())aiSidebar->refreshContextHint();});
        connect(n->plain,&TextEditor::separatorInserted,this,[this]{if(outlineSidebar&&outlineSidebar->isVisible())refreshOutline();});
        connect(n->plain->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{if(selectionBubble)selectionBubble->hide();});
        n->plain->viewport()->installEventFilter(this);
    } else {
        n->rich=new NoteEditor;n->widget=n->rich;n->rich->setObjectName(t("richEditor"));n->rich->libraryRoot=root;
        if(centeredLayout)n->rich->setCenteredReading(true);
        if(markdown)n->rich->loadMarkdown(content,path,storedLayout);else n->rich->loadContent(content,path,false);
        n->rich->setWordWrapEnabled(wordWrap);
        connect(n->rich,&NoteEditor::problem,this,&MainWindow::report);connect(n->rich,&NoteEditor::objectChanged,this,&MainWindow::updateObjects);connect(n->rich,&QTextEdit::cursorPositionChanged,this,&MainWindow::updateStatus);
        connect(n->rich,&QTextEdit::selectionChanged,this,[this]{bubbleTimer.start();if(aiSidebar&&aiSidebar->isVisible())aiSidebar->refreshContextHint();});
        connect(n->rich,&NoteEditor::separatorInserted,this,[this]{if(outlineSidebar&&outlineSidebar->isVisible())refreshOutline();});
        connect(n->rich->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{if(selectionBubble)selectionBubble->hide();});
        n->rich->viewport()->installEventFilter(this);
        auto activate=[this,n]{if(current()==n&&!flowApplying)flowCursorTimer.start();};connect(n->rich,&QTextEdit::cursorPositionChanged,this,activate);connect(n->rich,&NoteEditor::codeBlockActivated,this,activate);
        if(!markdown){n->path=Storage::unique(QFileInfo(absolute).absolutePath(),QFileInfo(absolute).completeBaseName(),t(".md"));n->disk=Storage::snapshot(n->path);}
    }
    if(!markdown)n->layoutDisk=Storage::snapshot(Storage::layoutPath(n->path));
    n->saveTimer=new QTimer(n->widget);n->saveTimer->setSingleShot(true);n->saveTimer->setInterval(900);
    connect(n->saveTimer,&QTimer::timeout,this,[this,n]{saveTab(n,false);});
    {
        QSignalBlocker block(tabs);
        installTab(n,index);tabs->setCurrentIndex(index);
    }
    connect(n->document(),&QTextDocument::contentsChanged,this,[this,n]{
        if(current()==n&&flowDock&&flowDock->isVisible())flowTimer.start();
        if(!n->document()->isModified()&&!n->layoutDirty)return;
        if(!n->autoSavePaused){
            const int chars=n->document()->characterCount();
            n->saveTimer->setInterval(chars>2000000?2500:chars>500000?1500:900);
            n->saveTimer->start();
        }
        updateTab(n);if(current()==n&&!n->autoSavePaused){state->setText(t("正在编辑…"));updateStatus();}
    });
    connect(n->document(),&QTextDocument::modificationChanged,this,[this,n]{updateTab(n);});
    restorePosition(n);
    activateTab();
    if(largeMarkdown&&n->markdownSource)state->setText(t("大文档以 Markdown 源码编辑，避免一次排版全部图文。"));else if(!markdown&&n->rich)state->setText(t("HTML 已导入；编辑后保存 MD 副本，原 HTML 保留。"));
    updateTab(n);return true;
}
void MainWindow::installTab(NoteTab *n,int index){
    notes.insert(n->widget,n);tabs->insertTab(index,n->widget,QFileInfo(n->path).fileName());
    auto closeButton=new QToolButton;closeButton->setObjectName(t("closeNoteTab"));closeButton->setIcon(Theme::icon(t("关闭")));closeButton->setIconSize(QSize(14,14));closeButton->setFixedSize(18,18);closeButton->setToolTip(t("关闭标签"));
    connect(closeButton,&QToolButton::clicked,this,[this,widget=n->widget]{const int i=tabs->indexOf(widget);if(i>=0)closeTab(i);});
    auto previousClose=tabs->tabBar()->tabButton(index,QTabBar::RightSide);tabs->tabBar()->setTabButton(index,QTabBar::RightSide,closeButton);if(previousClose)previousClose->deleteLater();
}
void MainWindow::selectCurrentFile(){
    auto n=current();
    if(!n||n->draft){tree->clearSelection();return;}
    const auto path=n->sourcePath!=n->path&&!QFileInfo::exists(n->path)?n->sourcePath:n->path;
    const auto index=files->index(path);
    if(!index.isValid()||tree->selectionModel()->isSelected(index))return;
    tree->selectionModel()->setCurrentIndex(index,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    tree->scrollTo(index,QAbstractItemView::EnsureVisible);
}
void MainWindow::activateTab(){
    if(auto n=notes.value(tabs->currentWidget());n&&n->deferred&&!changingWorkspace){
        if(loadEditor(n->path,n,n->mode))return;
        closeTab(tabs->indexOf(n->widget));return;
    }
    if(selectionBubble)selectionBubble->hide();
    auto selected=current();
    selectCurrentFile();
    if(selected)setWindowTitle(QFileInfo(selected->path).fileName()+t("  —  nodepad+++"));
    sourceAction->setEnabled(selected&&(selected->markdownSource||selected->rich));
    sourceAction->setChecked(selected&&selected->markdownSource);
    updateObjects();updateStatus();flowCursorTimer.start();
    if(flowDock&&flowDock->isVisible())flowTimer.start();
    if(outlineSidebar&&outlineSidebar->isVisible())refreshOutline();
    if(aiSidebar&&aiSidebar->isVisible())aiSidebar->refreshContextHint();
    if(auto n=current())state->setText(n->autoSavePaused?t("自动保存已暂停，按 Ctrl+S 处理"):n->draft?t("临时文件：在当前工作区自动备份，Ctrl+S 保存到正式目录"):t("本地文件：")+QDir(root).relativeFilePath(n->path));
    else state->clear();
    remember();
}
bool MainWindow::saveTab(NoteTab *n, bool interactive) {
    if(!n||n->deferred||(!n->document()->isModified()&&!n->layoutDirty))return true;
    n->saveTimer->stop();
    QJsonObject layout;if(n->rich){layout=n->rich->layout();for(auto it=n->importOrigin.constBegin();it!=n->importOrigin.constEnd();++it)layout.insert(it.key(),it.value());}
    QString error;
    if(!n->document()->isModified()&&n->layoutDirty&&n->rich){
        if(!Storage::saveLayoutOnly(n->path,n->disk.hash.toHex(),layout,n->layoutDisk,&error)){
            if(interactive&&Storage::snapshot(Storage::layoutPath(n->path))!=n->layoutDisk)return resolveConflict(n);
            if(interactive)report(t("布局文件保存失败：")+error);
            else if(current()==n)state->setText(t("正文已保存，布局待同步：")+error);
            return false;
        }
        n->layoutDirty=false;n->autoSavePaused=false;updateTab(n);
        if(current()==n)state->setText(n->draft?t("临时文件已备份，重启后可恢复；Ctrl+S 保存到正式目录"):t("已保存到本地：")+QDir(root).relativeFilePath(n->path));
        remember();return true;
    }
    const auto bytes=n->encode(n->rich?n->rich->markdown():n->plain->toPlainText());
    bool bodySaved=false;
    const bool saved=n->rich?Storage::saveMarkdown(n->path,bytes,layout,n->disk,n->layoutDisk,&error,&bodySaved):Storage::save(n->path,bytes,n->disk,&error);
    if(!saved){
        if(bodySaved){
            n->layoutDirty=true;n->document()->setModified(false);updateTab(n);remember();
            if(interactive)report(error);
            else {if(current()==n)state->setText(error);n->saveTimer->start(2000);}
            return false;
        }
        if(interactive&&(Storage::snapshot(n->path)!=n->disk||(n->rich&&Storage::snapshot(Storage::layoutPath(n->path))!=n->layoutDisk)))return resolveConflict(n);
        if(interactive){state->setText(t("保存失败，内容仍在编辑器中"));report(error);}
        else {n->autoSavePaused=true;updateTab(n);if(current()==n)state->setText(t("自动保存已暂停（按 Ctrl+S 处理）：")+error);}
        return false;
    }
    n->layoutDirty=false;n->autoSavePaused=false;n->document()->setModified(false);updateTab(n);if(current()==n){state->setText(n->draft?t("临时文件已备份，重启后可恢复；Ctrl+S 保存到正式目录"):t("已保存到本地：")+QDir(root).relativeFilePath(n->path));if(outlineSidebar&&outlineSidebar->isVisible())refreshOutline();}remember();return true;
}
bool MainWindow::saveCurrent(){auto n=current();if(n&&n->draft){saveAs();return !n->draft;}return saveTab(n);}
void MainWindow::newNote(bool plain,bool temporary) {
    if(root.isEmpty()){report(t("请先选择工作区。"));return;}
    QString folder=root;auto index=tree->currentIndex();if(index.isValid())folder=files->isDir(index)?files->filePath(index):QFileInfo(files->filePath(index)).absolutePath();
    if(QDir(root).relativeFilePath(folder).startsWith(u'.')&&folder!=root)folder=root;
    if(!Storage::withinWorkspace(root,folder)){report(t("新建位置必须位于工作区内。"));return;}
    const auto suggested=folder;
    if(temporary){folder=QDir(root).filePath(t(".nodepad/drafts"));if(!Storage::withinWorkspace(root,folder)||!QDir().mkpath(folder)){report(t("无法创建工作区内的临时文件目录。"));return;}}
    auto path=Storage::unique(folder,t("未命名笔记"),plain?t(".txt"):t(".md"));Storage::Snapshot expected;QString error;
    if(!Storage::save(path,QByteArray(),expected,&error)){report(error);return;}openFile(path);if(auto n=current()){n->suggestedFolder=suggested;updateTab(n);remember();}
}
bool MainWindow::saveAs() {
    auto n=current();if(!n)return false;
    const auto initial=n->draft?QDir(root).filePath(QFileInfo(n->path).fileName()):n->path;
    QString path=Storage::chooseFile(this,t("另存为"),initial,{n->rich||n->markdownSource?t("*.md"):t("*.txt")},root);if(path.isEmpty())return false;
    if(QFileInfo(path).suffix().isEmpty()) {path+=n->rich||n->markdownSource?t(".md"):t(".txt");if(QFileInfo::exists(path)&&QMessageBox::question(this,t("覆盖文件"),t("目标文件已存在，是否覆盖？"))!=QMessageBox::Yes)return false;}
    const bool conflict=n->autoSavePaused||Storage::snapshot(n->path)!=n->disk||
        (n->rich&&Storage::snapshot(Storage::layoutPath(n->path))!=n->layoutDisk);
    return saveCopy(n,path,n->draft||conflict);
}
bool MainWindow::resolveConflict(NoteTab *n){
    n->autoSavePaused=true;
    tabs->setCurrentWidget(n->widget);
    QMessageBox box(QMessageBox::Warning,t("文件冲突"),QFileInfo(n->path).fileName()+t(" 已在外部更改。请选择如何处理当前编辑。"),QMessageBox::Cancel,this);
    auto copy=box.addButton(t("另存并切换到副本"),QMessageBox::AcceptRole);
    QPushButton *reload=nullptr;
    if(QFileInfo::exists(n->path))reload=box.addButton(t("放弃本地修改并重载"),QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if(box.clickedButton()==copy)return saveAs();
    if(reload&&box.clickedButton()==reload)return loadEditor(n->path,n,n->mode);
    return false;
}
void MainWindow::exportWord() {
    auto note=current();if(!note)return;
    QString path=Storage::chooseFile(this,t("导出 Word"),QDir(note->draft?note->suggestedFolder:QFileInfo(note->path).absolutePath()).filePath(QFileInfo(note->path).completeBaseName()+t(".docx")),{t("*.docx")},root);
    if(path.isEmpty())return;
    const bool appendedSuffix=!path.endsWith(t(".docx"),Qt::CaseInsensitive);
    if(appendedSuffix)path+=t(".docx");
    if(!Storage::withinWorkspace(root,path)){report(t("Word 文件只能导出到当前工作区内。"));return;}
    if(appendedSuffix&&QFileInfo::exists(path)&&QMessageBox::question(this,t("覆盖 Word 文件"),t("文件已存在，是否覆盖？"))!=QMessageBox::Yes)return;
    QApplication::setOverrideCursor(Qt::WaitCursor);QString error;
    const bool ok=WordExport::save(note->document(),path,&error);
    QApplication::restoreOverrideCursor();
    if(!ok){report(error);return;}
    state->setText(t("已导出 Word：")+QDir(root).relativeFilePath(path));
    QMessageBox::information(this,t("导出完成"),t("Word 文件已保存：\n")+path);
}
void MainWindow::renameCurrent() {
    auto n=current();if(!n)return;if(n->draft){saveAs();return;}if(!saveTab(n))return;bool ok=false;auto name=QInputDialog::getText(this,t("重命名"),t("文件名（不含扩展名）"),QLineEdit::Normal,QFileInfo(n->path).completeBaseName(),&ok);if(!ok)return;
    if(!Storage::validName(name)){report(t("文件名无效"));return;}const auto target=QDir(QFileInfo(n->path).absolutePath()).filePath(name+u'.'+QFileInfo(n->path).suffix());if(target==n->path)return;
    const auto oldLayout=Storage::layoutPath(n->path),newLayout=Storage::layoutPath(target);
    if(n->disk!=Storage::snapshot(n->path)||n->layoutDisk!=Storage::snapshot(oldLayout)){
        report(t("文件或布局已被外部修改，已取消重命名。请重新打开后再操作。"));return;
    }
    if(!Storage::withinWorkspace(root,target)||!Storage::withinWorkspace(root,newLayout)||QFileInfo::exists(target)||QFileInfo::exists(newLayout)||!QFile::rename(n->path,target)){report(t("无法重命名，可能已有同名文件或路径不在工作区内。"));return;}
    if(QFileInfo::exists(oldLayout)&&!QFile::rename(oldLayout,newLayout)){QFile::rename(target,n->path);report(t("布局文件无法重命名，已取消。"));return;}
    const int pinned=favorites.indexOf(QDir(root).relativeFilePath(n->path));
    if(pinned>=0)favorites[pinned]=QDir(root).relativeFilePath(target);
    History::relocate(root,n->path,target);
    n->path=target;n->sourcePath=target;updateTab(n);selectCurrentFile();remember();
}
void MainWindow::createFolder() {
    if(root.isEmpty()){report(t("请先选择工作区。"));return;}
    bool ok=false;auto name=QInputDialog::getText(this,t("新建文件夹"),t("文件夹名称"),QLineEdit::Normal,{},&ok);if(!ok)return;if(!Storage::validName(name)||name==t("assets")){report(t("文件夹名称无效"));return;}
    QString parent=root;if(tree->currentIndex().isValid())parent=files->isDir(tree->currentIndex())?files->filePath(tree->currentIndex()):QFileInfo(files->filePath(tree->currentIndex())).absolutePath();if(!Storage::withinWorkspace(root,QDir(parent).filePath(name))||!QDir(parent).mkdir(name))report(t("无法在工作区内创建文件夹，可能已经存在。"));
}
void MainWindow::trashCurrent() {
    auto note=current();if(!note)return;
    if(note->draft){closeTab(tabs->currentIndex());return;}
    trashPath(QFileInfo::exists(note->path)?note->path:note->sourcePath);
}
void MainWindow::closeTab(int index) {
    auto widget=tabs->widget(index);auto n=notes.value(widget);if(!n||!saveTab(n))return;
    widget=n->widget;
    if(n->draft&&n->deferred&&!changingWorkspace&&tabs->currentWidget()!=widget){
        tabs->setCurrentWidget(widget);if(current()!=n)return;
        widget=n->widget;
    }
    if(n->draft&&!n->deferred&&!changingWorkspace){
        QMessageBox message(QMessageBox::Question,t("关闭临时文件"),t("是否将临时文件保存到正式目录？\n直接退出软件会自动保留临时文件，下次启动恢复。"),QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,this);
        message.button(QMessageBox::Save)->setText(t("保存到目录"));message.button(QMessageBox::Discard)->setText(t("删除临时文件"));message.button(QMessageBox::Cancel)->setText(t("取消"));message.setDefaultButton(QMessageBox::Cancel);
        const auto answer=message.exec();
        if(answer==QMessageBox::Cancel)return;
        if(answer==QMessageBox::Save){tabs->setCurrentWidget(widget);saveAs();if(n->draft)return;}
        else {if(Storage::withinWorkspace(root,n->path))QFile::remove(n->path);if(Storage::withinWorkspace(root,Storage::layoutPath(n->path)))QFile::remove(Storage::layoutPath(n->path));}
    }
    if(!changingWorkspace&&!n->draft&&QFileInfo::exists(n->path)){
        recentClosed.removeAll(n->path);recentClosed.prepend(n->path);
        if(recentClosed.size()>20)recentClosed.removeLast();
    }
    if(!n->deferred){
        n->saveTimer->stop();disconnect(n->saveTimer,nullptr,this,nullptr);
        disconnect(n->document(),nullptr,this,nullptr);disconnect(widget,nullptr,this,nullptr);
    }
    notes.remove(widget);tabs->removeTab(index);widget->deleteLater();delete n;remember();updateObjects();if(outlineSidebar&&outlineSidebar->isVisible()&&tabs->count()==0)refreshOutline();
}
void MainWindow::remember() {
    if(isolated||changingWorkspace||root.isEmpty())return;
    const auto stateFile=QDir(root).filePath(t(".nodepad/state.ini"));if(!Storage::withinWorkspace(root,stateFile))return;
    QVariantMap draftFolders,views;QStringList paths;QString active;
    for(int i=0;i<tabs->count();++i){
        auto n=notes.value(tabs->widget(i));if(!n)continue;
        const auto path=n->path!=n->sourcePath&&!QFileInfo::exists(n->path)?n->sourcePath:n->path;
        paths.append(path);
        if(i==tabs->currentIndex())active=path;
        if(n->draft)draftFolders.insert(path,n->suggestedFolder);
        if(!n->deferred){
            n->cursorPosition=(n->rich?n->rich->textCursor():n->plain->textCursor()).position();
            n->scrollPosition=(n->rich?n->rich->verticalScrollBar():n->plain->verticalScrollBar())->value();
        }
        views.insert(path,QVariantMap{{t("cursor"),n->cursorPosition},{t("scroll"),n->scrollPosition},{t("mode"),n->mode}});
    }
    QSettings settings(stateFile,QSettings::IniFormat);
    settings.setValue(t("sidebarVisible"),sidebarAction->isChecked());
    if(!splitter->widget(0)->isHidden())settings.setValue(t("sidebarWidth"),splitter->sizes().first());
    if(outlineAction)settings.setValue(t("outlineVisible"),outlineAction->isChecked());
    if(outlineSidebar&&!outlineSidebar->isHidden()&&splitter->sizes().size()>=3)settings.setValue(t("outlineWidth"),splitter->sizes().at(2));
    if(aiAction)settings.setValue(t("aiVisible"),aiAction->isChecked());
    if(aiSidebar&&!aiSidebar->isHidden()&&splitter->sizes().size()>=4)settings.setValue(t("aiWidth"),splitter->sizes().at(3));
    settings.setValue(t("outlineReverse"),outlineReverse);
    settings.setValue(t("views"),views);
    settings.setValue(t("active"),active);
    settings.setValue(t("favorites"),favorites);
    settings.setValue(t("tabs"),paths);
    settings.setValue(t("draftFolders"),draftFolders);
    settings.setValue(t("theme"),Theme::isDark()?t("dark"):t("light"));
    settings.setValue(t("centeredLayout"),centeredLayout);
    settings.setValue(t("wordWrap"),wordWrap);
    settings.sync();
}
void MainWindow::updateStatus() {
    updateListActions();
    auto n=current();
    if(!n){position->clear();setWindowTitle(t("nodepad+++"));return;}
    const auto cursor=n->rich?n->rich->textCursor():n->plain->textCursor();position->setText(t("%1 字符  ·  %2 行     第 %3 行，第 %4 列     UTF-8     %5").arg(n->document()->characterCount()-1).arg(n->document()->blockCount()).arg(cursor.blockNumber()+1).arg(cursor.positionInBlock()+1).arg(n->rich?t("Markdown 图文"):n->markdownSource?t("Markdown 源码"):t("文本")));
}
void MainWindow::updateObjects() {
    updateListActions();
    auto n=current();auto editor=n?n->rich:nullptr;auto target=editor?editor->activeTable():nullptr;
    objects->setVisible(target&&!focusAction->isChecked());
    images->setVisible(!focusAction->isChecked()&&editor&&editor->imageWidth()>0);
    if(target)objectInfo->setText(t("表格 %1×%2 · 选 %3 格").arg(target->rows()).arg(target->columns()).arg(editor->selectedCells().size()));
    if(editor&&editor->imageWidth()>0){QSignalBlocker b(imageWidthBox);imageWidthBox->setValue(editor->imageWidth());}
    if(auto label=findChild<QLabel*>(t("imageDisplayInfo")))label->setText(editor?editor->imageDisplayInfo():QString());
}
void MainWindow::openFind(bool replace) {
    if(!current())return;
    if(selectionBubble)selectionBubble->hide();
    if(!findDialog)findDialog=new FindDialog(this);
    findDialog->openPage(replace);
}
void MainWindow::findNext(bool backwards) {
    if(!current())return;
    if(!findDialog){openFind();return;}
    findDialog->next(backwards);
}
void MainWindow::runSearch() {
    const QString query=search->text().trimmed();tree->setVisible(query.isEmpty());results->setVisible(!query.isEmpty());
    if(query.isEmpty()){results->clear();if(searchCancel)searchCancel->store(true,std::memory_order_relaxed);return;}
    if(searchJob->isRunning()){if(searchCancel)searchCancel->store(true,std::memory_order_relaxed);searchTimer.setInterval(40);searchTimer.start();return;}
    auto cancelToken=std::make_shared<std::atomic_bool>(false);searchCancel=cancelToken;
    searchJob->setProperty("query",search->text());searchJob->setProperty("root",root);const QString base=root;
    searchJob->setFuture(QtConcurrent::run([base,query,cancelToken]{
        QList<SearchHit> found;
        QDirIterator it(base,{t("*.html"),t("*.htm"),t("*.md"),t("*.txt")},QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(it.hasNext()&&!cancelToken->load(std::memory_order_relaxed)){
            const auto path=it.next();const auto relative=QDir(base).relativeFilePath(path);
            if(relative.startsWith(u'.')||relative.startsWith(t("assets/"))||relative.contains(t("/.")))continue;
            const auto preview=querySnippet(path,query,*cancelToken);
            if(!preview.isEmpty()||relative.contains(query,Qt::CaseInsensitive))found.append(SearchHit{path,preview});
            if(found.size()>=500)break;
        }
        return found;
    }));
}
void MainWindow::closeEvent(QCloseEvent *event) {
    for(auto n:notes.values())if(!saveTab(n)){event->ignore();return;}
    remember();const auto stateFile=QDir(root).filePath(t(".nodepad/state.ini"));if(!isolated&&!root.isEmpty()&&Storage::withinWorkspace(root,stateFile)){QSettings settings(stateFile,QSettings::IniFormat);settings.setValue(t("geometry"),saveGeometry());}event->accept();
}
