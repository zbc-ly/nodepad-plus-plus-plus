#include "editor.h"
#include "theme.h"
#include <cmath>

namespace {
QFont numberFont(QTextDocument *document) {
    QFont font=document->defaultFont();
    font.setFamilies({QStringLiteral("Consolas"),QStringLiteral("Microsoft YaHei UI")});
    font.setStyleStrategy(QFont::PreferAntialias);
    font.setHintingPreference(QFont::PreferFullHinting);
    return font;
}
int numberWidth(QTextDocument *document) {
    const int digits=QString::number(qMax(1,document->blockCount())).size();
    return 18+QFontMetrics(numberFont(document)).horizontalAdvance(u'9')*digits;
}
void background(QPainter &painter,const QRect &rect) {
    const bool dark=Theme::isDark();
    const QColor gutterFill=dark?QColor(QStringLiteral("#0e1014")):QColor(QStringLiteral("#fafbfa"));
    const QColor borderCol=dark?QColor(QStringLiteral("#1d2129")):QColor(QStringLiteral("#e2e7e4"));
    painter.fillRect(rect,gutterFill);
    bool invertible=false;
    const QTransform dev=painter.deviceTransform(),inv=dev.inverted(&invertible);
    if(invertible&&std::abs(dev.m12())<0.0001&&std::abs(dev.m21())<0.0001&&dev.m11()>0&&dev.m22()>0){
        const QRectF phys=dev.mapRect(QRectF(rect));
        const qreal px=std::floor(phys.right())-0.5;
        painter.save();painter.setRenderHint(QPainter::Antialiasing,false);
        painter.setPen(QPen(borderCol,0));
        painter.drawLine(inv.map(QPointF(px,phys.top())),inv.map(QPointF(px,phys.bottom())));
        painter.restore();
    } else {
        painter.setPen(borderCol);painter.drawLine(rect.right(),rect.top(),rect.right(),rect.bottom());
    }
}
void number(QPainter &painter,int width,int y,int height,int value,bool current) {
    const bool dark=Theme::isDark();
    painter.setRenderHint(QPainter::TextAntialiasing,true);
    if(current){
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing,true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(dark?QColor(QStringLiteral("#1c2b24")):QColor(QStringLiteral("#e3ece6")));
        painter.drawRoundedRect(QRectF(4,y,width-8,height),4,4);
        painter.restore();
    }
    auto font=painter.font();font.setBold(current);painter.setFont(font);
    const QColor activeCol=dark?QColor(QStringLiteral("#84d9ae")):QColor(QStringLiteral("#274c37"));
    const QColor mutedCol=dark?QColor(QStringLiteral("#596270")):QColor(QStringLiteral("#7d8781"));
    painter.setPen(current?activeCol:mutedCol);
    painter.drawText(QRect(0,y,width-9,height),Qt::AlignRight|Qt::AlignVCenter,QString::number(value));
}
void polishCentered(QWidget *editor,bool enabled) {
    editor->setProperty("centered",enabled);
    editor->style()->unpolish(editor);
    editor->style()->polish(editor);
    if(auto vp=editor->findChild<QWidget*>(QStringLiteral("qt_scrollarea_viewport"))){
        vp->style()->unpolish(vp);
        vp->style()->polish(vp);
        vp->update();
    }
    editor->update();
}
}

LineNumberArea::LineNumberArea(QWidget *parent,std::function<void(QPaintEvent*)> paint) : QWidget(parent),painter(std::move(paint)) {
    setObjectName(QStringLiteral("lineNumberArea"));setAttribute(Qt::WA_OpaquePaintEvent);
}
void LineNumberArea::paintEvent(QPaintEvent *event) { painter(event); }

TextEditor::TextEditor(QWidget *parent) : QPlainTextEdit(parent) {
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    lineNumbers=new LineNumberArea(this,[this](auto event){paintLineNumbers(event);});
    connect(this,&QPlainTextEdit::blockCountChanged,this,[this]{updateLineNumberArea();});
    connect(this,&QPlainTextEdit::updateRequest,this,[this](const QRect &rect,int dy){
        if(dy)lineNumbers->scroll(0,dy);else lineNumbers->update(0,rect.y(),lineNumbers->width(),rect.height());
        if(rect.contains(viewport()->rect()))updateLineNumberArea();
    });
    connect(this,&QPlainTextEdit::cursorPositionChanged,lineNumbers,qOverload<>(&QWidget::update));
    updateLineNumberArea();
}
void TextEditor::insertFromMimeData(const QMimeData *source) {
    if(!source->hasText()){QPlainTextEdit::insertFromMimeData(source);return;}
    auto cursor=textCursor();auto opening=cursor.block();QTextBlock closing;QString fence;
    // Source-mode fences with a chosen language are left untouched.
    const QRegularExpression bare(QStringLiteral("^(`{3,}|~{3,})$"));
    for(auto block=opening;block.isValid();block=block.previous()){
        if(block.text().trimmed().startsWith(QStringLiteral("```"))||block.text().trimmed().startsWith(QStringLiteral("~~~"))){
            const auto match=bare.match(block.text());if(match.hasMatch()&&block.blockFormat().boolProperty(NoteEditor::AutoCodeLanguage)){opening=block;fence=match.captured(1);}break;
        }
    }
    if(!fence.isEmpty())for(auto block=cursor.block().next();block.isValid();block=block.next())if(block.text()==fence){closing=block;break;}
    cursor.beginEditBlock();cursor.insertText(source->text().replace(QStringLiteral("\r\n"),QStringLiteral("\n")).replace(u'\r',u'\n'));
    if(closing.isValid()&&opening.blockNumber()<cursor.blockNumber()){
        QTextCursor body(opening);body.movePosition(QTextCursor::NextBlock);body.setPosition(closing.position()-1,QTextCursor::KeepAnchor);
        const auto language=NoteEditor::detectCodeLanguage(body.selectedText().replace(QChar::ParagraphSeparator,u'\n'));
        if(!language.isEmpty()){QTextCursor header(opening);header.movePosition(QTextCursor::EndOfBlock);header.insertText(language);}
    }
    cursor.endEditBlock();setTextCursor(cursor);ensureCursorVisible();
}
void TextEditor::setCenteredReading(bool enabled) {
    if(centeredReading==enabled)return;
    centeredReading=enabled;
    polishCentered(this,enabled);
    updateLineNumberArea();
}
void TextEditor::setWordWrapEnabled(bool enabled) {
    setLineWrapMode(enabled?QPlainTextEdit::WidgetWidth:QPlainTextEdit::NoWrap);
    setWordWrapMode(enabled?QTextOption::WrapAtWordBoundaryOrAnywhere:QTextOption::NoWrap);
    if(lineNumbers)lineNumbers->update();
    viewport()->update();
}
void TextEditor::refreshTheme() {
    polishCentered(this,centeredReading);
    if(lineNumbers)lineNumbers->update();
    viewport()->update();
}
void TextEditor::updateLineNumberArea() {
    if(!lineNumbers)return;
    const int numW=numberWidth(document());
    const int pad=centeredReading?qMax(0,(width()-numW-860)/2):0;
    if(viewportMargins().left()!=numW+pad||viewportMargins().right()!=pad)setViewportMargins(numW+pad,0,pad,0);
    const auto rect=viewport()->geometry();lineNumbers->setGeometry(rect.left()-numW,rect.top(),numW,rect.height());lineNumbers->update();
}
void TextEditor::resizeEvent(QResizeEvent *event) {QPlainTextEdit::resizeEvent(event);updateLineNumberArea();}
void TextEditor::changeEvent(QEvent *event) {QPlainTextEdit::changeEvent(event);if(event->type()==QEvent::FontChange&&lineNumbers)updateLineNumberArea();}
void TextEditor::insertDateSeparator(const QDate &date) {
    const QDate target=date.isValid()?date:QDate::currentDate();
    const QString line=QStringLiteral("====================== %1 ======================").arg(target.toString(QStringLiteral("yyyy-MM-dd")));
    auto cursor=textCursor();
    cursor.beginEditBlock();
    if(cursor.hasSelection())cursor.removeSelectedText();
    if(!cursor.block().text().trimmed().isEmpty()){
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertText(QStringLiteral("\n\n"));
    } else if(!cursor.block().text().isEmpty()){
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    cursor.insertText(line+u'\n');
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
    emit separatorInserted();
}
void TextEditor::insertTimestamp(const QDateTime &dt) {
    const QDateTime target=dt.isValid()?dt:QDateTime::currentDateTime();
    auto cursor=textCursor();
    cursor.beginEditBlock();
    cursor.insertText(target.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
}
void TextEditor::insertSectionSeparator(const QString &title) {
    const QString clean=title.trimmed();
    auto cursor=textCursor();
    cursor.beginEditBlock();
    if(cursor.hasSelection())cursor.removeSelectedText();
    if(!cursor.block().text().trimmed().isEmpty()){
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertText(QStringLiteral("\n\n"));
    } else if(!cursor.block().text().isEmpty()){
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    if(clean.isEmpty()){
        cursor.insertText(QStringLiteral("===== "));
        const int mid=cursor.position();
        cursor.insertText(QStringLiteral(" ====="));
        cursor.setPosition(mid);
    } else {
        cursor.insertText(QStringLiteral("===== %1 =====\n").arg(clean));
    }
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
    emit separatorInserted();
}
void TextEditor::contextMenuEvent(QContextMenuEvent *event) {
    QMenu *menu=createStandardContextMenu();
    menu->addSeparator();
    auto insertDate=menu->addAction(Theme::icon(QStringLiteral("calendar")),QStringLiteral("插入日期分隔线"));
    insertDate->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+D")));
    connect(insertDate,&QAction::triggered,this,[this]{insertDateSeparator();});
    auto timeSub=menu->addMenu(Theme::icon(QStringLiteral("calendar")),QStringLiteral("插入时间 / 小节"));
    timeSub->addAction(QStringLiteral("插入当前时间 (yyyy-MM-dd HH:mm:ss)"),this,[this]{insertTimestamp();});
    timeSub->addAction(QStringLiteral("插入小节分隔线 (===== 标题 =====)"),this,[this]{insertSectionSeparator();});
    menu->exec(event->globalPos());
    delete menu;
}
void TextEditor::paintLineNumbers(QPaintEvent *event) {
    QPainter painter(lineNumbers);background(painter,lineNumbers->rect());painter.setFont(numberFont(document()));
    auto block=firstVisibleBlock();int top=qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    const int fallbackH=QFontMetrics(numberFont(document())).height();
    const int current=textCursor().blockNumber();
    while(block.isValid()&&top<=event->rect().bottom()) {
        const int height=qRound(blockBoundingRect(block).height());
        if(block.isVisible()&&top+height>=event->rect().top()) {
            int lineY=top,lineH=fallbackH;
            if(auto lay=block.layout();lay&&lay->lineCount()>0){const auto first=lay->lineAt(0);lineY=top+qRound(first.y());lineH=qMax(fallbackH,qRound(first.height()));}
            else if(height>0)lineH=height;
            number(painter,lineNumbers->width(),lineY,lineH,block.blockNumber()+1,block.blockNumber()==current);
        }
        top+=height;block=block.next();
    }
}

void NoteEditor::setCenteredReading(bool enabled) {
    if(centeredReading==enabled)return;
    centeredReading=enabled;
    polishCentered(this,enabled);
    updateLineNumberArea();
}
void NoteEditor::setWordWrapEnabled(bool enabled) {
    if(auto local=dynamic_cast<LocalDocument*>(document()))local->clampImagesToWidth=enabled;
    QTextOption opt=document()->defaultTextOption();
    opt.setWrapMode(enabled?QTextOption::WrapAtWordBoundaryOrAnywhere:QTextOption::NoWrap);
    document()->setDefaultTextOption(opt);
    setLineWrapMode(enabled?QTextEdit::WidgetWidth:QTextEdit::NoWrap);
    setWordWrapMode(enabled?QTextOption::WrapAtWordBoundaryOrAnywhere:QTextOption::NoWrap);
    document()->setTextWidth(enabled?viewport()->width():-1);
    if(lineNumbers)lineNumbers->update();
    viewport()->update();
}
void NoteEditor::refreshTheme() {
    polishCentered(this,centeredReading);
    if(blockHighlighter)blockHighlighter->rehighlight();
    if(lineNumbers)lineNumbers->update();
    viewport()->update();
}
void NoteEditor::updateLineNumberArea() {
    if(!lineNumbers)return;
    const int numW=numberWidth(document());
    const int pad=centeredReading?qMax(0,(width()-numW-860)/2):0;
    if(viewportMargins().left()!=numW+pad||viewportMargins().right()!=pad)setViewportMargins(numW+pad,0,pad,0);
    const auto rect=viewport()->geometry();lineNumbers->setGeometry(rect.left()-numW,rect.top(),numW,rect.height());lineNumbers->update();
}
void NoteEditor::resizeEvent(QResizeEvent *event) {QTextEdit::resizeEvent(event);updateLineNumberArea();}
void NoteEditor::changeEvent(QEvent *event) {QTextEdit::changeEvent(event);if(event->type()==QEvent::FontChange&&lineNumbers)updateLineNumberArea();}
void NoteEditor::paintLineNumbers(QPaintEvent *) {
    QPainter painter(lineNumbers);background(painter,lineNumbers->rect());painter.setFont(numberFont(document()));
    auto block=cursorForPosition(QPoint(0,0)).block();
    auto layout=document()->documentLayout();const auto offset=documentOffset();
    const int minHeight=QFontMetrics(numberFont(document())).height();
    struct RowMark { int number; bool active; int height; };
    QMap<int,RowMark> visible;
    const int current=textCursor().blockNumber();
    while(block.isValid()) {
        const auto rect=layout->blockBoundingRect(block).translated(offset);
        if(rect.top()>viewport()->height()) {
            auto target=QTextCursor(block).currentTable();
            if(!target||layout->frameBoundingRect(target).translated(offset).top()>viewport()->height())break;
        }
        if(rect.bottom()>=0&&rect.top()<viewport()->height()) {
            const QRect cRect=cursorRect(QTextCursor(block));
            const int y=cRect.top(),h=qMax(minHeight,cRect.height());
            auto existing=visible.find(y);const bool active=block.blockNumber()==current;
            if(existing==visible.end())visible.insert(y,{block.blockNumber()+1,active,h});
            else if(active)existing.value()={block.blockNumber()+1,true,h};
        }
        block=block.next();
    }
    QList<QPair<int,RowMark>> rows;
    for(auto it=visible.cbegin();it!=visible.cend();++it) {
        if(!rows.isEmpty()&&it.key()<rows.last().first+minHeight) {
            if(it->active)rows.last()={it.key(),it.value()};
        } else rows.append({it.key(),it.value()});
    }
    for(const auto &row:rows)number(painter,lineNumbers->width(),row.first,row.second.height,row.second.number,row.second.active);
}
