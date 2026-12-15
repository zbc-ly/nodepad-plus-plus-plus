#include "window.h"

namespace {
QString t(const char *s){return QString::fromUtf8(s);}
void selectCursor(NoteTab *n,const QTextCursor &cursor){
    if(n->rich){n->rich->setTextCursor(cursor);n->rich->ensureCursorVisible();}
    else {n->plain->setTextCursor(cursor);n->plain->ensureCursorVisible();}
    n->widget->setFocus();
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
        const QRegularExpression heading(t("^ {0,3}(#{1,6})\\s+(.+)$"));
        const QRegularExpression fence(t("^ {0,3}(`{3,}|~{3,})(.*)$"));
        QString marker;
        for(auto b=n->document()->begin();b.isValid();b=b.next()){
            int level=b.blockFormat().headingLevel();QString title=b.text();
            if(n->plain){
                auto f=fence.match(title);
                if(f.hasMatch()){
                    if(marker.isEmpty())marker=f.captured(1);
                    else if(f.captured(1).startsWith(marker)&&f.captured(2).trimmed().isEmpty())marker.clear();
                    continue;
                }
                if(!marker.isEmpty())continue;
                auto h=heading.match(title);level=h.capturedLength(1);title=h.captured(2);
            }
            if(level<=0)continue;
            auto item=new QListWidgetItem(QString((level-1)*3,u' ')+title,&list);
            item->setData(Qt::UserRole,b.position());
        }
        if(!list.count()){state->setText(t("当前文档没有标题"));return;}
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
    QTextCursor cursor(n->document());cursor.setPosition(list.currentItem()->data(Qt::UserRole).toInt());selectCursor(n,cursor);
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
