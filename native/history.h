#pragma once
#include <QtCore>
namespace History {
void record(const QString &root,const QString &path,const QByteArray &oldBytes,const QByteArray &checksum);
QStringList entries(const QString &root,const QString &path);
void relocate(const QString &root,const QString &before,const QString &after);
}
