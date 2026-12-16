#include "window.h"

namespace {
QString t(const char *s){return QString::fromUtf8(s);}
struct OutlineEntry {
    enum Kind { Heading, DateSeparator, SectionSeparator };
    Kind kind = Heading;
    int level = 1;
    int position = 0;
    int lineNumber = 1;
    QString title;
    QString group;
};
QVector<OutlineEntry> collectOutline(NoteTab *n){
    QVector<OutlineEntry> entries;
    if(!n||!n->document())return entries;
    const QRegularExpression dateSep(t("^={3,}\\s*(\\d{4})[-/.](\\d{1,2})[-/.](\\d{1,2})(?:\\s+日志)?\\s*={3,}$"));
    const QRegularExpression sectionSep(t("^={3,}\\s*([^=\\r\\n]+?)\\s*={3,}$"));
    const QRegularExpression heading(t("^ {0,3}(#{1,6})\\s+(.+)$"));
    const QRegularExpression fence(t("^ {0,3}(`{3,}|~{3,})(.*)$"));
    const bool isMarkdown=n->rich||n->markdownSource;
    QString marker;
    for(auto b=n->document()->begin();b.isValid();b=b.next()){
        const QString raw=b.text();
        const QString trimmed=raw.trimmed();
        if(n->plain&&isMarkdown){
            const auto f=fence.match(raw);
            if(f.hasMatch()){
                if(marker.isEmpty())marker=f.captured(1);
                else if(f.captured(1).startsWith(marker)&&f.captured(2).trimmed().isEmpty())marker.clear();
                continue;
            }
            if(!marker.isEmpty())continue;
        }
        if(n->rich){
            QTextCursor c(b);
            auto frame=c.currentFrame();
            bool inCode=false;
            while(frame){
                if(frame->frameFormat().stringProperty(NoteEditor::SpecialKind)==t("code")){inCode=true;break;}
                frame=frame->parentFrame();
            }
            if(inCode)continue;
        }
        if(trimmed.startsWith(u'=')){
            const auto dm=dateSep.match(trimmed);
            if(dm.hasMatch()){
                const int year=dm.captured(1).toInt();
                const int month=dm.captured(2).toInt();
                const int day=dm.captured(3).toInt();
                if(QDate::isValid(year,month,day)){
                    const QString monthStr=QStringLiteral("%1-%2").arg(year,4,10,QChar(u'0')).arg(month,2,10,QChar(u'0'));
                    const QString dateStr=QStringLiteral("%1-%2").arg(monthStr).arg(day,2,10,QChar(u'0'));
                    entries.append({OutlineEntry::DateSeparator,1,b.position(),b.blockNumber()+1,dateStr,monthStr});
                    continue;
                }
            }
            const auto sm=sectionSep.match(trimmed);
            if(sm.hasMatch()){
                const QString label=sm.captured(1).trimmed();
                if(!label.isEmpty()){
                    entries.append({OutlineEntry::SectionSeparator,2,b.position(),b.blockNumber()+1,label,{}});
                    continue;
                }
            }
        }
        if(n->rich){
            const int level=b.blockFormat().headingLevel();
            if(level>0&&!trimmed.isEmpty())entries.append({OutlineEntry::Heading,level,b.position(),b.blockNumber()+1,trimmed,{}});
        }else if(isMarkdown){
            const auto h=heading.match(raw);
            if(h.hasMatch())entries.append({OutlineEntry::Heading,int(h.capturedLength(1)),b.position(),b.blockNumber()+1,h.captured(2).trimmed(),{}});
        }
    }
    return entries;
}
void selectCursor(NoteTab *n,const QTextCursor &cursor,bool alignTop=false){
    if(n->rich){
        n->rich->setTextCursor(cursor);
        n->rich->ensureCursorVisible();
        if(alignTop){
            const int dy=n->rich->cursorRect(cursor).top()-28;
            auto bar=n->rich->verticalScrollBar();
            bar->setValue(qBound(bar->minimum(),bar->value()+dy,bar->maximum()));
        }
    }else {
        n->plain->setTextCursor(cursor);
        if(alignTop){
            n->plain->centerCursor();
            const int lineH=qMax(1,n->plain->fontMetrics().lineSpacing());
            const int dy=n->plain->cursorRect(cursor).top()-lineH*2;
            auto bar=n->plain->verticalScrollBar();
            bar->setValue(qBound(bar->minimum(),bar->value()+dy/lineH,bar->maximum()));
        }else n->plain->ensureCursorVisible();
    }
    n->widget->setFocus();
}
bool applyTreeFilter(QTreeWidgetItem *item,const QString &query){
    const bool selfMatch=query.isEmpty()||item->text(0).contains(query,Qt::CaseInsensitive)||item->text(1).contains(query,Qt::CaseInsensitive);
    bool childMatch=false;
    for(int i=0;i<item->childCount();++i){
        if(applyTreeFilter(item->child(i),query))childMatch=true;
    }
    const bool visible=selfMatch||childMatch;
    item->setHidden(!visible);
    if(!query.isEmpty()&&childMatch)item->setExpanded(true);
    return visible;
}
}
void MainWindow::restorePosition(NoteTab *n){
    if(!n->cursorPosition&&!n->scrollPosition)return;
    QTextCursor c(n->document());
    c.setPosition(qBound(0,n->cursorPosition,n->document()->characterCount()-1));
    selectCursor(n,c);
    auto bar=n->rich?n->rich->verticalScrollBar():n->plain->verticalScrollBar();
    const int scroll=n->scrollPosition;
    bar->setValue(scroll);
    QTimer::singleShot(0,n->widget,[bar,scroll]{bar->setValue(scroll);});
}
void MainWindow::toggleSource(){
    auto n=current();if(!n)return;
    sourceAction->setChecked(n->markdownSource);
    if(!n->rich&&!n->markdownSource)return;
    if(!saveTab(n))return;
    if(!QFileInfo::exists(n->path)){state->setText(t("请先保存导入的文档"));return;}
    const auto cursor=n->rich?n->rich->textCursor():n->plain->textCursor();
    const auto line=cursor.block().text();
    const int column=cursor.positionInBlock();
    n->cursorPosition=n->scrollPosition=0;
    if(!loadEditor(n->path,n,n->markdownSource?0:1))return;
    auto found=n->document()->find(line);
    if(!line.isEmpty()&&!found.isNull()){
        found.setPosition(found.selectionStart()+qMin(column,int(line.size())));
        selectCursor(n,found);
    }
    state->setText(n->markdownSource?t("Markdown 源码 · 切回图文后继续排版"):t("Markdown 图文 · Ctrl+/ 查看源码"));
}
void MainWindow::showNavigator(bool outline){
    auto n=current();if(outline&&!n)return;
    QDialog dialog(this);dialog.setObjectName(t("navigator"));
    dialog.setWindowTitle(outline?t("文档大纲"):t("快速打开"));dialog.resize(580,460);
    QVBoxLayout layout(&dialog);
    QLineEdit filter;filter.setPlaceholderText(outline?t("筛选标题…"):t("输入文件名或路径…"));filter.setClearButtonEnabled(true);
    QListWidget list;list.setUniformItemSizes(true);
    layout.addWidget(&filter);layout.addWidget(&list);
    auto refresh=[&]{
        const auto query=filter.text().trimmed();
        int first=-1;
        for(int i=0;i<list.count();++i){
            auto item=list.item(i);const bool match=item->text().contains(query,Qt::CaseInsensitive);
            item->setHidden(!match);if(match&&first<0)first=i;
        }
        list.setCurrentRow(first);
    };
    if(outline){
        const auto entries=collectOutline(n);
        for(const auto &e:entries){
            auto item=new QListWidgetItem(QString(qMax(0,e.level-1)*3,u' ')+e.title,&list);
            item->setData(Qt::UserRole,e.position);
        }
        if(!list.count()){state->setText(t("当前文档没有标题或分隔线"));return;}
        refresh();
    }else{
        auto watcher=new QFutureWatcher<QStringList>(&dialog);
        connect(watcher,&QFutureWatcher<QStringList>::finished,&dialog,[&,watcher]{
            auto paths=watcher->result();
            for(const auto &path:favorites)if(paths.removeOne(path)){
                auto item=new QListWidgetItem(t("★  ")+path,&list);
                item->setData(Qt::UserRole,path);
            }
            list.addItems(paths);refresh();
        });
        watcher->setFuture(QtConcurrent::run([base=root]{
            QStringList names;
            QDirIterator it(base,{t("*.md"),t("*.txt"),t("*.html"),t("*.htm")},QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
            while(it.hasNext()){
                const auto path=QDir(base).relativeFilePath(it.next());
                if(!path.startsWith(u'.')&&!path.contains(t("/.")))names.append(path);
            }
            names.sort(Qt::CaseInsensitive);return names;
        }));
    }
    connect(&filter,&QLineEdit::textChanged,&dialog,refresh);
    connect(&filter,&QLineEdit::returnPressed,&dialog,&QDialog::accept);
    connect(&list,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    connect(&list,&QListWidget::itemClicked,&dialog,&QDialog::accept);
    for(auto key:{Qt::Key_Down,Qt::Key_Up}){
        auto shortcut=new QShortcut(QKeySequence(key),&filter);shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut,&QShortcut::activated,&dialog,[&list,key]{
            for(int i=list.currentRow()+(key==Qt::Key_Down?1:-1);i>=0&&i<list.count();i+=key==Qt::Key_Down?1:-1)
                if(!list.item(i)->isHidden()){list.setCurrentRow(i);break;}
        });
    }
    filter.setFocus();
    if(dialog.exec()!=QDialog::Accepted||!list.currentItem())return;
    if(!outline){
        const auto item=list.currentItem();
        const auto pinned=item->data(Qt::UserRole).toString();
        openFile(QDir(root).filePath(pinned.isEmpty()?item->text():pinned));return;
    }
    QTextCursor cursor(n->document());cursor.setPosition(list.currentItem()->data(Qt::UserRole).toInt());selectCursor(n,cursor,true);
}
void MainWindow::insertDateSeparator(){
    auto n=current();if(!n)return;
    if(n->rich){n->rich->insertDateSeparator();n->rich->setFocus();}
    else if(n->plain){n->plain->insertDateSeparator();n->plain->setFocus();}
}
void MainWindow::insertTimestamp(){
    auto n=current();if(!n)return;
    if(n->rich){n->rich->insertTimestamp();n->rich->setFocus();}
    else if(n->plain){n->plain->insertTimestamp();n->plain->setFocus();}
}
void MainWindow::insertSectionSeparator(){
    auto n=current();if(!n)return;
    if(n->rich){n->rich->insertSectionSeparator();n->rich->setFocus();}
    else if(n->plain){n->plain->insertSectionSeparator();n->plain->setFocus();}
}
void MainWindow::refreshOutline(){
    if(!outlineTree)return;
    outlineTree->clear();
    auto n=current();
    const auto entries=collectOutline(n);
    if(outlineCount)outlineCount->setText(t("%1 项").arg(entries.size()));
    const bool empty=entries.isEmpty();
    outlineTree->setVisible(!empty);
    if(outlineEmpty)outlineEmpty->setVisible(empty);
    if(empty)return;

    const bool dark=Theme::isDark();
    const QColor lineColor=dark?QColor(QStringLiteral("#6e7787")):QColor(QStringLiteral("#7b8c83"));
    const QColor groupColor=dark?QColor(QStringLiteral("#8ad8b0")):QColor(QStringLiteral("#1f573d"));
    QFont lineFont(QStringLiteral("Consolas"),8);
    QFont groupFont=outlineTree->font();groupFont.setBold(true);

    auto decorateEntry=[&](QTreeWidgetItem *item,const OutlineEntry &e){
        item->setText(0,e.title);
        item->setText(1,QStringLiteral("L%1").arg(e.lineNumber));
        item->setTextAlignment(1,Qt::AlignRight|Qt::AlignVCenter);
        item->setForeground(1,lineColor);
        item->setFont(1,lineFont);
        item->setData(0,Qt::UserRole,e.position);
        item->setData(0,Qt::UserRole+1,e.lineNumber);
        item->setToolTip(0,QStringLiteral("%1  (第 %2 行)").arg(e.title).arg(e.lineNumber));
    };

    bool hasDates=false;
    for(const auto &e:entries)if(e.kind==OutlineEntry::DateSeparator){hasDates=true;break;}

    if(hasDates){
        struct DateBucket {
            OutlineEntry entry;
            QVector<OutlineEntry> children;
        };
        struct MonthBucket {
            QString month;
            QVector<DateBucket> dates;
        };
        QVector<OutlineEntry> leading;
        QVector<MonthBucket> months;
        QHash<QString,int> monthIndex;
        DateBucket *lastDate=nullptr;

        for(const auto &e:entries){
            if(e.kind==OutlineEntry::DateSeparator){
                int idx=monthIndex.value(e.group,-1);
                if(idx<0){
                    idx=months.size();
                    monthIndex.insert(e.group,idx);
                    months.append({e.group,{}});
                }
                months[idx].dates.append({e,{}});
                lastDate=&months[idx].dates.last();
            } else if(lastDate){
                lastDate->children.append(e);
            } else {
                leading.append(e);
            }
        }

        auto addLeading=[&]{
            if(leading.isEmpty())return;
            auto groupItem=new QTreeWidgetItem(outlineTree);
            groupItem->setText(0,t("前置章节 (%1)").arg(leading.size()));
            groupItem->setFont(0,groupFont);groupItem->setForeground(0,groupColor);
            groupItem->setData(0,Qt::UserRole,-1);
            for(const auto &e:leading){
                auto child=new QTreeWidgetItem(groupItem);
                decorateEntry(child,e);
            }
            groupItem->setExpanded(entries.size()<=25);
        };
        auto addMonth=[&](const MonthBucket &mb,bool expand){
            auto monthItem=new QTreeWidgetItem(outlineTree);
            monthItem->setText(0,QStringLiteral("%1  (%2)").arg(mb.month).arg(mb.dates.size()));
            monthItem->setFont(0,groupFont);monthItem->setForeground(0,groupColor);
            monthItem->setData(0,Qt::UserRole,-1);
            const int dCount=mb.dates.size();
            for(int i=0;i<dCount;++i){
                const auto &db=mb.dates.at(outlineReverse?(dCount-1-i):i);
                auto dateItem=new QTreeWidgetItem(monthItem);
                decorateEntry(dateItem,db.entry);
                for(const auto &sub:db.children){
                    auto subItem=new QTreeWidgetItem(dateItem);
                    decorateEntry(subItem,sub);
                }
                if(!db.children.isEmpty())dateItem->setExpanded(true);
            }
            monthItem->setExpanded(expand);
        };

        if(!outlineReverse)addLeading();
        const int mCount=months.size();
        for(int i=0;i<mCount;++i){
            const auto &mb=months.at(outlineReverse?(mCount-1-i):i);
            const bool expand=(entries.size()<=25)||(outlineReverse?i==0:i==mCount-1);
            addMonth(mb,expand);
        }
        if(outlineReverse)addLeading();
    } else {
        if(outlineReverse){
            for(int i=entries.size()-1;i>=0;--i){
                const auto &e=entries.at(i);
                auto item=new QTreeWidgetItem(outlineTree);
                decorateEntry(item,e);
                if(e.level>1)item->setText(0,QString((e.level-1)*2,u' ')+e.title);
            }
        } else {
            QVector<QPair<int,QTreeWidgetItem*>> stack;
            for(const auto &e:entries){
                while(!stack.isEmpty()&&stack.last().first>=e.level)stack.removeLast();
                auto item=stack.isEmpty()?new QTreeWidgetItem(outlineTree):new QTreeWidgetItem(stack.last().second);
                decorateEntry(item,e);
                stack.append({e.level,item});
            }
            outlineTree->expandAll();
        }
    }
    if(outlineFilter&&!outlineFilter->text().trimmed().isEmpty())filterOutline();
}
void MainWindow::filterOutline(){
    if(!outlineTree||!outlineFilter)return;
    const QString query=outlineFilter->text().trimmed();
    for(int i=0;i<outlineTree->topLevelItemCount();++i)applyTreeFilter(outlineTree->topLevelItem(i),query);
}
void MainWindow::jumpToOutlineItem(QTreeWidgetItem *item){
    if(!item)return;
    const int pos=item->data(0,Qt::UserRole).toInt();
    if(pos<0){
        item->setExpanded(!item->isExpanded());
        return;
    }
    auto n=current();if(!n||!n->document())return;
    QTextCursor cursor(n->document());
    cursor.setPosition(qBound(0,pos,qMax(0,n->document()->characterCount()-1)));
    selectCursor(n,cursor,true);
    const int line=cursor.blockNumber()+1;
    state->setText(t("已跳转到第 %1 行").arg(line));
}
void MainWindow::copyCode(){
    auto n=current();if(!n)return;
    QStringList lines;
    if(n->rich){
        auto f=n->rich->textCursor().currentFrame();
        if(f&&f->frameFormat().stringProperty(NoteEditor::SpecialKind)==t("code"))
            for(auto it=f->begin();!it.atEnd();++it)if(it.currentBlock().isValid())lines.append(it.currentBlock().text());
    }else{
        const QRegularExpression fence(t("^ {0,3}(`{3,}|~{3,})(.*)$"));
        QString marker;const int at=n->plain->textCursor().blockNumber();
        for(auto b=n->document()->begin();b.isValid();b=b.next()){
            const auto f=fence.match(b.text());
            if(marker.isEmpty()){
                if(b.blockNumber()>at)break;
                if(f.hasMatch())marker=f.captured(1);
            }else if(f.hasMatch()&&f.captured(1).startsWith(marker)&&f.captured(2).trimmed().isEmpty()){
                if(b.blockNumber()>=at)break;
                marker.clear();lines.clear();
            }else lines.append(b.text());
        }
    }
    if(lines.isEmpty()){state->setText(t("请将光标放入代码块"));return;}
    QApplication::clipboard()->setText(lines.join(u'\n').replace(QChar::LineSeparator,u'\n'));
    state->setText(t("已复制整个代码块"));
}

void MainWindow::jumpToResult(QListWidgetItem *item){
    const auto query=item->data(Qt::UserRole+1).toString();
    if(!openFile(item->data(Qt::UserRole).toString())||!current())return;
    auto n=current();
    const auto cursor=n->document()->find(query);
    if(!cursor.isNull()){
        selectCursor(n,cursor);
        state->setText(t("已定位到第 %1 行").arg(cursor.blockNumber()+1));
    }else state->setText(t("匹配文件名或 Markdown 源码"));
}
