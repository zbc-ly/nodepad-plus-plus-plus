#pragma once
#include <QtGui>

namespace WordExport {
// Writes a self-contained OOXML package atomically; never changes the document.
bool save(QTextDocument *document, const QString &path, QString *error);
}
