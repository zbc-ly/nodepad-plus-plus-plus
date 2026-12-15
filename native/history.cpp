#include "history.h"
#include "window.h"

namespace {
QString t(const char *s){return QString::fromUtf8(s);}
QString directory(const QString &root,const QString &path){
    const auto key=QDir(root).relativeFilePath(path).toCaseFolded().toUtf8();
    const auto hash=QString::fromLatin1(Storage::fromBytes(key).hash.toHex());
    return QDir(root).filePath(t(".nodepad/history/")+hash);
}
struct Revision {
    QByteArray bytes;
    QJsonObject layout;
    bool valid=false;
};
Revision revision(const QString &path,const QString &root,const QString &destination){
    Revision result;
    QFile f(path);
    if(!Storage::writablePath(path)||!f.open(QIODevice::ReadOnly))return result;
    QDataStream in(&f);in.setVersion(QDataStream::Qt_6_8);
    QByteArray checksum,compressed;
    QString originalFolder;
    in>>checksum>>compressed>>result.layout>>originalFolder;
    if(in.status()!=QDataStream::Ok)return result;
    result.bytes=qUncompress(compressed);
    result.valid=Storage::fromBytes(result.bytes).hash==checksum;
    if(result.valid&&QFileInfo(destination).suffix().compare(t("md"),Qt::CaseInsensitive)==0){
        const auto before=QDir(root).absoluteFilePath(originalFolder);
        const auto after=QFileInfo(destination).absolutePath();
        if(QDir::cleanPath(before)!=after){
            const bool bom=result.bytes.startsWith("\xef\xbb\xbf");
            result.bytes=Storage::rebaseMarkdown(QString::fromUtf8(result.bytes),QDir::cleanPath(before),after).toUtf8();
            if(bom)result.bytes.prepend("\xef\xbb\xbf");
        }
    }
    return result;
}
}
QStringList History::entries(const QString &root,const QString &path){
    QDir dir(directory(root,path));QStringList files;
    if(!Storage::withinWorkspace(root,dir.path()))return files;
    for(const auto &name:dir.entryList({t("*.rev")},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::Reversed))
        files.append(dir.filePath(name));
    return files;
}
void History::record(const QString &root,const QString &path,const QByteArray &oldBytes,const QByteArray &checksum){
    if(oldBytes.isEmpty()||QDir(root).relativeFilePath(path).startsWith(t(".nodepad/"),Qt::CaseInsensitive))return;
    const auto suffix=QFileInfo(path).suffix().toLower();
    if(suffix!=t("txt")&&suffix!=t("md"))return;
    const auto dest=directory(root,path);
    if(!Storage::writablePath(dest)||!QDir().mkpath(dest))return;
    const auto stamp=QDateTime::currentDateTimeUtc().toString(t("yyyyMMddHHmmsszzz"));
    QSaveFile f(QDir(dest).filePath(stamp+u'-'+QUuid::createUuid().toString(QUuid::Id128)+t(".rev")));
    if(!f.open(QIODevice::WriteOnly))return;
    QDataStream out(&f);out.setVersion(QDataStream::Qt_6_8);
    out<<checksum<<qCompress(oldBytes,1)<<(suffix==t("md")?Storage::readLayout(path,oldBytes,nullptr,checksum):QJsonObject())<<QDir(root).relativeFilePath(QFileInfo(path).absolutePath());
    if(out.status()!=QDataStream::Ok||!f.commit())return;
    const auto files=entries(root,path);
    for(int i=30;i<files.size();++i)QFile::remove(files.at(i));
}
void History::relocate(const QString &root,const QString &before,const QString &after){
    const auto source=directory(root,before),dest=directory(root,after);
    if(!QDir(source).exists()||!Storage::writablePath(source)||!Storage::writablePath(dest)||source==dest)return;
    if(!QDir(dest).exists()){QDir().rename(source,dest);return;}
    for(const auto &file:entries(root,before))QFile::rename(file,QDir(dest).filePath(QFileInfo(file).fileName()));
}
void MainWindow::showHistory(){
    auto n=current();if(!n)return;
    if(n->draft){state->setText(t("保存到正式目录后即可使用历史版本"));return;}
    if(!saveTab(n))return;
    const auto versions=History::entries(root,n->path);
    if(versions.isEmpty()){state->setText(t("此文件还没有历史版本"));return;}
    QDialog dialog(this);dialog.setWindowTitle(t("本地历史 · ")+QFileInfo(n->path).fileName());dialog.resize(1080,660);
    QVBoxLayout layout(&dialog);
    auto selector=new QComboBox;selector->setObjectName(t("revisionList"));
    for(const auto &path:versions){
        auto date=QDateTime::fromString(QFileInfo(path).fileName().left(17),t("yyyyMMddHHmmsszzz"));
        date.setTimeZone(QTimeZone::UTC);
        selector->addItem(date.toLocalTime().toString(t("yyyy-MM-dd  HH:mm:ss.zzz")));
    }
    layout.addWidget(selector);
    auto hint=new QLabel;layout.addWidget(hint);
    auto headers=new QHBoxLayout;
    headers->addWidget(new QLabel(t("历史版本")),1);
    headers->addWidget(new QLabel(t("当前版本")),1);
    layout.addLayout(headers);
    auto panes=new QSplitter;layout.addWidget(panes,1);
    auto oldView=new QPlainTextEdit,nowView=new QPlainTextEdit;
    for(auto view:{oldView,nowView}){
        view->setReadOnly(true);view->setLineWrapMode(QPlainTextEdit::NoWrap);panes->addWidget(view);
    }
    QDialogButtonBox buttons(QDialogButtonBox::Close);
    buttons.button(QDialogButtonBox::Close)->setText(t("关闭"));
    auto restore=buttons.addButton(t("恢复所选版本"),QDialogButtonBox::AcceptRole);
    layout.addWidget(&buttons);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(restore,&QPushButton::clicked,&dialog,&QDialog::accept);
    const auto disk=Storage::read(n->path);
    nowView->setPlainText(QString::fromUtf8(disk));
    Revision selected;
    auto preview=[&]{
        selected=revision(versions.at(selector->currentIndex()),root,n->path);
        restore->setEnabled(selected.valid&&selected.bytes!=disk);
        oldView->setPlainText(QString::fromUtf8(selected.bytes));
        if(!selected.valid){hint->setText(t("历史文件读取失败"));return;}
        auto left=oldView->document()->firstBlock(),right=nowView->document()->firstBlock();
        int line=1;
        while(left.isValid()&&right.isValid()&&left.text()==right.text()){left=left.next();right=right.next();++line;}
        auto mark=[](QPlainTextEdit *view,QTextBlock b,QColor color){
            view->setExtraSelections({});
            if(!b.isValid())return;
            QTextEdit::ExtraSelection mark;mark.cursor=QTextCursor(b);mark.format.setProperty(QTextFormat::FullWidthSelection,true);
            mark.format.setBackground(color);view->setExtraSelections({mark});view->setTextCursor(mark.cursor);view->centerCursor();
        };
        mark(oldView,left,QColor(230,130,65,65));mark(nowView,right,QColor(34,170,110,65));
        hint->setText(t("左侧为历史版本，右侧为当前文件   ·   ")+
            (left.isValid()||right.isValid()?t("首处差异在第 %1 行").arg(line):t("正文一致")));
    };
    connect(selector,&QComboBox::currentIndexChanged,&dialog,preview);preview();
    if(dialog.exec()!=QDialog::Accepted||!selected.valid)return;
    QString error;
    if(n->disk!=Storage::fromBytes(disk)){report(t("文件已在外部更改，请重新打开。"));return;}
    bool bodySaved=false;
    const bool ok=n->rich||n->markdownSource?
        Storage::saveMarkdown(n->path,selected.bytes,selected.layout,n->disk,n->layoutDisk,&error,&bodySaved):
        Storage::save(n->path,selected.bytes,n->disk,&error);
    if(ok||bodySaved)loadEditor(n->path,n,n->mode);
    if(!ok)report(error);
    else state->setText(t("已恢复历史版本"));
}
