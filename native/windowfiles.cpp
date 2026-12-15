#include "window.h"
#include "history.h"
#include "theme.h"
namespace {
QString t(const char *value){return QString::fromUtf8(value);}
bool userPath(const QString &root,const QString &path) {
    if(!Storage::withinWorkspace(root,path))return false;
    for(const auto &part:QDir(root).relativeFilePath(path).split(u'/'))if(part.startsWith(u'.')&&part!=t("."))return false;
    return true;
}
QString rebasedUrl(const QString &name,const QString &before,const QString &after) {
    const QUrl url(name);if(!url.isRelative()||url.path().isEmpty())return name;
    const auto absolute=QUrl::fromLocalFile(before+u'/').resolved(url);
    if(!absolute.isLocalFile())return name;
    QUrl relative;relative.setPath(QDir(after).relativeFilePath(absolute.toLocalFile()));relative.setFragment(url.fragment());relative.setQuery(url.query());return QString::fromLatin1(relative.toEncoded());
}
}
QString Storage::rebaseMarkdown(const QString &markdown,const QString &before,const QString &after) {
    if(before==after)return markdown;
    QStringList lines=markdown.split(u'\n');QChar fence;int fenceLength=0;
    const QRegularExpression fencePattern(t("^\\s*(`{3,}|~{3,})"));
    const QRegularExpression links(t("(!?\\[[^\\]]*\\]\\()(<[^>]+>|[^\\s)]+)([^)]*\\))"));
    for(auto &line:lines) {
        const auto marker=fencePattern.match(line);
        if(marker.hasMatch()){const auto run=marker.captured(1);if(fence.isNull()){fence=run[0];fenceLength=run.size();}else if(run[0]==fence&&run.size()>=fenceLength)fence=QChar();continue;}
        if(!fence.isNull())continue;
        auto iterator=links.globalMatch(line);QList<QPair<QPair<int,int>,QString>> changes;
        while(iterator.hasNext()){const auto match=iterator.next();auto name=match.captured(2);if(name.startsWith(u'<'))name=name.mid(1,name.size()-2);const auto next=rebasedUrl(name,before,after);changes.append({{int(match.capturedStart(2)),int(match.capturedLength(2))},next});}
        for(auto it=changes.crbegin();it!=changes.crend();++it)line.replace(it->first.first,it->first.second,it->second);
    }
    return lines.join(u'\n');
}
namespace {
void relocateDocument(NoteTab *note,const QString &destination) {
    if(!note->rich)return;
    const auto before=QFileInfo(note->path).absolutePath(),after=QFileInfo(destination).absolutePath();
    struct Link {int position,length;QTextCharFormat format;};
    QList<Link> changes;
    auto document=note->document();
    for(auto block=document->begin();block.isValid();block=block.next()){
        for(auto it=block.begin();!it.atEnd();++it){
            const auto fragment=it.fragment();
            auto format=fragment.charFormat();
            if(format.isImageFormat()){
                auto image=format.toImageFormat();
                const auto old=image.name(),name=rebasedUrl(old,before,after);
                if(name==old)continue;
                const auto resource=document->resource(QTextDocument::ImageResource,QUrl(old));
                if(resource.isValid())document->addResource(QTextDocument::ImageResource,QUrl(name),resource);
                image.setName(name);format=image;
            }else if(format.isAnchor()){
                const auto old=format.anchorHref(),name=rebasedUrl(old,before,after);
                if(name==old)continue;
                format.setAnchorHref(name);
            }else continue;
            changes.append({fragment.position(),fragment.length(),format});
        }
    }
    for(const auto &change:changes){
        QTextCursor cursor(document);cursor.setPosition(change.position);
        cursor.setPosition(change.position+change.length,QTextCursor::KeepAnchor);
        cursor.setCharFormat(change.format);
    }
    document->setBaseUrl(QUrl::fromLocalFile(after+u'/'));
    // Old image URLs in undo records would point at the former directory.
    if(!changes.isEmpty())document->clearUndoRedoStacks();
}
}
void MainWindow::updateTab(NoteTab *note) {
    const int index=tabs->indexOf(note->widget);if(index<0)return;
    const auto name=QFileInfo(note->path).fileName();
    const bool dirty=(!note->deferred&&note->document()->isModified())||note->layoutDirty;
    tabs->setTabText(index,(note->draft?t("● 临时 · "):QString())+name+(dirty?t(" *"):QString()));
    const bool dark=Theme::isDark();
    const QColor draftCol=dark?QColor(t("#f0ab54")):QColor(t("#b56812"));
    const QColor dirtyCol=dark?QColor(t("#f27979")):QColor(t("#bd3535"));
    tabs->tabBar()->setTabTextColor(index,note->draft?draftCol:dirty?dirtyCol:QColor());
    tabs->setTabToolTip(index,note->draft?t("尚未保存到正式目录；已在当前工作区内保留临时备份。\nCtrl+S 选择保存位置。\n")+note->path:note->path);
    if(current()==note){setWindowTitle(name+t("  —  nodepad+++"));updateStatus();}
}
bool MainWindow::eventFilter(QObject *object,QEvent *event) {
    if(event->type()==QEvent::Resize&&object->objectName()==t("mainTools")){
        auto bar=static_cast<QToolBar*>(object);
        const int available=static_cast<QResizeEvent*>(event)->size().width();
        const bool compact=available<850;
        for(auto button:bar->findChildren<QToolButton*>(QString(),Qt::FindDirectChildrenOnly)){
            if(button==bulletListButton||button==numberListButton||button==checkListButton||button->property("compactLabel").toBool())
                button->setToolButtonStyle(compact?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon);
        }
    }
    if(event->type()==QEvent::MouseButtonRelease){
        auto note=current();
        if(note&&((note->plain&&object==note->plain->viewport())||(note->rich&&object==note->rich->viewport()))){
            if(!flowApplying&&note->plain&&object==note->plain->viewport())flowCursorTimer.start();
            bubbleTimer.start();
        }
    }
    if(event->type()==QEvent::KeyPress&&selectionBubble&&selectionBubble->isVisible()){
        if(static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape)selectionBubble->hide();
    }
    if(event->type()==QEvent::Resize&&object==this&&selectionBubble&&selectionBubble->isVisible())updateSelectionBubble();
    if(event->type()==QEvent::MouseButtonDblClick&&(object==tabs||object==tabs->tabBar())) {
        const auto mouse=static_cast<QMouseEvent*>(event);
        const auto point=tabs->tabBar()->mapFrom(qobject_cast<QWidget*>(object),mouse->pos());
        if(mouse->button()==Qt::LeftButton&&point.y()>=0&&point.y()<qMax(30,tabs->tabBar()->height())&&tabs->tabBar()->tabAt(point)<0){newNote(false);return true;}
    }
    return QMainWindow::eventFilter(object,event);
}
void MainWindow::fileContextMenu(const QPoint &point) {
    const auto index=tree->indexAt(point);const auto path=index.isValid()?files->filePath(index):root;if(path.isEmpty())return;
    if(index.isValid())tree->setCurrentIndex(index);
    QMenu menu(this);auto open=menu.addAction(QFileInfo(path).isDir()?t("打开目录"):t("打开"));
    auto locate=menu.addAction(t("在文件资源管理器中显示"));menu.addSeparator();auto copyPath=menu.addAction(t("复制完整路径"));auto copyName=menu.addAction(t("复制名称"));
    menu.addSeparator();auto remove=menu.addAction(t("删除（移到回收站）"));remove->setObjectName(t("deleteFile"));remove->setEnabled(index.isValid()&&userPath(root,path)&&QFileInfo(path).canonicalFilePath().compare(QFileInfo(root).canonicalFilePath(),Qt::CaseInsensitive)!=0&&!QFileInfo(path).isSymLink());
    const auto chosen=menu.exec(tree->viewport()->mapToGlobal(point));
    if(chosen==remove)trashPath(path);
    else if(chosen==copyPath)QApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    else if(chosen==copyName)QApplication::clipboard()->setText(QFileInfo(path).fileName());
    else if(chosen==open){if(QFileInfo(path).isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(path));else openFile(path);}
    else if(chosen==locate) {
#ifdef Q_OS_WIN
        if(QFileInfo(path).isFile())QProcess::startDetached(t("explorer.exe"),{t("/select,"),QDir::toNativeSeparators(path)});
        else QDesktopServices::openUrl(QUrl::fromLocalFile(path));
#else
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).isDir()?path:QFileInfo(path).absolutePath()));
#endif
    }
}
bool MainWindow::trashPath(const QString &path) {
    const QFileInfo info(path);const auto source=info.absoluteFilePath();
    if(!info.exists()||info.isSymLink()||!userPath(root,source)||info.canonicalFilePath().compare(QFileInfo(root).canonicalFilePath(),Qt::CaseInsensitive)==0){report(t("只能删除工作区内的普通文件或文件夹，不能删除工作区根目录和内部状态目录。"));return false;}
    const bool directory=info.isDir();
    QMessageBox confirm(QMessageBox::Question,t("删除确认"),t("将%1移到工作区回收站？\n\n%2\n\n%3").arg(directory?t("文件夹"):t("文件"),QDir::toNativeSeparators(source),directory?t("文件夹内的全部内容都会一起移动；已打开的相关笔记将保存后关闭。"):t("已打开的此文件将保存后关闭。图片资源会保留。")),QMessageBox::Yes|QMessageBox::No,this);
    confirm.button(QMessageBox::Yes)->setText(t("移到回收站"));confirm.button(QMessageBox::No)->setText(t("取消"));confirm.setDefaultButton(QMessageBox::No);
    if(confirm.exec()!=QMessageBox::Yes)return false;
    auto matches=[&](const QString &candidate){return candidate.compare(source,Qt::CaseInsensitive)==0||(directory&&candidate.startsWith(source+u'/',Qt::CaseInsensitive));};
    QList<NoteTab*> affected;for(auto note:notes.values())if(matches(note->path)||matches(note->sourcePath)){if(!saveTab(note)||(!matches(note->path)&&!matches(note->sourcePath)))return false;affected.append(note);}
    const auto recycle=QDir(root).filePath(t(".nodepad/trash"));
    const auto entry=QDir(recycle).filePath(QDateTime::currentDateTime().toString(t("yyyyMMdd-HHmmss-"))+QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto target=QDir(entry).filePath(info.fileName());const auto record=QDir(entry).filePath(t(".recovery.json"));
    const auto oldLayout=Storage::layoutPath(source),newLayout=Storage::layoutPath(target);
    if(!Storage::withinWorkspace(root,entry)||!Storage::withinWorkspace(root,target)||!Storage::withinWorkspace(root,record)||(!directory&&!Storage::withinWorkspace(root,oldLayout))||!QDir().mkpath(entry)){report(t("无法在工作区内创建回收站目录。"));return false;}
    // A manifest is written before moving anything, so the original location is recoverable.
    QSaveFile manifest(record);const auto metadata=QJsonDocument(QJsonObject{{t("originalPath"),source},{t("name"),info.fileName()},{t("isDirectory"),directory},{t("deletedAt"),QDateTime::currentDateTime().toString(Qt::ISODate)}}).toJson();
    if(!manifest.open(QIODevice::WriteOnly)||manifest.write(metadata)!=metadata.size()||!manifest.commit()){report(t("无法写入回收站恢复记录，已取消删除。"));return false;}
    const bool moved=directory?QDir().rename(source,target):QFile::rename(source,target);
    if(!moved){report(t("无法移动到回收站，文件可能正被其他程序占用。原件未删除。"));return false;}
    if(!directory&&QFileInfo::exists(oldLayout)&&!QFile::rename(oldLayout,newLayout)) {
        const bool restored=QFile::rename(target,source);report(restored?t("布局文件无法移动，已取消删除。原件保留。"):t("布局文件无法移动，正文保留在：\n")+target);return false;
    }
    {QScopedValueRollback<bool> guard(changingWorkspace,true);for(auto note:affected)closeTab(tabs->indexOf(note->widget));}
    if(!current()&&tabs->count())activateTab();
    remember();state->setText(t("已移到工作区回收站：")+info.fileName());return true;
}
bool MainWindow::saveCopy(NoteTab *note,const QString &path,bool adopt) {
    const auto destination=QFileInfo(path).absoluteFilePath();
    if(!userPath(root,destination)){report(t("请保存到工作区内的正式目录，不能保存到内部备份目录。"));return false;}
    const auto suffix=note->rich||note->markdownSource?t("md"):t("txt");
    if(QFileInfo(destination).suffix().compare(suffix,Qt::CaseInsensitive)!=0){report(t("请使用 .")+suffix+t(" 扩展名保存当前文件。"));return false;}
    for(auto other:notes)if(other!=note&&other->path.compare(destination,Qt::CaseInsensitive)==0){report(t("目标文件已在其他标签页打开，请先关闭该标签页。"));return false;}
    if(note->path.compare(destination,Qt::CaseInsensitive)==0){
        if(note->autoSavePaused){report(t("请为本地修改选择另一个文件名。"));return false;}
        return saveTab(note);
    }
    auto content=note->rich?note->rich->markdown():note->plain->toPlainText();
    if(note->rich||note->markdownSource)content=Storage::rebaseMarkdown(content,QFileInfo(note->path).absolutePath(),QFileInfo(destination).absolutePath());
    const auto bytes=note->encode(content);
    auto disk=Storage::snapshot(destination),layoutDisk=Storage::snapshot(Storage::layoutPath(destination));QString error;
    const bool saved=note->rich?Storage::saveMarkdown(destination,bytes,note->rich->layout(),disk,layoutDisk,&error):Storage::save(destination,bytes,disk,&error);
    if(!saved){report(error);return false;}
    if(adopt) {
        const auto previous=note->path;const bool draft=note->draft;
        relocateDocument(note,destination);
        if(note->markdownSource&&note->plain->toPlainText()!=content)note->plain->setPlainText(content);
        note->importOrigin={};
        note->path=destination;note->sourcePath=destination;note->draft=false;note->layoutDirty=false;note->autoSavePaused=false;note->disk=disk;note->layoutDisk=layoutDisk;note->document()->setModified(false);note->saveTimer->stop();
        if(draft){if(Storage::withinWorkspace(root,previous))QFile::remove(previous);if(Storage::withinWorkspace(root,Storage::layoutPath(previous)))QFile::remove(Storage::layoutPath(previous));}
        updateTab(note);selectCurrentFile();remember();state->setText(t("已保存到本地：")+QDir(root).relativeFilePath(destination));
    } else state->setText(t("已另存副本：")+destination);
    return true;
}
bool MainWindow::moveFile(const QString &sourcePath,const QString &folderPath) {
    const auto source=QFileInfo(sourcePath).absoluteFilePath(),folder=QFileInfo(folderPath).absoluteFilePath();
    if(!userPath(root,source)||!userPath(root,folder)||!QFileInfo(source).isFile()||!QFileInfo(folder).isDir()){report(t("只能将工作区内的普通文件拖到正式目录中。"));return false;}
    const auto target=QDir(folder).filePath(QFileInfo(source).fileName());if(source.compare(target,Qt::CaseInsensitive)==0)return true;
    if(QFileInfo::exists(target)||QFileInfo::exists(Storage::layoutPath(target))){report(t("目标目录已有同名文件，已取消移动。"));return false;}
    NoteTab *opened=nullptr;for(auto note:notes.values())if(note->path.compare(source,Qt::CaseInsensitive)==0){opened=note;if(!saveTab(note)||note->path.compare(source,Qt::CaseInsensitive)!=0)return false;break;}
    const auto originalSnapshot=Storage::snapshot(source);
    if(opened&&!opened->deferred&&(opened->disk!=originalSnapshot||opened->layoutDisk!=Storage::snapshot(Storage::layoutPath(source)))){report(t("原文件已被外部修改，请重新打开后再移动。"));return false;}
    QString readError;const auto original=Storage::read(source,&readError);if(!readError.isEmpty()){report(readError);return false;}QByteArray bytes=original;const bool markdown=QFileInfo(source).suffix().compare(t("md"),Qt::CaseInsensitive)==0;
    if(markdown){QStringDecoder decode(QStringDecoder::Utf8);decode(original);if(decode.hasError()){report(t("该 MD 不是有效 UTF-8，请转换编码后再移动。"));return false;}bytes=Storage::rebaseMarkdown(QString::fromUtf8(original),QFileInfo(source).absolutePath(),folder).toUtf8();if(original.startsWith("\xef\xbb\xbf"))bytes.prepend("\xef\xbb\xbf");}
    else if(QFileInfo(source).suffix().compare(t("txt"),Qt::CaseInsensitive)!=0){report(t("拖动移动目前支持 MD 和 TXT 文件。HTML 请先保存为 MD。"));return false;}
    auto disk=Storage::snapshot(target),layoutDisk=Storage::snapshot(Storage::layoutPath(target));QString error;
    const bool saved=markdown?Storage::saveMarkdown(target,bytes,Storage::readLayout(source,original),disk,layoutDisk,&error):Storage::save(target,bytes,disk,&error);
    if(!saved){if(Storage::withinWorkspace(root,target))QFile::remove(target);if(Storage::withinWorkspace(root,Storage::layoutPath(target)))QFile::remove(Storage::layoutPath(target));report(error);return false;}
    if(Storage::snapshot(source).hash!=originalSnapshot.hash||!QFile::remove(source)){QFile::remove(target);QFile::remove(Storage::layoutPath(target));report(t("原文件已改变或无法移除，已取消移动，原件保留。"));return false;}
    const auto oldLayout=Storage::layoutPath(source);if(Storage::withinWorkspace(root,oldLayout))QFile::remove(oldLayout);
    const int pinned=favorites.indexOf(QDir(root).relativeFilePath(source));
    if(pinned>=0)favorites[pinned]=QDir(root).relativeFilePath(target);
    History::relocate(root,source,target);
    if(opened&&opened->deferred){opened->path=target;opened->sourcePath=target;updateTab(opened);}
    else if(opened){relocateDocument(opened,target);if(opened->markdownSource&&bytes!=original){auto content=QString::fromUtf8(bytes);if(content.startsWith(QChar(0xfeff)))content.remove(0,1);content.replace(t("\r\n"),t("\n"));opened->plain->setPlainText(content);}opened->path=target;opened->sourcePath=target;opened->disk=disk;opened->layoutDisk=layoutDisk;opened->document()->setModified(false);opened->saveTimer->stop();updateTab(opened);}
    remember();state->setText(t("已移动到：")+QDir(root).relativeFilePath(target));return true;
}
