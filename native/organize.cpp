#include "storage.h"
namespace Storage {
QString unifiedImageUrl(const QString &root,const QString &base,const QString &name) {
    if(root.isEmpty()||base.isEmpty())return name;
    const auto url=QUrl::fromLocalFile(base.endsWith(u'/')?base:base+u'/').resolved(QUrl(name));if(!url.isLocalFile())return name;
    const auto legacy=QDir(root).filePath(QStringLiteral("assets"))+u'/';const auto file=QDir::cleanPath(url.toLocalFile());
    if(!file.startsWith(legacy,Qt::CaseInsensitive))return name;
    const auto replacement=QDir(root).filePath(QStringLiteral(".nodepad/assets/")+file.mid(legacy.size()));
    if(!withinWorkspace(root,replacement)||!QFileInfo(replacement).isFile())return name;
    QUrl relative;relative.setPath(QDir(base).relativeFilePath(replacement));relative.setQuery(url.query());relative.setFragment(url.fragment());return QString::fromLatin1(relative.toEncoded());
}
namespace {
class Organizer {
public:
    QString root;QString *error;
    bool fail(const QString &message){if(error)*error=message;return false;}
    bool safe(const QString &path){return withinWorkspace(root,path)&&!QFileInfo(path).isSymLink();}
    bool write(const QString &path,const QByteArray &bytes) {
        if(!safe(path)||!safe(QFileInfo(path).absolutePath())||!QDir().mkpath(QFileInfo(path).absolutePath()))return fail(QStringLiteral("辅助目录无效或无法创建：")+path);
        QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())return fail(QStringLiteral("无法写入：")+path+u'\n'+file.errorString());return true;
    }
    bool merge(const QString &source,const QString &target,bool archiveConflict) {
        if(!QFileInfo::exists(source))return true;
        if(!safe(source)||!safe(target))return fail(QStringLiteral("辅助目录包含无效链接，已停止整理：")+source);
        if(!QDir().mkpath(QFileInfo(target).absolutePath()))return fail(QStringLiteral("无法创建：")+target);
        const bool directory=QFileInfo(source).isDir();
        if(!QFileInfo::exists(target)) {
            if(directory?QDir().rename(source,target):QFile::rename(source,target))return true;
            return fail(QStringLiteral("无法移动辅助文件，请关闭占用它的程序后重试：")+source);
        }
        if(directory&&QFileInfo(target).isDir()) {
            for(const auto &entry:QDir(source).entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot))if(!merge(entry.absoluteFilePath(),QDir(target).filePath(entry.fileName()),archiveConflict))return false;
            if(QDir().rmdir(source))return true;
            return fail(QStringLiteral("无法移除空目录：")+source);
        }
        if(!directory&&QFileInfo(target).isFile()) {
            QString a,b;const auto before=read(source,&a),after=read(target,&b);
            if(!a.isEmpty()||!b.isEmpty())return fail(QStringLiteral("无法读取辅助文件：")+source);
            if(before==after){if(QFile::remove(source))return true;return fail(QStringLiteral("无法移除重复辅助文件：")+source);}
        }
        if(archiveConflict)return merge(source,target+QStringLiteral(".legacy-")+QUuid::createUuid().toString(QUuid::WithoutBraces),false);
        return fail(QStringLiteral("图片目录存在同名但内容不同的文件，原文件已保留：")+source);
    }
    QString rewriteLinks(QString content,const QString &path,bool html) {
        const auto base=QFileInfo(path).absolutePath();
        const QRegularExpression links(html?QStringLiteral("(\\bsrc\\s*=\\s*[\"'])([^\"']+)([\"'])"):QStringLiteral("(!\\[[^\\]]*\\]\\()(<[^>]+>|[^\\s)]+)([^)]*\\))"),QRegularExpression::CaseInsensitiveOption);
        QStringList lines=content.split(u'\n');QChar fence;int fenceLength=0;const QRegularExpression fences(QStringLiteral("^\\s*(`{3,}|~{3,})"));
        for(auto &line:lines) {
            if(!html){auto probe=line;if(probe.startsWith(QChar(0xfeff)))probe.remove(0,1);const auto marker=fences.match(probe);if(marker.hasMatch()){const auto run=marker.captured(1);if(fence.isNull()){fence=run[0];fenceLength=run.size();}else if(run[0]==fence&&run.size()>=fenceLength)fence=QChar();continue;}if(!fence.isNull())continue;}
            auto matches=links.globalMatch(line);QList<QPair<QPair<int,int>,QString>> changes;
            while(matches.hasNext()){const auto match=matches.next();auto name=match.captured(2);if(!html&&name.startsWith(u'<'))name=name.mid(1,name.size()-2);const auto next=unifiedImageUrl(root,base,name);if(next!=name)changes.append({{int(match.capturedStart(2)),int(match.capturedLength(2))},next});}
            for(auto it=changes.crbegin();it!=changes.crend();++it)line.replace(it->first.first,it->first.second,it->second);
        }
        return lines.join(u'\n');
    }
    bool rewrite(const QString &path) {
        if(!safe(path))return fail(QStringLiteral("笔记路径不在工作区内：")+path);
        QString message;const auto original=read(path,&message);if(!message.isEmpty())return fail(message);
        if(!original.contains("assets"))return true;
        QStringDecoder decoder(QStringDecoder::Utf8);decoder(original);if(decoder.hasError())return true;
        const bool markdown=QFileInfo(path).suffix().compare(QStringLiteral("md"),Qt::CaseInsensitive)==0;
        auto updated=rewriteLinks(QString::fromUtf8(original),path,!markdown).toUtf8();if(original.startsWith("\xef\xbb\xbf")&&!updated.startsWith("\xef\xbb\xbf"))updated.prepend("\xef\xbb\xbf");if(updated==original)return true;
        const auto backup=QDir(root).filePath(QStringLiteral(".nodepad/backups/migration/")+QDir(root).relativeFilePath(path)+QStringLiteral(".original"));
        if(!QFileInfo::exists(backup)&&!write(backup,original))return false;
        const auto layout=layoutPath(path);QJsonObject metadata;QByteArray oldLayout;
        if(markdown&&QFileInfo::exists(layout)){if(!safe(layout))return fail(QStringLiteral("布局文件路径无效：")+layout);oldLayout=read(layout);metadata=QJsonDocument::fromJson(oldLayout).object();}
        const auto hash=[](const QByteArray &bytes){return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());};
        const bool updateLayout=metadata.value(QStringLiteral("markdownHash")).toString()==hash(original);
        if(updateLayout){const auto layoutBackup=QDir(root).filePath(QStringLiteral(".nodepad/backups/migration/")+QDir(root).relativeFilePath(layout)+QStringLiteral(".original"));if(!QFileInfo::exists(layoutBackup)&&!write(layoutBackup,oldLayout))return false;metadata.insert(QStringLiteral("markdownHash"),hash(updated));}
        if(!write(path,updated))return false;
        if(updateLayout&&!write(layout,QJsonDocument(metadata).toJson(QJsonDocument::Compact))){QString firstError=error?*error:QString();write(path,original);return fail(firstError);}
        return true;
    }
    bool run() {
        const auto meta=QDir(root).filePath(QStringLiteral(".nodepad"));if(!safe(meta)||!QDir().mkpath(meta))return fail(QStringLiteral("无法创建统一辅助目录。"));
        const auto marker=QDir(meta).filePath(QStringLiteral("storage-v2.json"));const bool updateNotes=QFileInfo::exists(QDir(root).filePath(QStringLiteral("assets")))||!QFileInfo::exists(marker);
        // Moves are repeatable; existing identical assets are deduplicated and differing backups are retained.
        if(!merge(QDir(root).filePath(QStringLiteral("assets")),QDir(meta).filePath(QStringLiteral("assets")),false))return false;
        if(!merge(QDir(root).filePath(QStringLiteral(".shiye-trash")),QDir(meta).filePath(QStringLiteral("trash")),true))return false;
        QStringList backups;QDirIterator directories(root,{QStringLiteral(".shiye-backup")},QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(directories.hasNext()){const auto path=directories.next();const auto relative=QDir(root).relativeFilePath(path);if(relative.startsWith(QStringLiteral(".nodepad/backups/"))||relative.startsWith(QStringLiteral(".nodepad/trash/"))||relative.contains(QStringLiteral("/.shiye-backup/")))continue;backups.append(path);}
        for(const auto &source:backups){const auto parent=QDir(root).relativeFilePath(QFileInfo(source).absolutePath());if(!merge(source,QDir(meta).filePath(QStringLiteral("backups/")+(parent==QStringLiteral(".")?QString():parent)),true))return false;}
        if(!updateNotes)return true;
        QDirIterator notes(root,{QStringLiteral("*.md"),QStringLiteral("*.html"),QStringLiteral("*.htm")},QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(notes.hasNext()){const auto path=notes.next();const auto relative=QDir(root).relativeFilePath(path);if(relative.startsWith(QStringLiteral(".nodepad/"))&&!relative.startsWith(QStringLiteral(".nodepad/drafts/")))continue;if(!rewrite(path))return false;}
        return write(marker,QJsonDocument(QJsonObject{{QStringLiteral("version"),2}}).toJson());
    }
};
}
bool organizeWorkspace(const QString &root,QString *error) {Organizer organizer{QFileInfo(root).canonicalFilePath(),error};if(organizer.root.isEmpty())return organizer.fail(QStringLiteral("工作区不存在。"));return organizer.run();}
}
