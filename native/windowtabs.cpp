#include "window.h"
#include "theme.h"
namespace {QString t(const char *value){return QString::fromUtf8(value);}}
void MainWindow::showTabList() {
    if(!tabListPopup) {
        tabListPopup=new QFrame(this,Qt::Popup);tabListPopup->setObjectName(t("tabListPopup"));
        auto layout=new QVBoxLayout(tabListPopup);layout->setContentsMargins(10,10,10,10);layout->setSpacing(8);
        openTabsCount=new QLabel;openTabsCount->setObjectName(t("openTabsCount"));layout->addWidget(openTabsCount);
        openTabsFilter=new QLineEdit;openTabsFilter->setObjectName(t("openTabsFilter"));openTabsFilter->setPlaceholderText(t("搜索已打开的文件…"));openTabsFilter->setClearButtonEnabled(true);layout->addWidget(openTabsFilter);
        openTabsList=new QListWidget;openTabsList->setObjectName(t("openTabsList"));openTabsList->setUniformItemSizes(true);openTabsList->setSelectionMode(QAbstractItemView::NoSelection);layout->addWidget(openTabsList,1);
        connect(openTabsFilter,&QLineEdit::textChanged,this,[this]{refreshTabList();});
        connect(openTabsList,&QListWidget::itemActivated,this,[this](QListWidgetItem *item){auto widget=qvariant_cast<QWidget*>(item->data(Qt::UserRole));if(widget&&tabs->indexOf(widget)>=0){tabs->setCurrentWidget(widget);tabListPopup->hide();}});
    }
    const auto anchor=moreTabs->mapToGlobal(QPoint(moreTabs->width(),moreTabs->height()));
    auto screen=QGuiApplication::screenAt(anchor);if(!screen)screen=QGuiApplication::primaryScreen();
    const auto available=screen->availableGeometry();const int width=qMin(380,available.width()-20),height=qMin(qMax(160,available.height()-40),qBound(180,100+tabs->count()*38,420));
    tabListPopup->resize(width,height);openTabsFilter->clear();refreshTabList();
    int x=qBound(available.left()+5,anchor.x()-width,available.right()-width-5);int y=anchor.y()+4;
    if(y+height>available.bottom())y=qMax(available.top()+5,moreTabs->mapToGlobal(QPoint()).y()-height-4);
    tabListPopup->move(x,y);tabListPopup->show();openTabsFilter->setFocus();
}
void MainWindow::refreshTabList() {
    if(!openTabsList)return;
    const auto filter=openTabsFilter->text().trimmed();const int oldScroll=openTabsList->verticalScrollBar()->value();openTabsList->clear();
    openTabsCount->setText(t("已打开 %1 个文件").arg(tabs->count()));
    for(int i=0;i<tabs->count();++i) {
        auto widget=tabs->widget(i);auto note=notes.value(widget);if(!note)continue;
        const auto name=tabs->tabText(i),path=QDir::toNativeSeparators(note->path);
        if(!filter.isEmpty()&&!name.contains(filter,Qt::CaseInsensitive)&&!path.contains(filter,Qt::CaseInsensitive))continue;
        auto item=new QListWidgetItem(openTabsList);item->setData(Qt::UserRole,QVariant::fromValue(widget));item->setToolTip(tabs->tabToolTip(i));item->setSizeHint(QSize(0,36));
        auto row=new QWidget;row->setObjectName(t("openTabRow"));row->setProperty("active",widget==tabs->currentWidget());
        auto layout=new QHBoxLayout(row);layout->setContentsMargins(2,0,2,0);layout->setSpacing(2);
        const auto ext=QFileInfo(note->path).suffix().toLower();
        const auto iconKey=ext==t("txt")?t("file-txt"):(ext==t("html")||ext==t("htm"))?t("file-html"):t("file-md");
        auto choose=new QToolButton;choose->setObjectName(t("chooseOpenTab"));choose->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);choose->setIcon(Theme::icon(iconKey));choose->setText(QFontMetrics(choose->font()).elidedText(name,Qt::ElideMiddle,qMax(80,tabListPopup->width()-100)));choose->setToolTip(item->toolTip());choose->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);if(note->draft)choose->setProperty("draft",true);layout->addWidget(choose,1);
        auto close=new QToolButton;close->setObjectName(t("closeOpenTab"));close->setIcon(Theme::icon(t("关闭")));close->setIconSize(QSize(14,14));close->setFixedSize(26,26);close->setToolTip(t("关闭此文件"));layout->addWidget(close);
        connect(choose,&QToolButton::clicked,this,[this,widget]{if(tabs->indexOf(widget)>=0)tabs->setCurrentWidget(widget);tabListPopup->hide();});
        connect(close,&QToolButton::clicked,this,[this,widget]{
            const int index=tabs->indexOf(widget);if(index<0)return;
            // Close by widget identity; tab indices can change after earlier rows are closed or reordered.
            if(auto note=notes.value(widget);note&&note->draft)tabListPopup->hide();
            closeTab(index);
            QTimer::singleShot(0,this,[this]{refreshTabList();if(tabs->count()){tabListPopup->show();}else tabListPopup->hide();});
        });
        openTabsList->setItemWidget(item,row);
    }
    openTabsList->verticalScrollBar()->setValue(oldScroll);
}
