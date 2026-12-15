#pragma once
#include <QtCore>
class QWidget;
namespace Storage {
struct Snapshot {
    QByteArray hash;
    bool existed = false;
    bool operator!=(const Snapshot &other) const {return existed!=other.existed||hash!=other.hash;}
};
Snapshot fromBytes(const QByteArray &bytes);
QByteArray read(const QString &path, QString *error = nullptr);
Snapshot snapshot(const QString &path);
bool save(const QString &path, const QByteArray &data, Snapshot &expected, QString *error);
QString unique(const QString &folder, const QString &title, const QString &suffix);
bool validName(const QString &name);
QString layoutPath(const QString &path);
QJsonObject readLayout(const QString &path, const QByteArray &markdown, Snapshot *layoutDisk = nullptr, const QByteArray &bodyHash = {});
bool saveLayoutOnly(const QString &path, const QByteArray &markdownHashHex, QJsonObject layout, Snapshot &expectedLayout, QString *error);
bool saveMarkdown(const QString &path, const QByteArray &markdown, QJsonObject layout, Snapshot &expected, Snapshot &expectedLayout, QString *error, bool *bodySaved = nullptr);
void useWorkspace(const QString &root);
bool withinWorkspace(const QString &root, const QString &path);
bool writablePath(const QString &path);
QString chooseWorkspace(QWidget *parent = nullptr, const QString &initial = {});
QString chooseFile(QWidget *parent, const QString &title, const QString &initial, const QStringList &filters, const QString &saveRoot = {});
void configureSettings(const QString &root);
QString lastWorkspace(const QString &applicationDirectory);
bool rememberWorkspace(const QString &applicationDirectory, const QString &root);
QString backupPath(const QString &root, const QString &path);
QString rebaseMarkdown(const QString &markdown,const QString &before,const QString &after);
QString unifiedImageUrl(const QString &root, const QString &base, const QString &name);
bool organizeWorkspace(const QString &root, QString *error);
}
