#pragma once
#include <QtWidgets>
class MainWindow;
class FindDialog : public QDialog {
public:
    explicit FindDialog(MainWindow *window);
    void openPage(bool replace);
    void next(bool backwards = false);
    void reposition();
    void refreshTheme();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void reject() override { hide(); }
private:
    struct Match { int start, length; QString replacement; };
    MainWindow *window;
    QToolButton *toggleReplaceBtn = nullptr;
    QWidget *replaceRow = nullptr;
    QComboBox *query, *replacement, *mode;
    QCheckBox *caseSensitive, *wholeWord, *wrap, *selectionOnly;
    QLabel *status;
    QPushButton *replaceButton, *replaceAllButton;
    QTextCursor scope;
    QPointer<QTextDocument> cachedDocument;
    int cachedRevision = -1;
    QString cachedPattern, cachedReplacement;
    int cachedMode = -1, cachedFlags = -1, cachedBegin = -1, cachedEnd = -1;
    QVector<Match> cachedMatches;
    QVector<Match> matches(bool recordHistory = true);
    void updateHighlights(const QVector<Match> &list);
    void clearHighlights();
    void setReplaceVisible(bool visible);
    void replace(bool all);
    void showMatch(const Match &match);
    void remember(QComboBox *box);
};
