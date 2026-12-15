#pragma once
#include <QtGui>

// Display-only formats never enter Markdown or the undo history.
class BlockHighlighter : public QSyntaxHighlighter {
public:
    explicit BlockHighlighter(QTextDocument *document) : QSyntaxHighlighter(document) {}
protected:
    void highlightBlock(const QString &text) override;
};
