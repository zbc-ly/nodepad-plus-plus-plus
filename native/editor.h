#pragma once
#include <QtWidgets>

enum class NoteListStyle {
    None = 0,
    Disc,
    Circle,
    Square,
    Decimal,
    LowerAlpha,
    UpperAlpha,
    LowerRoman,
    UpperRoman,
    Checklist
};

class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(QWidget *parent, std::function<void(QPaintEvent*)> paint);
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    std::function<void(QPaintEvent*)> painter;
};

class TextEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit TextEditor(QWidget *parent = nullptr);
    void setCenteredReading(bool enabled);
    void setWordWrapEnabled(bool enabled);
    void refreshTheme();
    void applyListStyle(NoteListStyle style, bool markdownSyntax = false);
    void insertListItems(NoteListStyle style, int count = 3, bool markdownSyntax = false);
    void indentSelection(int delta);
    void insertDateSeparator(const QDate &date = QDate::currentDate());
    void insertTimestamp(const QDateTime &dt = QDateTime::currentDateTime());
    void insertSectionSeparator(const QString &title = {});
signals:
    void separatorInserted();
protected:
    void insertFromMimeData(const QMimeData *source) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
private:
    LineNumberArea *lineNumbers = nullptr;
    bool centeredReading = false;
    void updateLineNumberArea();
    void paintLineNumbers(QPaintEvent *event);
};

class LocalDocument : public QTextDocument {
public:
    explicit LocalDocument(QObject *parent = nullptr) : QTextDocument(parent) {}
    QString libraryRoot;
    bool clampImagesToWidth = true;
protected:
    QVariant loadResource(int type, const QUrl &name) override;
};

class NoteEditor : public QTextEdit {
    Q_OBJECT
public:
    explicit NoteEditor(QWidget *parent = nullptr);
    void setCenteredReading(bool enabled);
    void setWordWrapEnabled(bool enabled);
    void refreshTheme();
    QString libraryRoot;
    static constexpr int RowHeight = QTextFormat::UserProperty + 1;
    static constexpr int CellPadding = QTextFormat::UserProperty + 2;
    static constexpr int OriginalWidth = QTextFormat::UserProperty + 3;
    static constexpr int OriginalHeight = QTextFormat::UserProperty + 4;
    static constexpr int SpecialKind = QTextFormat::UserProperty + 5;
    static constexpr int CodeLanguage = QTextFormat::UserProperty + 6;
    static constexpr int AutoCodeLanguage = QTextFormat::UserProperty + 7;
    static QString detectCodeLanguage(const QString &code);
    static QColor blockTextColor(const QString &kind);
    static QColor paperBlockTint(const QString &kind);
    void insertCodeBlock(const QString &language = {});
    void insertAlert(const QString &type);
    void insertDateSeparator(const QDate &date = QDate::currentDate());
    void insertTimestamp(const QDateTime &dt = QDateTime::currentDateTime());
    void insertSectionSeparator(const QString &title = {});
    NoteListStyle currentListStyle() const;
    void applyListStyle(NoteListStyle style, bool toggleIfSame = true);
    void insertListItems(NoteListStyle style, int count = 3);
    void indentList(int delta);
    void toggleChecklistAtCursor();
    static bool isOrderedListStyle(QTextListFormat::Style style);
    void loadContent(const QString &content, const QString &path, bool markdown);
    QString serialized() const;
    QString markdown() const;
    QJsonObject layout() const;
    void loadMarkdown(const QString &content, const QString &path, const QJsonObject &layout = {});
    void insertTable(int rows, int columns);
    void insertLocalImage(const QImage &image, const QByteArray &encodedPng = {});
    void insertImageFile(const QString &file);
    void selectCells(QTextTable *table, int r1, int c1, int r2, int c2, bool append = false);
    void selectRows();
    void selectColumns();
    void selectTable();
    void alignCells(Qt::Alignment alignment);
    void verticalAlignCells(QTextCharFormat::VerticalAlignment alignment);
    void setSelectedRowHeight(qreal height);
    void setSelectedColumnWidth(qreal width);
    void setSelectedPadding(qreal padding);
    void changeStructure(const QString &operation);
    void alignTable(Qt::Alignment alignment);
    void setImageWidth(qreal width);
    void restoreImageSize();
    void setImagePixelActualSize();
    bool copyCells() const;
    void clearObjects();
    QTextTable *activeTable() const;
    QSet<QPair<int,int>> selectedCells() const { return cells; }
    QRectF cellRectangle(QTextTable *table, int row, int column) const;
    QRectF imageRectangle() const;
    int imageWidth() const;
    QString imageDisplayInfo() const;
    void refreshSelection();
signals:
    void codeBlockActivated();
    void separatorInserted();
    void objectChanged();
    void problem(const QString &message);
protected:
    void insertFromMimeData(const QMimeData *source) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
private:
    QString frontMatter;
    QSyntaxHighlighter *blockHighlighter = nullptr;
    struct SpecialBlock {QString token,kind,language,body;};
    QString prepareSpecialBlocks(const QString &content,QVector<SpecialBlock> &blocks);
    void restoreSpecialBlocks(const QVector<SpecialBlock> &blocks);
    QTextFrame *specialFrame() const;
    QTextFrame *createSpecialBlock(QTextCursor cursor,const QString &kind,const QString &language,const QString &body,bool markdownBody);
    void styleSpecialBlock(QTextFrame *frame);
    void styleSpecialBlocks();
    void updateCodeLanguage(QTextFrame *frame);
    void paintSpecialBlockBackgrounds(QPainter &painter);
    void paintSpecialBlocks(QPainter &painter);
    void paintCrispTables(QPainter &painter);
    void paintCrispChecklists(QPainter &painter);
    bool handleListKeyPress(QKeyEvent *event);
    bool toggleCheckboxAtPoint(const QPoint &pos);
    bool isOverCheckbox(const QPoint &pos) const;
    QJsonArray serializeListLayouts() const;
    void restoreListLayouts(const QJsonArray &savedLists);
    void leaveSpecialBlock();
    LineNumberArea *lineNumbers = nullptr;
    bool centeredReading = false;
    void updateLineNumberArea();
    void paintLineNumbers(QPaintEvent *event);
    QPointer<QTextTable> table;
    QSet<QPair<int,int>> cells;
    QPair<int,int> anchor{0,0};
    enum SelectionMode { CellMode, RowMode, ColumnMode } selectionMode = CellMode;
    bool selecting = false;
    int imagePosition = -1;
    enum Drag { None, ColumnDrag, RowDrag, ImageDrag } drag = None;
    QPointF dragStart;
    int dragIndex = -1;
    QMap<int,qreal> originalSizes;
    QSizeF originalImage;
    bool pointerEdit = false;
    QPointF documentOffset() const;
    QTextTableCell cellAt(const QPoint &point) const;
    Drag boundaryAt(const QPoint &point, QTextTable **out, int *index) const;
    void markRows(const QMap<int,qreal> &heights);
    void markColumns(const QMap<int,qreal> &widths);
    QMap<int,qreal> columnWidths(QTextTable *target) const;
    QTextCursor imageCursor() const;
    QImage selectedImage() const;
    void normalizeParagraphs(QTextCursor cursor);
};
