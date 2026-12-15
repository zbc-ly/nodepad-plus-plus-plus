#include "storage.h"
#include "history.h"
namespace Storage {
static QString workspace;
void useWorkspace(const QString &root) { workspace=QFileInfo(root).canonicalFilePath(); }
bool withinWorkspace(const QString &root,const QString &path) {
    const QString canonicalRoot=QFileInfo(root).canonicalFilePath();
    if(canonicalRoot.isEmpty()||path.isEmpty())return false;
    QString candidate=QDir::cleanPath(QFileInfo(path).absoluteFilePath());QStringList missing;
    while(!QFileInfo::exists(candidate)) {
        if(QFileInfo(candidate).isSymLink())return false;
        const auto parent=QFileInfo(candidate).absolutePath();if(parent==candidate)return false;
        missing.prepend(QFileInfo(candidate).fileName());candidate=parent;
    }
    candidate=QFileInfo(candidate).canonicalFilePath();if(candidate.isEmpty())return false;
    for(const auto &part:missing)candidate=QDir(candidate).filePath(part);
    const auto prefix=canonicalRoot.endsWith(u'/')?canonicalRoot:canonicalRoot+u'/';
    return candidate.compare(canonicalRoot,Qt::CaseInsensitive)==0||candidate.startsWith(prefix,Qt::CaseInsensitive);
}
bool writablePath(const QString &path) {return !workspace.isEmpty()&&withinWorkspace(workspace,path);}
QString backupPath(const QString &root,const QString &path) {
    return QDir(root).filePath(QStringLiteral(".nodepad/backups/")+QDir(root).relativeFilePath(QFileInfo(path).absoluteFilePath())+QStringLiteral(".previous"));
}
QByteArray read(const QString &path, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { if (error) *error = file.errorString(); return {}; }
    return file.readAll();
}
static bool readExisting(const QString &path, QByteArray &bytes, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { if (error) *error = file.errorString(); return false; }
    bytes = file.readAll();
    return true;
}
Snapshot fromBytes(const QByteArray &bytes) {
    return {QCryptographicHash::hash(bytes,QCryptographicHash::Sha256),true};
}
Snapshot snapshot(const QString &path) {
    Snapshot s; s.existed = QFileInfo::exists(path);
    if (s.existed) {
        QByteArray bytes;
        if (readExisting(path, bytes, nullptr)) s.hash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    }
    return s;
}
QString layoutPath(const QString &path) {
    return QFileInfo(path).dir().filePath(QStringLiteral(".")+QFileInfo(path).fileName()+QStringLiteral(".layout.json"));
}
QJsonObject readLayout(const QString &path,const QByteArray &markdown,Snapshot *layoutDisk,const QByteArray &bodyHash) {
    const auto file=layoutPath(path);
    if(!QFileInfo::exists(file)){if(layoutDisk)*layoutDisk={};return {};}
    const auto bytes=read(file);
    if(layoutDisk)*layoutDisk=fromBytes(bytes);
    auto value=QJsonDocument::fromJson(bytes).object();
    const auto hash=QString::fromLatin1((bodyHash.isEmpty()?fromBytes(markdown).hash:bodyHash).toHex());
    return value.value(QStringLiteral("markdownHash")).toString()==hash?value.value(QStringLiteral("layout")).toObject():QJsonObject();
}
static bool atomic(const QString &path, const QByteArray &bytes, QString *error) {
    if(!writablePath(path)){if(error)*error=QStringLiteral("只能写入当前工作区内的文件。");return false;}
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}
static bool saveWithHash(const QString &path, const QByteArray &data, const QByteArray &dataHash, Snapshot &expected, QString *error) {
    if(!writablePath(path)){if(error)*error=QStringLiteral("请先选择工作区；不允许写入工作区以外的路径。");return false;}
    const bool diskExisted = QFileInfo::exists(path);
    QByteArray existing;
    QByteArray diskHash;
    if (diskExisted) {
        QString readError;
        if (!readExisting(path, existing, &readError)) {
            if (error) *error = QStringLiteral("无法读取现有文件进行校验：") + readError;
            return false;
        }
        diskHash = QCryptographicHash::hash(existing, QCryptographicHash::Sha256);
    }
    if (diskExisted != expected.existed || diskHash != expected.hash) {
        if (error) *error = QStringLiteral("文件已被其他程序修改或删除。请另存为副本，或重新打开后再编辑；原文件未覆盖。");
        return false;
    }
    if (diskExisted && existing == data) {
        expected.existed = true;
        expected.hash = dataHash;
        return true;
    }
    if (diskExisted) {
        const QString destination = backupPath(workspace, path);
        const QString backup = QFileInfo(destination).absolutePath();
        if (!writablePath(backup) || !QDir().mkpath(backup)) { if (error) *error = QStringLiteral("无法在工作区内创建备份目录"); return false; }
        if (!atomic(destination, existing, error)) return false;
        History::record(workspace,path,existing,diskHash);
    }
    if (!atomic(path, data, error)) return false;
    expected.existed = true;
    expected.hash = dataHash;
    return true;
}
bool save(const QString &path, const QByteArray &data, Snapshot &expected, QString *error) {
    return saveWithHash(path, data, QCryptographicHash::hash(data, QCryptographicHash::Sha256), expected, error);
}
bool saveLayoutOnly(const QString &path, const QByteArray &markdownHashHex, QJsonObject layout, Snapshot &expectedLayout, QString *error) {
    const QJsonObject metadata{{QStringLiteral("version"),1},{QStringLiteral("markdownHash"),QString::fromLatin1(markdownHashHex)},{QStringLiteral("layout"),layout}};
    const QByteArray bytes = QJsonDocument(metadata).toJson(QJsonDocument::Compact);
    return saveWithHash(layoutPath(path), bytes, QCryptographicHash::hash(bytes, QCryptographicHash::Sha256), expectedLayout, error);
}
bool saveMarkdown(const QString &path,const QByteArray &markdown,QJsonObject layout,Snapshot &expected,Snapshot &expectedLayout,QString *error,bool *bodySaved) {
    if(bodySaved)*bodySaved=false;
    const QString lPath=layoutPath(path);
    const bool layoutExisted=QFileInfo::exists(lPath);
    QByteArray existingLayout;
    QByteArray layoutDiskHash;
    if(layoutExisted) {
        QString readError;
        if(!readExisting(lPath,existingLayout,&readError)){if(error)*error=QStringLiteral("无法读取布局文件：")+readError;return false;}
        layoutDiskHash=QCryptographicHash::hash(existingLayout,QCryptographicHash::Sha256);
    }
    if(layoutExisted!=expectedLayout.existed||layoutDiskHash!=expectedLayout.hash){if(error)*error=QStringLiteral("布局文件已被外部修改，请另存副本。");return false;}
    const QByteArray mdHash=QCryptographicHash::hash(markdown,QCryptographicHash::Sha256);
    if(!saveWithHash(path,markdown,mdHash,expected,error))return false;
    if(bodySaved)*bodySaved=true;
    if(!saveLayoutOnly(path,mdHash.toHex(),std::move(layout),expectedLayout,error)){if(error)*error=QStringLiteral("正文已保存，但布局文件保存失败：")+*error;return false;}
    return true;
}
QString unique(const QString &folder, const QString &title, const QString &suffix) {
    for (int i = 0; i < 10000; ++i) {
        const QString name = title + (i ? QStringLiteral(" (%1)").arg(i+1) : QString()) + suffix;
        const QString path = QDir(folder).filePath(name);
        if (!QFileInfo::exists(path)) return path;
    }
    return {};
}
bool validName(const QString &name) {
    return !name.trimmed().isEmpty() && name.size() <= 120 && !name.startsWith(u'.') &&
        !name.endsWith(u'.') && !name.endsWith(u' ') &&
        !name.contains(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"))) &&
        !QRegularExpression(QStringLiteral("^(con|prn|aux|nul|com[0-9]|lpt[0-9])(?:\\.|$)"),QRegularExpression::CaseInsensitiveOption).match(name).hasMatch();
}
}
