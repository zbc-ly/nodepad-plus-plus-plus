#include "editor.h"
#include "imagehandler.h"
#include "blockhighlighter.h"
#include "storage.h"
#include "theme.h"
#include <cmath>

namespace {
QString text(const char *s) { return QString::fromUtf8(s); }
class ImageScrollArea final : public QScrollArea {
    QPoint dragOrigin;
    bool dragging=false;
public:
    std::function<void(double)> zoomBy;
    ImageScrollArea(){viewport()->setCursor(Qt::OpenHandCursor);}
protected:
    void wheelEvent(QWheelEvent *event) override{
        if(!event->angleDelta().y()){QScrollArea::wheelEvent(event);return;}
        const auto point=event->position().toPoint();
        const auto old=widget()->mapFrom(viewport(),point);
        const auto size=widget()->size();
        zoomBy(event->angleDelta().y()>0?1.25:0.8);
        horizontalScrollBar()->setValue(qRound(double(old.x())*widget()->width()/qMax(1,size.width()))-point.x());
        verticalScrollBar()->setValue(qRound(double(old.y())*widget()->height()/qMax(1,size.height()))-point.y());
        event->accept();
    }
    void mousePressEvent(QMouseEvent *event) override{
        if(event->button()!=Qt::LeftButton){QScrollArea::mousePressEvent(event);return;}
        dragging=true;dragOrigin=event->pos();viewport()->setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent *event) override{
        if(!dragging)return;
        const auto d=event->pos()-dragOrigin;dragOrigin=event->pos();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value()-d.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value()-d.y());
    }
    void mouseReleaseEvent(QMouseEvent *event) override{
        if(event->button()==Qt::LeftButton){dragging=false;viewport()->setCursor(Qt::OpenHandCursor);}
    }
};
QTextCharFormat typingFormat(QTextCharFormat format) {
    format.setObjectType(QTextFormat::NoObject);
    format.clearProperty(QTextFormat::ObjectIndex);
    format.clearProperty(QTextFormat::ImageName);
    format.clearProperty(QTextFormat::ImageWidth);
    format.clearProperty(QTextFormat::ImageHeight);
    return format;
}
QList<QTextTable*> tablesIn(QTextFrame *frame) {
    QList<QTextTable*> result;
    for (auto child : frame->childFrames()) {
        if (auto table = qobject_cast<QTextTable*>(child)) result.append(table);
        result.append(tablesIn(child));
    }
    return result;
}
void ensureBorders(QTextTable *target) {
    auto tf=target->format();tf.setBorder(0);tf.setCellSpacing(0);tf.setBorderCollapse(true);target->setFormat(tf);
    for(int r=0;r<target->rows();++r)for(int c=0;c<target->columns();++c) {
        auto cell=target->cellAt(r,c);auto format=cell.format().toTableCellFormat();
        format.setBorder(1);format.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);format.setBorderBrush(Qt::transparent);cell.setFormat(format);
    }
}
}

QVariant LocalDocument::loadResource(int type, const QUrl &name) {
    if (type != QTextDocument::ImageResource) return {};
    const QUrl resolved = baseUrl().resolved(QUrl(Storage::unifiedImageUrl(libraryRoot,baseUrl().toLocalFile(),name.toString())));
    if (!resolved.isLocalFile()) return {};
    const QString root = QFileInfo(libraryRoot).canonicalFilePath();
    const QString file = QFileInfo(resolved.toLocalFile()).canonicalFilePath();
    if (root.isEmpty() || file.isEmpty() || !file.startsWith(root+u'/', Qt::CaseInsensitive)) return {};
    if (QFileInfo(file).size() > 20*1024*1024) return {};
    return QImage(file);
}

NoteEditor::NoteEditor(QWidget *parent) : QTextEdit(parent) {
    auto doc = new LocalDocument(this); setDocument(doc);
    doc->documentLayout()->registerHandler(QTextFormat::ImageObject,new SharpImageHandler(doc));
    blockHighlighter=new BlockHighlighter(doc);
    lineNumbers=new LineNumberArea(this,[this](auto event){paintLineNumbers(event);});
    connect(doc,&QTextDocument::blockCountChanged,this,[this]{updateLineNumberArea();});
    connect(doc->documentLayout(),&QAbstractTextDocumentLayout::update,this,[this]{lineNumbers->update();});
    connect(doc->documentLayout(),&QAbstractTextDocumentLayout::documentSizeChanged,this,[this]{updateLineNumberArea();});
    connect(verticalScrollBar(),&QScrollBar::valueChanged,lineNumbers,qOverload<>(&QWidget::update));
    connect(this,&QTextEdit::cursorPositionChanged,lineNumbers,qOverload<>(&QWidget::update));
    QFont font(text("Microsoft YaHei UI"), 11);
    font.setStyleStrategy(QFont::PreferAntialias);
    font.setHintingPreference(QFont::PreferFullHinting);
    setFont(font); doc->setDefaultFont(font);
    doc->setDefaultStyleSheet(text("p, div { margin-top:0; margin-bottom:0; } pre, code { font-family:Consolas,'Microsoft YaHei UI'; } table { border-collapse:collapse; }"));
    doc->setDocumentMargin(16);
    doc->setIndentWidth(26);
    {
        QTextOption opt=doc->defaultTextOption();
        opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        doc->setDefaultTextOption(opt);
    }
    setLineWrapMode(QTextEdit::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setAcceptRichText(true); setMouseTracking(true); viewport()->setMouseTracking(true);
    setPlaceholderText(text("输入正文，或 Ctrl+V 粘贴截图…"));
    setTabStopDistance(QFontMetricsF(font).horizontalAdvance(u' ')*4);
    connect(this, &QTextEdit::cursorPositionChanged, this, [this] {
        if (pointerEdit || selecting || drag != None) return;
        if (table && (textCursor().currentTable() != table || !cells.contains({table->cellAt(textCursor()).row(),table->cellAt(textCursor()).column()}))) {
            table = nullptr; cells.clear(); selectionMode = CellMode;
        }
        if (imagePosition >= 0 && textCursor().position() != imagePosition && textCursor().position() != imagePosition+1) imagePosition = -1;
        viewport()->update(); emit objectChanged();
    });
    connect(doc, &QTextDocument::contentsChange, this, [this, doc](int pos, int removed, int added) {
        if (imagePosition < 0) return;
        if (pos + removed <= imagePosition) imagePosition += (added - removed);
        else if (pos <= imagePosition && (removed != added || doc->characterAt(imagePosition) != QChar::ObjectReplacementCharacter)) imagePosition = -1;
    });
    connect(document(), &QTextDocument::contentsChanged, this, [this] {
        // QObject weak pointers invalidate removed tables; discard stale cell coordinates.
        if (!table) cells.clear();
        else for (auto it=cells.begin();it!=cells.end();) {
            if (it->first >= table->rows() || it->second >= table->columns()) it=cells.erase(it); else ++it;
        }
        viewport()->update();
    });
    updateLineNumberArea();
}

void NoteEditor::normalizeParagraphs(QTextCursor cursor) {
    QTextBlockFormat f; f.setTopMargin(0); f.setBottomMargin(0); f.setLineHeight(124, QTextBlockFormat::ProportionalHeight);
    cursor.mergeBlockFormat(f);
}

void NoteEditor::loadContent(const QString &content, const QString &path, bool markdown) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    clearObjects();
    auto doc = static_cast<LocalDocument*>(document()); doc->libraryRoot = libraryRoot;
    doc->setBaseUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()+u'/'));
    setUndoRedoEnabled(false);
    if (markdown) {
        // Preserve literal large-log blocks emitted by the previous Electron version.
        const QRegularExpression plain(text("^\\s*<pre data-plain-text=\"true\"><code>((?:(?!</code></pre>)[\\s\\S])*)</code></pre>\\s*(?:<!--shiye-layout:[A-Za-z0-9+/=]+-->\\s*)?$"));
        const auto m=plain.match(content);
        if(m.hasMatch()) {
            QString s=m.captured(1); s.replace(text("&lt;"),text("<")).replace(text("&gt;"),text(">")).replace(text("&quot;"),text("\"")).replace(text("&#39;"),text("'")).replace(text("&amp;"),text("&"));
            setPlainText(s);
        } else setMarkdown(content);
    } else setHtml(content);
    // Qt's Markdown importer may represent trailing empty cells as one merged
    // cell. Expand them before applying independent column/cell formatting.
    if(markdown)for(auto target:tablesIn(document()->rootFrame()))for(int r=0;r<target->rows();++r)for(int c=0;c<target->columns();++c){auto cell=target->cellAt(r,c);if(cell.rowSpan()>1||cell.columnSpan()>1)target->splitCell(cell.row(),cell.column(),1,1);}
    QTextCursor all(document()); all.select(QTextCursor::Document); normalizeParagraphs(all);
    // Import the sizing attributes written by Electron 0.4.x. Qt ignores HTML
    // data-* attributes, so translate them into the native document model.
    if(markdown) {
        auto matches=QRegularExpression(text("<table\\b([^>]*)>([\\s\\S]*?)</table>"),QRegularExpression::CaseInsensitiveOption).globalMatch(content);
        const auto targets=tablesIn(document()->rootFrame());int index=0;
        while(matches.hasNext()&&index<targets.size()) {
            const auto legacy=matches.next();table=targets[index++];auto attrs=legacy.captured(1);
            const auto widths=QRegularExpression(text("data-col-widths=[\"']([^\"']+)[\"']")).match(attrs);
            if(widths.hasMatch()){QMap<int,qreal> values;const auto parts=widths.captured(1).split(u',');for(int i=0;i<qMin(parts.size(),table->columns());++i)values[i]=parts[i].toDouble();markColumns(values);}
            auto rows=QRegularExpression(text("<tr\\b([^>]*)>"),QRegularExpression::CaseInsensitiveOption).globalMatch(legacy.captured(2));QMap<int,qreal> heights;int r=0;
            while(rows.hasNext()&&r<table->rows()){const auto row=rows.next();auto height=QRegularExpression(text("data-row-height=[\"']([0-9.]+)[\"']")).match(row.captured(1));if(height.hasMatch())heights[r]=height.captured(1).toDouble();++r;}
            markRows(heights);
        }
    }
    const auto match=QRegularExpression(text("<!--shiye-layout:([A-Za-z0-9+/=]+)-->")).match(content);
    QJsonArray savedLists;
    if (match.hasMatch()) {
        const auto metadata=QJsonDocument::fromJson(QByteArray::fromBase64(match.captured(1).toLatin1()));
        if(metadata.isObject())savedLists=metadata.object().value(text("lists")).toArray();
        const auto layouts=metadata.isArray()?metadata.array():metadata.object().value(text("tables")).toArray();
        const auto targets=tablesIn(document()->rootFrame());
        for (int i=0;i<qMin(layouts.size(),targets.size());++i) {
            table=targets[i]; const auto rows=layouts[i].toArray();
            for(int r=0;r<qMin(rows.size(),table->rows());++r) {
                const auto values=rows[r].toArray();
                for(int c=0;c<qMin(values.size(),table->columns());++c) {
                    auto cell=table->cellAt(r,c);auto f=cell.format().toTableCellFormat();const auto v=values[c].toObject();
                    f.setProperty(RowHeight,v.value(text("height")).toDouble());
                    f.setProperty(CellPadding,v.value(text("padding")).toDouble(4)); cell.setFormat(f);
                    if(v.contains(text("vertical"))){f.setVerticalAlignment(static_cast<QTextCharFormat::VerticalAlignment>(v.value(text("vertical")).toInt()));cell.setFormat(f);}
                    if(v.contains(text("align"))){auto cursor=cell.firstCursorPosition();cursor.setPosition(cell.lastCursorPosition().position(),QTextCursor::KeepAnchor);QTextBlockFormat bf;bf.setAlignment(Qt::Alignment(v.value(text("align")).toInt()));cursor.mergeBlockFormat(bf);}
                }
            }
        }
        const auto formats=metadata.object().value(text("tableFormats")).toArray();
        for(int i=0;i<qMin(formats.size(),targets.size());++i){const auto meta=formats[i].toObject();auto f=targets[i]->format();QList<QTextLength> widths;for(auto w:meta.value(text("widths")).toArray())widths.append(QTextLength(QTextLength::FixedLength,w.toDouble()));if(widths.size()==targets[i]->columns())f.setColumnWidthConstraints(widths);f.setWidth(QTextLength(static_cast<QTextLength::Type>(meta.value(text("widthType")).toInt()),meta.value(text("width")).toDouble()));f.setAlignment(Qt::Alignment(meta.value(text("align")).toInt()));targets[i]->setFormat(f);}
        const auto images=metadata.object().value(text("images")).toArray();int index=0;
        for(auto block=document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it){auto fragment=it.fragment();if(!fragment.isValid()||!fragment.charFormat().isImageFormat())continue;
            if(index<images.size()){auto cursor=QTextCursor(document());cursor.setPosition(fragment.position());cursor.setPosition(fragment.position()+fragment.length(),QTextCursor::KeepAnchor);auto f=fragment.charFormat().toImageFormat();auto meta=images[index].toObject();f.setProperty(OriginalWidth,meta.value(text("w")).toDouble());f.setProperty(OriginalHeight,meta.value(text("h")).toDouble());if(meta.contains(text("displayWidth"))){f.setWidth(meta.value(text("displayWidth")).toDouble());f.setHeight(meta.value(text("displayHeight")).toDouble());}cursor.setCharFormat(f);}++index;
        }
    }
    for(auto target:tablesIn(document()->rootFrame())) {
        ensureBorders(target);table=target;QMap<int,qreal> heights;
        for(int r=0;r<target->rows();++r)for(int c=0;c<target->columns();++c) {
            const qreal height=target->cellAt(r,c).format().doubleProperty(RowHeight);
            if(height>0)heights[r]=qMax(heights.value(r),height);
        }
        markRows(heights);
    }
    restoreListLayouts(savedLists);
    {
        QTextOption opt=doc->defaultTextOption();
        opt.setWrapMode(lineWrapMode()==QTextEdit::NoWrap?QTextOption::NoWrap:QTextOption::WrapAtWordBoundaryOrAnywhere);
        doc->setDefaultTextOption(opt);
    }
    clearObjects(); setUndoRedoEnabled(true); document()->setModified(false);
}

QJsonObject NoteEditor::layout() const {
    QJsonArray layouts,tableFormats;
    for (auto target: tablesIn(document()->rootFrame())) {
        QJsonArray rows;
        for(int r=0;r<target->rows();++r) {
            QJsonArray row;
            for(int c=0;c<target->columns();++c) {
                auto f=target->cellAt(r,c).format();
                row.append(QJsonObject{{text("height"),f.doubleProperty(RowHeight)},{text("padding"),f.hasProperty(CellPadding)?f.doubleProperty(CellPadding):4},{text("vertical"),int(f.verticalAlignment())},{text("align"),int(target->cellAt(r,c).firstCursorPosition().blockFormat().alignment())}});
            }
            rows.append(row);
        }
        layouts.append(rows);
        const auto f=target->format();QJsonArray widths;for(auto w:f.columnWidthConstraints())widths.append(w.rawValue());tableFormats.append(QJsonObject{{text("widths"),widths},{text("width"),f.width().rawValue()},{text("widthType"),int(f.width().type())},{text("align"),int(f.alignment())}});
    }
    QJsonArray images;
    for(auto block=document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it){auto fragment=it.fragment();if(fragment.isValid()&&fragment.charFormat().isImageFormat()){auto f=fragment.charFormat().toImageFormat();images.append(QJsonObject{{text("w"),f.doubleProperty(OriginalWidth)},{text("h"),f.doubleProperty(OriginalHeight)},{text("displayWidth"),f.width()},{text("displayHeight"),f.height()}});}}
    QJsonObject out{{text("tables"),layouts},{text("tableFormats"),tableFormats},{text("images"),images}};
    const auto listItems=serializeListLayouts();
    if(!listItems.isEmpty())out.insert(text("lists"),listItems);
    return out;
}
QString NoteEditor::serialized() const {
    return document()->toHtml()+text("\n<!--shiye-layout:")+QString::fromLatin1(QJsonDocument(layout()).toJson(QJsonDocument::Compact).toBase64())+text("-->\n");
}
QString NoteEditor::markdown() const {
    auto escape=[](const QString &value){QString escaped;const QString punctuation=text("\\`*_{}[]<>#!|~");for(const auto character:value){if(character==u'&')escaped+=text("&amp;");else {if(punctuation.contains(character))escaped+=u'\\';escaped+=character;}}return escaped;};
    auto inlineText=[&](const QTextBlock &block,int start=0,int end=std::numeric_limits<int>::max()){QString value;for(auto it=block.begin();!it.atEnd();++it){auto part=it.fragment();if(!part.isValid())continue;const int from=qMax(start,part.position()),to=qMin(end,part.position()+part.length());if(to<=from)continue;auto f=part.charFormat();if(f.isImageFormat()){auto image=f.toImageFormat();value+=text("![图片](")+Storage::unifiedImageUrl(libraryRoot,document()->baseUrl().toLocalFile(),image.name())+u')';continue;}auto raw=part.text().mid(from-part.position(),to-from);
        if(f.fontFixedPitch()){
            int ticks=1;auto runs=QRegularExpression(text("`+")).globalMatch(raw);
            while(runs.hasNext())ticks=qMax(ticks,int(runs.next().capturedLength()+1));
            QString fence(ticks,u'`');
            if(raw.startsWith(u'`')||raw.endsWith(u'`'))raw=u' '+raw+u' ';
            value+=fence+raw+fence;continue;
        }
        QString s=escape(raw);s.replace(QChar::LineSeparator,text("<br>"));if(f.fontWeight()>=QFont::Bold)s=text("**")+s+text("**");if(f.fontItalic())s=u'*'+s+u'*';if(f.fontStrikeOut())s=text("~~")+s+text("~~");if(f.isAnchor()&&!f.anchorHref().isEmpty())s=u'['+s+text("](")+f.anchorHref()+u')';value+=s;}return value;};
    auto plain=[](const QTextBlock &block){if(block.textList()||block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel)>0||block.blockFormat().headingLevel()>0)return false;for(auto it=block.begin();!it.atEnd();++it){auto f=it.fragment().charFormat();if(f.fontFixedPitch()||f.isImageFormat()||f.isAnchor()||f.fontWeight()>=QFont::Bold||f.fontItalic()||f.fontStrikeOut())return false;}return true;};
    QString output=frontMatter;QStringList pending;
    auto flush=[&]{if(pending.isEmpty())return;const QString raw=pending.join(u'\n');int longest=0;auto matches=QRegularExpression(text("`+")).globalMatch(raw);while(matches.hasNext())longest=qMax(longest,int(matches.next().capturedLength()));const QString fence(qMax(3,longest+1),u'`');output+=fence+text("nodepad-plain\n")+raw+u'\n'+fence+text("\n\n");pending.clear();};
    std::function<void(QTextFrame*)> write=[&](QTextFrame *frame){for(auto it=frame->begin();!it.atEnd();++it){
        if(auto child=it.currentFrame()){flush();if(auto target=qobject_cast<QTextTable*>(child)){
            for(int r=0;r<target->rows();++r){output+=u'|';for(int c=0;c<target->columns();++c){auto cell=target->cellAt(r,c);QStringList blocks;const int start=cell.firstCursorPosition().position(),finish=cell.lastCursorPosition().position();if(start<finish)for(auto b=cell.firstCursorPosition().block();b.isValid()&&b.position()<finish;b=b.next())blocks.append(inlineText(b,start,finish));output+=u' '+blocks.join(text("<br>"))+text(" |");}output+=u'\n';if(r==0){output+=u'|';for(int c=0;c<target->columns();++c)output+=text(" --- |");output+=u'\n';}}
            output+=u'\n';
        }else if(child->frameFormat().hasProperty(SpecialKind)){
            const auto kind=child->frameFormat().stringProperty(SpecialKind);QStringList lines;
            for(auto part=child->begin();!part.atEnd();++part){const auto block=part.currentBlock();if(block.isValid())lines.append(kind==text("code")?block.text().replace(QChar::LineSeparator,u'\n'):inlineText(block));}
            if(kind==text("code")){const auto body=lines.join(u'\n');int longest=0;auto runs=QRegularExpression(text("`+")).globalMatch(body);while(runs.hasNext())longest=qMax(longest,int(runs.next().capturedLength()));const auto fence=QString(qMax(3,longest+1),u'`');output+=fence+child->frameFormat().stringProperty(CodeLanguage)+u'\n'+body+u'\n'+fence+text("\n\n");}
            else {output+=text("> [!")+kind+text("]\n");for(int i=0;i<lines.size();++i){if(i)output+=text("> \n");output+=text("> ")+lines[i]+u'\n';}output+=u'\n';}
        }else write(child);continue;}
        auto block=it.currentBlock();if(!block.isValid())continue;
        if(block.text().isEmpty()){auto adjacent=[&](const QTextBlock &other){return other.isValid()&&QTextCursor(other).currentFrame()->frameFormat().hasProperty(SpecialKind);};if(adjacent(block.previous())||adjacent(block.next()))continue;}
        if(block.blockFormat().hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)){
            flush();output+=text("---\n\n");continue;
        }
        if(plain(block)){pending.append(block.text().replace(QChar::LineSeparator,u'\n'));continue;}
        flush();QString prefix;const int level=block.blockFormat().headingLevel();if(level)prefix=QString(qBound(1,level,6),u'#')+u' ';
        bool isListBlock=false;
        if(auto list=block.textList()){
            isListBlock=true;
            prefix=QString(qMax(0,list->format().indent()-1)*4,u' ');
            const auto marker=block.blockFormat().marker();
            if(marker==QTextBlockFormat::MarkerType::Checked)prefix+=text("- [x] ");
            else if(marker==QTextBlockFormat::MarkerType::Unchecked)prefix+=text("- [ ] ");
            else if(isOrderedListStyle(list->format().style()))prefix+=QString::number(list->itemNumber(block)+1)+text(". ");
            else prefix+=text("- ");
        }
        const bool nextInList=isListBlock&&block.next().isValid()&&QTextCursor(block.next()).currentFrame()==frame&&block.next().textList()!=nullptr;
        prefix=text("> ").repeated(block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel))+prefix;
        output+=prefix+inlineText(block)+(nextInList?text("\n"):text("\n\n"));
    }flush();};
    write(document()->rootFrame());return output;
}
void NoteEditor::loadMarkdown(const QString &content,const QString &path,const QJsonObject &metadata) {
    static const QRegularExpression header(text("\\A---[ \\t]*\\n[\\s\\S]*?^(?:---|\\.\\.\\.)[ \\t]*(?:\\n|$)"),QRegularExpression::MultilineOption);
    frontMatter=header.match(content).captured();
    const auto body=content.mid(frontMatter.size());
    if(!frontMatter.isEmpty()&&!frontMatter.endsWith(u'\n'))frontMatter+=u'\n';
    QVector<SpecialBlock> specialBlocks;const auto prepared=prepareSpecialBlocks(body,specialBlocks);QString rendered=prepared;
    const QRegularExpression fences(text("^(`{3,})nodepad-plain\\n([\\s\\S]*?)\\n\\1(?:\\n|$)"),QRegularExpression::MultilineOption);
    auto matches=fences.globalMatch(prepared);QList<QRegularExpressionMatch> ranges;while(matches.hasNext())ranges.append(matches.next());
    for(auto it=ranges.crbegin();it!=ranges.crend();++it)rendered.replace(it->capturedStart(),it->capturedLength(),text("<pre data-plain-text=\"true\"><code>")+it->captured(2).toHtmlEscaped()+text("</code></pre>\n"));
    const QString extra=metadata.isEmpty()?QString():text("\n<!--shiye-layout:")+QString::fromLatin1(QJsonDocument(metadata).toJson(QJsonDocument::Compact).toBase64())+text("-->\n");
    loadContent(rendered+extra,path,true);
    restoreSpecialBlocks(specialBlocks);
    if(!specialBlocks.isEmpty()) {
        const auto images=metadata.value(text("images")).toArray();int index=0;
        setUndoRedoEnabled(false);
        for(auto block=document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it){const auto fragment=it.fragment();if(!fragment.charFormat().isImageFormat())continue;if(index<images.size()){const auto values=images[index].toObject();auto format=fragment.charFormat().toImageFormat();format.setProperty(OriginalWidth,values.value(text("w")).toDouble());format.setProperty(OriginalHeight,values.value(text("h")).toDouble());format.setWidth(values.value(text("displayWidth")).toDouble());format.setHeight(values.value(text("displayHeight")).toDouble());QTextCursor cursor(document());cursor.setPosition(fragment.position());cursor.setPosition(fragment.position()+fragment.length(),QTextCursor::KeepAnchor);cursor.setCharFormat(format);}++index;}
        restoreListLayouts(metadata.value(text("lists")).toArray());
        setUndoRedoEnabled(true);document()->setModified(false);
    }
}

void NoteEditor::insertTable(int rows,int columns) {
    if(specialFrame()){emit problem(text("请先按 Ctrl+Enter 离开代码块或警告框，再插入表格。"));return;}
    if(rows<1||rows>100||columns<1||columns>30) return;
    QScopedValueRollback<bool> guard(pointerEdit,true);
    clearObjects();QTextCursor cursor=textCursor();cursor.beginEditBlock();
    const int avail=qMax(240,viewport()->width()-int(document()->documentMargin()*2)-28);
    const int colW=qMax(60,avail/columns);
    QTextTableFormat f; f.setBorder(0); f.setBorderCollapse(true);
    f.setCellPadding(6); f.setCellSpacing(0); f.setWidth(QTextLength(QTextLength::FixedLength,colW*columns));
    QList<QTextLength> widths;for(int c=0;c<columns;++c) widths.append(QTextLength(QTextLength::FixedLength,colW));
    f.setColumnWidthConstraints(widths);
    table=cursor.insertTable(rows,columns,f);
    for(int r=0;r<rows;++r)for(int c=0;c<columns;++c){auto cell=table->cellAt(r,c);auto cf=cell.format().toTableCellFormat();cf.setPadding(6);cf.setProperty(CellPadding,6);cell.setFormat(cf);}
    ensureBorders(table);cursor.endEditBlock();
    setTextCursor(table->cellAt(0,0).firstCursorPosition());selectCells(table,0,0,0,0);setFocus();
}

QTextTable *NoteEditor::activeTable() const { return table ? table.data() : textCursor().currentTable(); }
void NoteEditor::clearObjects() { table=nullptr;cells.clear();selectionMode=CellMode;imagePosition=-1;viewport()->update();emit objectChanged(); }
void NoteEditor::selectCells(QTextTable *target,int r1,int c1,int r2,int c2,bool append) {
    if(!target)return;
    if(table!=target||!append)cells.clear();
    table=target;imagePosition=-1;
    for(int r=qMax(0,qMin(r1,r2));r<=qMin(target->rows()-1,qMax(r1,r2));++r)
        for(int c=qMax(0,qMin(c1,c2));c<=qMin(target->columns()-1,qMax(c1,c2));++c)cells.insert({r,c});
    viewport()->update();emit objectChanged();
}
void NoteEditor::refreshSelection() {
    if((!table || cells.isEmpty()) && textCursor().currentTable()) {
        table=textCursor().currentTable(); auto cell=table->cellAt(textCursor());cells.insert({cell.row(),cell.column()});anchor={cell.row(),cell.column()};
    }
    viewport()->update(); emit objectChanged();
}
void NoteEditor::selectRows() {
    refreshSelection();if(!table)return;auto copy=cells;for(auto p:copy)selectCells(table,p.first,0,p.first,table->columns()-1,true);selectionMode=RowMode;
}
void NoteEditor::selectColumns() {
    refreshSelection();if(!table)return;auto copy=cells;for(auto p:copy)selectCells(table,0,p.second,table->rows()-1,p.second,true);selectionMode=ColumnMode;
}
void NoteEditor::selectTable() { refreshSelection();if(table)selectCells(table,0,0,table->rows()-1,table->columns()-1);selectionMode=CellMode; }
void NoteEditor::alignCells(Qt::Alignment alignment) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();auto edit=textCursor();edit.beginEditBlock();
    if(table&&!cells.isEmpty())for(auto p:cells) {
        auto cell=table->cellAt(p.first,p.second);auto cursor=cell.firstCursorPosition();cursor.setPosition(cell.lastCursorPosition().position(),QTextCursor::KeepAnchor);
        QTextBlockFormat f;f.setAlignment(alignment);cursor.mergeBlockFormat(f);
    } else setAlignment(alignment);
    edit.endEditBlock();viewport()->update();
}
void NoteEditor::verticalAlignCells(QTextCharFormat::VerticalAlignment alignment) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();if(!table)return;auto edit=textCursor();edit.beginEditBlock();
    QMap<int,qreal> heights;
    for(auto p:cells){auto cell=table->cellAt(p.first,p.second);auto f=cell.format().toTableCellFormat();
        heights[p.first]=qMax(heights.value(p.first),f.doubleProperty(RowHeight)>0?f.doubleProperty(RowHeight):cellRectangle(table,p.first,p.second).height());
        f.setVerticalAlignment(alignment);cell.setFormat(f);
    }
    markRows(heights);
    edit.endEditBlock();viewport()->update();
}
QMap<int,qreal> NoteEditor::columnWidths(QTextTable *target) const {
    QMap<int,qreal> result; const auto constraints=target->format().columnWidthConstraints();
    const qreal total=document()->documentLayout()->frameBoundingRect(target).width();
    for(int c=0;c<target->columns();++c)result[c]=c<constraints.size()&&constraints[c].type()==QTextLength::FixedLength?constraints[c].rawValue():total/target->columns();
    return result;
}
void NoteEditor::markColumns(const QMap<int,qreal> &widths) {
    if(!table)return;
    auto all=columnWidths(table);for(auto it=widths.cbegin();it!=widths.cend();++it)all[it.key()]=qBound(24.0,it.value(),3000.0);
    auto format=table->format();QList<QTextLength> constraints;qreal total=0;
    for(int c=0;c<table->columns();++c){total+=all[c];constraints.append(QTextLength(QTextLength::FixedLength,all[c]));}
    format.setColumnWidthConstraints(constraints);format.setWidth(QTextLength(QTextLength::FixedLength,total));table->setFormat(format);viewport()->update();
}
void NoteEditor::setSelectedColumnWidth(qreal width) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();if(!table)return;QMap<int,qreal> values;for(auto p:cells)values[p.second]=width;
    auto edit=textCursor();edit.beginEditBlock();markColumns(values);edit.endEditBlock();
}
void NoteEditor::markRows(const QMap<int,qreal> &heights) {
    if(!table)return;
    // QTextTable has no row-height setter. Allocate the extra space above and/or
    // below the content according to its alignment. Putting all space below the
    // text consumes the room that Qt would otherwise use for vertical centering.
    document()->documentLayout()->documentSize();
    for(auto it=heights.cbegin();it!=heights.cend();++it) {
        if(it.key()<0||it.key()>=table->rows())continue;
        QMap<int,qreal> contents,bases;
        const qreal requested=qBound(20.0,it.value(),1500.0);
        qreal target=requested;
        for(int c=0;c<table->columns();++c) {
            auto cell=table->cellAt(it.key(),c);auto f=cell.format().toTableCellFormat();
            const qreal base=f.hasProperty(CellPadding)?f.doubleProperty(CellPadding):4;
            qreal content=0;
            for(auto b=cell.firstCursorPosition().block();b.isValid()&&b.position()<=cell.lastCursorPosition().position();b=b.next())
                content+=document()->documentLayout()->blockBoundingRect(b).height();
            contents[c]=content;bases[c]=base;target=qMax(target,content+base*2+2);
        }
        for(int c=0;c<table->columns();++c) {
            auto cell=table->cellAt(it.key(),c);auto f=cell.format().toTableCellFormat();
            const qreal base=bases[c],space=qMax(0.0,target-contents[c]-base*2-2);
            const qreal above=f.verticalAlignment()==QTextCharFormat::AlignBottom?space:f.verticalAlignment()==QTextCharFormat::AlignMiddle?space/2:0;
            f.setProperty(RowHeight,requested);f.setProperty(CellPadding,base);f.setTopPadding(base+above);f.setBottomPadding(base+space-above);
            f.setLeftPadding(base);f.setRightPadding(base);cell.setFormat(f);
        }
    }
    viewport()->update();
}
void NoteEditor::setSelectedRowHeight(qreal height) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();if(!table)return;QMap<int,qreal> values;for(auto p:cells)values[p.first]=height;
    auto edit=textCursor();edit.beginEditBlock();markRows(values);edit.endEditBlock();
}
void NoteEditor::setSelectedPadding(qreal padding) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();if(!table)return;auto edit=textCursor();edit.beginEditBlock();QMap<int,qreal> heights;
    for(auto p:cells){auto cell=table->cellAt(p.first,p.second);auto f=cell.format().toTableCellFormat();f.setPadding(padding);f.setProperty(CellPadding,padding);if(f.doubleProperty(RowHeight)>0)heights[p.first]=f.doubleProperty(RowHeight);cell.setFormat(f);}
    markRows(heights);edit.endEditBlock();
}
void NoteEditor::alignTable(Qt::Alignment alignment) { refreshSelection();if(!table)return;auto f=table->format();f.setAlignment(alignment);table->setFormat(f); }
void NoteEditor::changeStructure(const QString &operation) {
    QScopedValueRollback<bool> guard(pointerEdit,true);
    refreshSelection();if(!table)return;auto target=table;auto edit=textCursor();edit.beginEditBlock();QSet<int> rs,cs;
    for(auto p:cells){rs.insert(p.first);cs.insert(p.second);}if(rs.isEmpty()){rs.insert(0);cs.insert(0);}
    auto rows=rs.values();auto cols=cs.values();std::sort(rows.begin(),rows.end());std::sort(cols.begin(),cols.end());
    if(operation==text("above"))target->insertRows(rows.first(),1);
    if(operation==text("below"))target->insertRows(rows.last()+1,1);
    if(operation==text("left"))target->insertColumns(cols.first(),1);
    if(operation==text("right"))target->insertColumns(cols.last()+1,1);
    if(operation==text("rows"))for(auto it=rows.crbegin();it!=rows.crend()&&table;++it)target->removeRows(*it,1);
    if(operation==text("columns"))for(auto it=cols.crbegin();it!=cols.crend()&&table;++it)target->removeColumns(*it,1);
    if(operation==text("table"))target->removeRows(0,target->rows());
    if(target)ensureBorders(target);
    edit.endEditBlock();clearObjects();
}

void NoteEditor::insertLocalImage(const QImage &image, const QByteArray &encodedPng) {
    if(auto frame=specialFrame();frame&&frame->frameFormat().stringProperty(SpecialKind)==text("code")){emit problem(text("代码块内仅支持文本，请先按 Ctrl+Enter 再插入图片。"));return;}
    if(image.isNull()||image.sizeInBytes()>200*1024*1024){emit problem(text("图片无效或解码后超过 200 MB"));return;}
    const QString assets=QDir(libraryRoot).filePath(text(".nodepad/assets"));
    if(!Storage::writablePath(assets)||!Storage::withinWorkspace(libraryRoot,assets)||!QDir().mkpath(assets)){emit problem(text("无法在当前工作区内创建图片目录"));return;}
    QByteArray bytes=encodedPng;
    if(bytes.isEmpty()){QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);image.save(&buffer,"PNG");}
    const QString name=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())+text(".png");
    const QString path=QDir(assets).filePath(name);if(!Storage::writablePath(path)){emit problem(text("图片路径必须位于工作区内"));return;}if(!QFileInfo::exists(path)) {
        QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){emit problem(text("图片保存失败"));return;}
    }
    const QString relative=QDir(document()->baseUrl().toLocalFile()).relativeFilePath(path);
    document()->addResource(QTextDocument::ImageResource,QUrl(relative),image);
    const qreal ratio=qMax(image.devicePixelRatio(),viewport()->devicePixelRatioF());
    const qreal origW=image.width()/ratio,origH=image.height()/ratio;
    qreal dispW=origW,dispH=origH;
    const qreal maxViewportW=viewport()->width()-document()->documentMargin()*2-20;
    if(viewport()->isVisible()&&maxViewportW>=240&&dispW>maxViewportW){
        dispW=maxViewportW;
        dispH=origW>0?dispW*(origH/origW):dispH;
    }
    QTextImageFormat f;f.setName(relative);f.setWidth(dispW);f.setHeight(dispH);
    f.setProperty(OriginalWidth,origW);f.setProperty(OriginalHeight,origH);
    auto cursor=textCursor();const auto insertionFormat=typingFormat(cursor.charFormat());cursor.beginEditBlock();const int pos=cursor.selectionStart();cursor.insertImage(f);cursor.endEditBlock();setTextCursor(cursor);
    setCurrentCharFormat(insertionFormat);
    imagePosition=pos;table=nullptr;cells.clear();viewport()->update();emit objectChanged();
}
void NoteEditor::insertImageFile(const QString &file) {
    if(QFileInfo(file).size()>20*1024*1024){emit problem(text("单张图片最多 20 MB"));return;}
    const QByteArray raw=Storage::read(file);
    if(raw.startsWith("\x89PNG\r\n\x1a\n")){const QImage png=QImage::fromData(raw,"PNG");if(!png.isNull()){insertLocalImage(png,raw);return;}}
    insertLocalImage(QImage::fromData(raw));
}
bool NoteEditor::canInsertFromMimeData(const QMimeData *source) const { return source->hasImage()||source->hasFormat(text("image/png"))||source->hasText()||source->hasUrls()||QTextEdit::canInsertFromMimeData(source); }
bool NoteEditor::copyCells() const{
    if(!table||cells.isEmpty()||textCursor().hasSelection())return false;
    int top=table->rows(),left=table->columns(),bottom=0,right=0;
    for(auto [r,c]:cells){top=qMin(top,r);left=qMin(left,c);bottom=qMax(bottom,r);right=qMax(right,c);}
    QStringList rows;QString html=text("<table>");
    for(int r=top;r<=bottom;++r){
        QStringList fields;html+=text("<tr>");
        for(int c=left;c<=right;++c){
            QString value;
            if(cells.contains({r,c})){
                const auto cell=table->cellAt(r,c);auto cursor=cell.firstCursorPosition();
                cursor.setPosition(cell.lastCursorPosition().position(),QTextCursor::KeepAnchor);
                value=cursor.selectedText().replace(QChar::ParagraphSeparator,u'\n').replace(QChar::LineSeparator,u'\n');
            }
            html+=text("<td>")+value.toHtmlEscaped().replace(u'\n',text("<br>"))+text("</td>");
            if(value.contains(u'\t')||value.contains(u'\n')||value.contains(u'"'))value=u'"'+value.replace(u'"',text("\"\""))+u'"';
            fields.append(value);
        }
        rows.append(fields.join(u'\t'));html+=text("</tr>");
    }
    auto mime=new QMimeData;mime->setHtml(html+text("</table>"));mime->setText(rows.join(u'\n'));
    QApplication::clipboard()->setMimeData(mime);return true;
}
void NoteEditor::insertFromMimeData(const QMimeData *source) {
    if(auto target=activeTable();target&&source->hasText()&&!specialFrame()){
        auto data=source->text().replace(text("\r\n"),text("\n"));
        if(data.endsWith(u'\n'))data.chop(1);
        if(data.contains(u'\t')||(data.contains(u'\n')&&source->hasHtml()&&source->html().contains(text("<table"),Qt::CaseInsensitive))){
            QList<QStringList> grid;QStringList row;QString field;bool quoted=false;
            for(qsizetype i=0;i<data.size();++i){
                const auto ch=data[i];
                if(ch==u'"'&&(quoted||field.isEmpty())){
                    if(quoted&&i+1<data.size()&&data[i+1]==u'"'){field+=ch;++i;}
                    else quoted=!quoted;
                }else if(!quoted&&(ch==u'\t'||ch==u'\n')){
                    row.append(field);field.clear();
                    if(ch==u'\n'){grid.append(row);row.clear();}
                }else field+=ch;
            }
            row.append(field);grid.append(row);
            auto cell=target->cellAt(textCursor());int top=cell.row(),left=cell.column(),width=0;
            if(!cells.isEmpty()){
                top=target->rows();left=target->columns();
                for(auto [r,c]:std::as_const(cells)){top=qMin(top,r);left=qMin(left,c);}
            }
            for(const auto &fields:grid)width=qMax(width,int(fields.size()));
            if(quoted||top<0||left<0||top+grid.size()>target->rows()||left+width>target->columns()){
                emit problem(text("粘贴范围超出表格或引号未闭合，请检查内容及目标行列。"));return;
            }
            QTextCursor edit(document());edit.beginEditBlock();
            for(int r=0;r<grid.size();++r)for(int c=0;c<grid[r].size();++c){
                const auto dst=target->cellAt(top+r,left+c);auto cursor=dst.firstCursorPosition();
                cursor.setPosition(dst.lastCursorPosition().position(),QTextCursor::KeepAnchor);
                cursor.insertText(grid[r][c],typingFormat(cursor.charFormat()));
            }
            edit.endEditBlock();selectCells(target,top,left,top+grid.size()-1,left+width-1);return;
        }
    }
    clearObjects();
    if(auto frame=specialFrame();frame&&source->hasText()){auto cursor=textCursor();cursor.beginEditBlock();cursor.insertText(source->text().replace(text("\r\n"),text("\n")).replace(u'\r',u'\n'));styleSpecialBlock(frame);updateCodeLanguage(frame);cursor.endEditBlock();setTextCursor(cursor);ensureCursorVisible();return;}
    if((source->hasImage()||source->hasFormat(text("image/png")))&&!(source->hasHtml()&&source->html().contains(text("<table"),Qt::CaseInsensitive))){
        auto image=qvariant_cast<QImage>(source->imageData());
        QByteArray rawPng;
        for(const auto &format:{text("image/png"),text("application/x-qt-windows-mime;value=\"PNG\"")})if(source->hasFormat(format)){
            const auto candidate=source->data(format);
            const auto png=QImage::fromData(candidate,"PNG");
            if(!png.isNull()&&(image.isNull()||qint64(png.width())*png.height()>qint64(image.width())*image.height())){image=png;rawPng=candidate;}
        }
        insertLocalImage(image,rawPng);return;
    }
    if(source->hasUrls()) { for(auto url:source->urls())if(url.isLocalFile())insertImageFile(url.toLocalFile());return; }
    auto cursor=textCursor();cursor.beginEditBlock();
    // Text-editor clipboard HTML can contain thousands of styled spans. Plain
    // text takes the direct document-buffer path; genuine tables retain markup.
    if(source->hasHtml()&&source->html().contains(text("<table"),Qt::CaseInsensitive))cursor.insertHtml(source->html());
    else cursor.insertText(source->text().replace(text("\r\n"),text("\n")).replace(u'\r',u'\n'));
    normalizeParagraphs(cursor);cursor.endEditBlock();setTextCursor(cursor);
}
QTextCursor NoteEditor::imageCursor() const {
    QTextCursor cursor(document());if(imagePosition<0||imagePosition+1>=document()->characterCount())return cursor;
    cursor.setPosition(imagePosition);cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);return cursor;
}
QImage NoteEditor::selectedImage() const {
    auto cursor=imageCursor();if(cursor.selectedText()!=QString(QChar::ObjectReplacementCharacter)||!cursor.charFormat().isImageFormat())return {};
    return qvariant_cast<QImage>(document()->resource(QTextDocument::ImageResource,QUrl(cursor.charFormat().toImageFormat().name())));
}
int NoteEditor::imageWidth() const { return imagePosition<0?0:qRound(imageCursor().charFormat().toImageFormat().width()); }
QString NoteEditor::imageDisplayInfo() const {
    const auto image=selectedImage();if(image.isNull())return {};
    const auto width=imageCursor().charFormat().toImageFormat().width()*viewport()->devicePixelRatioF();
    return text("原图 %1 × %2 · 显示 %3%").arg(image.width()).arg(image.height()).arg(qRound(100*width/image.width()));
}
void NoteEditor::setImageWidth(qreal width) {
    if(imagePosition<0)return;
    auto cursor=imageCursor();if(!cursor.charFormat().isImageFormat())return;
    auto format=cursor.charFormat().toImageFormat();
    const auto img=selectedImage();
    qreal ratio=1.0;
    if(!img.isNull()&&img.width()>0)ratio=qreal(img.height())/img.width();
    else if(format.doubleProperty(OriginalWidth)>0&&format.doubleProperty(OriginalHeight)>0)ratio=format.doubleProperty(OriginalHeight)/format.doubleProperty(OriginalWidth);
    else if(format.width()>0)ratio=format.height()/format.width();
    width=qBound(16.0,width,10000.0);format.setWidth(width);format.setHeight(width*ratio);cursor.setCharFormat(format);viewport()->update();emit objectChanged();
}
void NoteEditor::restoreImageSize() {
    const auto image=selectedImage();if(image.isNull())return;auto cursor=imageCursor();auto f=cursor.charFormat().toImageFormat();
    f.setWidth(f.doubleProperty(OriginalWidth)>0?f.doubleProperty(OriginalWidth):image.width()/qMax(1.0,image.devicePixelRatio()));
    f.setHeight(f.doubleProperty(OriginalHeight)>0?f.doubleProperty(OriginalHeight):image.height()/qMax(1.0,image.devicePixelRatio()));cursor.setCharFormat(f);emit objectChanged();viewport()->update();
}
QPointF NoteEditor::documentOffset() const {
    const auto b=document()->begin();QTextCursor cursor(b);
    return QPointF(0,cursorRect(cursor).top()-document()->documentLayout()->blockBoundingRect(b).top())-QPointF(horizontalScrollBar()->value(),0);
}
QRectF NoteEditor::cellRectangle(QTextTable *target,int row,int column) const {
    auto cell=target->cellAt(row,column);if(!cell.isValid())return {};
    const auto f=cell.format().toTableCellFormat();auto layout=document()->documentLayout();
    auto first=layout->blockBoundingRect(cell.firstCursorPosition().block());auto last=layout->blockBoundingRect(cell.lastCursorPosition().block());
    const auto tf=target->format();const qreal top=f.hasProperty(QTextFormat::TableCellTopPadding)?f.topPadding():tf.cellPadding();
    const qreal bottom=f.hasProperty(QTextFormat::TableCellBottomPadding)?f.bottomPadding():tf.cellPadding();
    const qreal left=f.hasProperty(QTextFormat::TableCellLeftPadding)?f.leftPadding():tf.cellPadding();
    const qreal right=f.hasProperty(QTextFormat::TableCellRightPadding)?f.rightPadding():tf.cellPadding();
    return QRectF(first.left()-left-1,first.top()-top-1,first.width()+left+right+2,last.bottom()+bottom+1-(first.top()-top-1)).translated(documentOffset());
}
void NoteEditor::setImagePixelActualSize(){
    if(imagePosition<0)return;
    const auto image=selectedImage();if(image.isNull())return;
    auto cursor=imageCursor();auto format=cursor.charFormat().toImageFormat();const auto ratio=qMax(1.0,viewport()->devicePixelRatioF());
    format.setWidth(image.width()/ratio);format.setHeight(image.height()/ratio);cursor.setCharFormat(format);emit objectChanged();viewport()->update();
}
QRectF NoteEditor::imageRectangle() const {
    if(imagePosition<0)return {};
    auto cursor=imageCursor();if(cursor.selectedText()!=QString(QChar::ObjectReplacementCharacter)||!cursor.charFormat().isImageFormat())return {};
    const auto format=cursor.charFormat().toImageFormat();
    QSizeF dispSize(format.width(),format.height());
    if(auto handler=document()->documentLayout()->handlerForObject(QTextFormat::ImageObject)){
        const QSizeF intrinsic=handler->intrinsicSize(document(),imagePosition,format);
        if(intrinsic.isValid()&&intrinsic.width()>0&&intrinsic.height()>0)dispSize=intrinsic;
    }
    cursor.clearSelection();cursor.setPosition(imagePosition);auto rect=cursorRect(cursor);
    return QRectF(rect.left(),rect.bottom()-dispSize.height()+1,dispSize.width(),dispSize.height());
}
QTextTableCell NoteEditor::cellAt(const QPoint &point) const {
    auto cursor=cursorForPosition(point);auto target=cursor.currentTable();if(!target)return {};
    auto cell=target->cellAt(cursor);if(cell.isValid()&&cellRectangle(target,cell.row(),cell.column()).adjusted(-3,-3,3,3).contains(point))return cell;
    return {};
}
NoteEditor::Drag NoteEditor::boundaryAt(const QPoint &point,QTextTable **out,int *index) const {
    auto cell=cellAt(point);if(!cell.isValid())return None;auto target=cell.firstCursorPosition().currentTable();
    const auto rect=cellRectangle(target,cell.row(),cell.column());
    *out=target;
    if(std::abs(point.x()-rect.right())<=5){*index=cell.column();return ColumnDrag;}
    if(std::abs(point.x()-rect.left())<=5&&cell.column()>0){*index=cell.column()-1;return ColumnDrag;}
    if(std::abs(point.y()-rect.bottom())<=5){*index=cell.row();return RowDrag;}
    if(std::abs(point.y()-rect.top())<=5&&cell.row()>0){*index=cell.row()-1;return RowDrag;}
    return None;
}
void NoteEditor::mousePressEvent(QMouseEvent *event) {
    if(event->button()!=Qt::LeftButton){QTextEdit::mousePressEvent(event);return;}
    setFocus();
    if(toggleCheckboxAtPoint(event->pos())){event->accept();return;}
    pointerEdit=true;
    if(imagePosition>=0&&QRectF(imageRectangle().bottomRight()-QPointF(8,8),QSizeF(16,16)).contains(event->position())) {
        drag=ImageDrag;dragStart=event->position();auto f=imageCursor().charFormat().toImageFormat();originalImage={f.width(),f.height()};
    } else {
        QTextTable *target=nullptr;int index=-1;drag=boundaryAt(event->pos(),&target,&index);
        if(drag!=None) {
            if(table!=target)cells.clear();
            table=target;imagePosition=-1;dragIndex=index;dragStart=event->position();originalSizes.clear();
            if(drag==ColumnDrag){auto widths=columnWidths(table);for(auto p:cells)originalSizes[p.second]=widths[p.second];if(!originalSizes.contains(index)){originalSizes.clear();originalSizes[index]=widths[index];}}
            else {for(auto p:cells)originalSizes[p.first]=cellRectangle(table,p.first,0).height();if(!originalSizes.contains(index)){originalSizes.clear();originalSizes[index]=cellRectangle(table,index,0).height();}}
        } else {
            auto cursor=cursorForPosition(event->pos());int pos=cursor.position();
            QTextCursor candidate(document());bool found=false;
            for(int p:QList<int>{pos,pos-1})if(p>=0&&p+1<document()->characterCount()) {
                candidate.setPosition(p);candidate.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);
                if(candidate.selectedText()==QString(QChar::ObjectReplacementCharacter)&&candidate.charFormat().isImageFormat()){
                    imagePosition=p;
                    if(imageRectangle().adjusted(-3,-3,3,3).contains(event->position())){found=true;break;}
                    imagePosition=-1;
                }
            }
            if(found){table=nullptr;cells.clear();setTextCursor(candidate);emit objectChanged();}
            else {
                imagePosition=-1;const auto cell=cellAt(event->pos());
                if(cell.isValid()) {
                    auto targetCell=cell.firstCursorPosition().currentTable();const bool shift=event->modifiers().testFlag(Qt::ShiftModifier),ctrl=event->modifiers().testFlag(Qt::ControlModifier);
                    if(!shift&&!ctrl)selectionMode=CellMode;
                    if(table!=targetCell){cells.clear();selectionMode=CellMode;anchor={cell.row(),cell.column()};}
                    if(!shift)anchor={cell.row(),cell.column()};
                    if(ctrl&&cells.contains({cell.row(),cell.column()})&&selectionMode==CellMode)cells.remove({cell.row(),cell.column()});
                    else if(selectionMode==RowMode)selectCells(targetCell,shift?anchor.first:cell.row(),0,cell.row(),targetCell->columns()-1,ctrl);
                    else if(selectionMode==ColumnMode)selectCells(targetCell,0,shift?anchor.second:cell.column(),targetCell->rows()-1,cell.column(),ctrl);
                    else selectCells(targetCell,shift?anchor.first:cell.row(),shift?anchor.second:cell.column(),cell.row(),cell.column(),ctrl);
                    table=targetCell;setTextCursor(cursor);selecting=true;dragStart=event->position();
                }else {clearObjects();QTextEdit::mousePressEvent(event);}
            }
        }
    }
    if(drag!=None){auto edit=textCursor();edit.beginEditBlock();}
    pointerEdit=false;viewport()->update();
    auto clicked=specialFrame();
    if(!clicked||clicked->frameFormat().stringProperty(CodeLanguage).compare(text("mermaid"),Qt::CaseInsensitive)!=0)for(auto child:document()->rootFrame()->childFrames())if(child->frameFormat().stringProperty(CodeLanguage).compare(text("mermaid"),Qt::CaseInsensitive)==0&&document()->documentLayout()->frameBoundingRect(child).translated(documentOffset()).contains(event->position())){setTextCursor(child->firstCursorPosition());clicked=child;break;}
    if(clicked&&clicked->frameFormat().stringProperty(CodeLanguage).compare(text("mermaid"),Qt::CaseInsensitive)==0)emit codeBlockActivated();
}
void NoteEditor::mouseMoveEvent(QMouseEvent *event) {
    if(drag==ImageDrag){setImageWidth(originalImage.width()+event->position().x()-dragStart.x());return;}
    if(drag==ColumnDrag||drag==RowDrag){auto values=originalSizes;const qreal delta=drag==ColumnDrag?event->position().x()-dragStart.x():event->position().y()-dragStart.y();for(auto it=values.begin();it!=values.end();++it)it.value()+=delta;if(drag==ColumnDrag)markColumns(values);else markRows(values);return;}
    if(selecting&&table&&(event->position()-dragStart).manhattanLength()>5){auto cell=cellAt(event->pos());if(cell.isValid()&&cell.firstCursorPosition().currentTable()==table){
        if(selectionMode==RowMode)selectCells(table,anchor.first,0,cell.row(),table->columns()-1);
        else if(selectionMode==ColumnMode)selectCells(table,0,anchor.second,table->rows()-1,cell.column());
        else selectCells(table,anchor.first,anchor.second,cell.row(),cell.column());
    }return;}
    if(imagePosition>=0&&QRectF(imageRectangle().bottomRight()-QPointF(8,8),QSizeF(16,16)).contains(event->position()))viewport()->setCursor(Qt::SizeFDiagCursor);
    else if(isOverCheckbox(event->pos()))viewport()->setCursor(Qt::PointingHandCursor);
    else if(!document()->rootFrame()->childFrames().isEmpty()){
        QTextTable *target=nullptr;int index;const auto boundary=boundaryAt(event->pos(),&target,&index);
        viewport()->setCursor(boundary==ColumnDrag?Qt::SplitHCursor:boundary==RowDrag?Qt::SplitVCursor:Qt::IBeamCursor);
    } else viewport()->setCursor(Qt::IBeamCursor);
    QTextEdit::mouseMoveEvent(event);
}
void NoteEditor::mouseReleaseEvent(QMouseEvent *event) {
    if(drag!=None){auto edit=textCursor();edit.endEditBlock();drag=None;emit objectChanged();event->accept();}
    else if(selecting){selecting=false;event->accept();}
    else QTextEdit::mouseReleaseEvent(event);
}
void NoteEditor::mouseDoubleClickEvent(QMouseEvent *event) {
    if(imagePosition>=0){const auto image=selectedImage();if(!image.isNull()){
        auto dialog=new QDialog(this);dialog->setObjectName(text("originalImageViewer"));dialog->setAttribute(Qt::WA_DeleteOnClose);
        auto mainLayout=new QVBoxLayout(dialog);mainLayout->setContentsMargins(10,10,10,8);mainLayout->setSpacing(6);
        auto area=new ImageScrollArea;area->setAlignment(Qt::AlignCenter);
        auto label=new QLabel;label->setAttribute(Qt::WA_TransparentForMouseEvents);
        area->setWidget(label);mainLayout->addWidget(area,1);
        auto bar=new QHBoxLayout;
        auto info=new QToolButton;info->setEnabled(false);info->setObjectName(text("viewerInfoBadge"));
        bar->addWidget(info);bar->addStretch(1);
        auto btnOut=new QPushButton(text("−")),btnIn=new QPushButton(text("＋")),btnActual=new QPushButton(text("1:1 像素")),btnFit=new QPushButton(text("适应窗口"));
        btnOut->setMaximumWidth(40);btnIn->setMaximumWidth(40);
        for(auto b:{btnOut,btnIn,btnActual,btnFit})bar->addWidget(b);
        mainLayout->addLayout(bar);
        const qreal dpr=qMax(1.0,viewport()->devicePixelRatioF());
        dialog->setProperty("zoomScale",1.0);
        auto updatePreview=[dialog,label,info,image,dpr](qreal zoom){
            zoom=qBound(0.1,zoom,8.0);dialog->setProperty("zoomScale",zoom);
            const QSize targetPhys(qMax(1,qRound(image.width()*zoom)),qMax(1,qRound(image.height()*zoom)));
            QPixmap pixmap;
            if(targetPhys==image.size())pixmap=QPixmap::fromImage(image);
            else {
                QImage step=image;
                while(step.width()>targetPhys.width()*2&&step.height()>targetPhys.height()*2)
                    step=step.scaled(qMax(targetPhys.width(),(step.width()+1)/2),qMax(targetPhys.height(),(step.height()+1)/2),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
                pixmap=QPixmap::fromImage(step.scaled(targetPhys,Qt::IgnoreAspectRatio,zoom>1.0?Qt::FastTransformation:Qt::SmoothTransformation));
            }
            pixmap.setDevicePixelRatio(dpr);
            label->setPixmap(pixmap);
            const QSize logicalSize=pixmap.deviceIndependentSize().toSize();
            label->resize(logicalSize);
            const int pct=qRound(zoom*100);
            dialog->setWindowTitle(text("原图查看 · %1%").arg(pct));
            info->setText(text("分辨率 %1 × %2 px   显示比例 %3%").arg(image.width()).arg(image.height()).arg(pct));
        };
        area->zoomBy=[dialog,updatePreview](double factor){updatePreview(dialog->property("zoomScale").toDouble()*factor);};
        area->setToolTip(text("滚轮缩放 · 按住左键拖动"));
        updatePreview(1.0);
        connect(btnOut,&QPushButton::clicked,dialog,[dialog,updatePreview]{updatePreview(dialog->property("zoomScale").toDouble()*0.8);});
        connect(btnIn,&QPushButton::clicked,dialog,[dialog,updatePreview]{updatePreview(dialog->property("zoomScale").toDouble()*1.25);});
        connect(btnActual,&QPushButton::clicked,dialog,[updatePreview]{updatePreview(1.0);});
        connect(btnFit,&QPushButton::clicked,dialog,[area,image,dpr,updatePreview]{
            const QSize avail=area->viewport()->size()-QSize(16,16);
            if(avail.width()>20&&avail.height()>20){
                const qreal sx=(avail.width()*dpr)/qMax(1,image.width()),sy=(avail.height()*dpr)/qMax(1,image.height());
                updatePreview(qMin(1.0,qMin(sx,sy)));
            }
        });
        const auto initSize=label->pixmap().deviceIndependentSize().toSize();
        dialog->resize(qMin(1150,qMax(520,initSize.width()+48)),qMin(840,qMax(360,initSize.height()+96)));
        dialog->show();return;
    }}
    selecting=false;table=nullptr;cells.clear();QTextEdit::mouseDoubleClickEvent(event);
}
void NoteEditor::paintCrispTables(QPainter &painter) {
    const auto allTables=tablesIn(document()->rootFrame());
    if(allTables.isEmpty())return;
    bool invertible=false;
    const QTransform dev=painter.deviceTransform(),inv=dev.inverted(&invertible);
    const bool pixelGrid=invertible&&std::abs(dev.m12())<0.0001&&std::abs(dev.m21())<0.0001&&dev.m11()>0&&dev.m22()>0;
    const bool dark=Theme::isDark();
    const QColor headerTint   = dark ? QColor(255,255,255,11) : QColor(42,68,54,10);
    const QColor selFill      = dark ? QColor(72,154,255,40)  : QColor(43,125,233,30);
    const QColor gridColor    = dark ? QColor(text("#282e39")): QColor(text("#c6d0cb"));
    const QColor headerRule   = dark ? QColor(text("#374050")): QColor(text("#aebbb4"));
    const QColor outerBorder  = dark ? QColor(text("#323a48")): QColor(text("#b4c2bb"));
    const QColor selBorderCol = dark ? QColor(text("#4d9bff")): QColor(text("#2473d6"));
    const auto layout=document()->documentLayout();
    const QPointF offset=documentOffset();
    const QRectF viewRect=viewport()->rect();
    for(auto target:allTables){
        const int rows=target->rows(),cols=target->columns();
        if(rows<=0||cols<=0)continue;
        const QRectF frameRect=layout->frameBoundingRect(target).translated(offset);
        if(!frameRect.adjusted(-4,-4,4,4).intersects(viewRect))continue;
        QVector<qreal> lefts(cols,0),rights(cols,0),tops(rows,0),bottoms(rows,0);
        for(int c=0;c<cols;++c){
            bool init=false;
            for(int r=0;r<rows;++r){
                const auto cell=target->cellAt(r,c);
                if(!cell.isValid()||cell.column()!=c||cell.columnSpan()!=1)continue;
                const QRectF cr=cellRectangle(target,r,c);
                if(!init){lefts[c]=cr.left();rights[c]=cr.right();init=true;}
                else{lefts[c]=qMin(lefts[c],cr.left());rights[c]=qMax(rights[c],cr.right());}
            }
            if(!init){const QRectF cr=cellRectangle(target,0,c);lefts[c]=cr.left();rights[c]=cr.right();}
        }
        for(int r=0;r<rows;++r){
            bool init=false;
            for(int c=0;c<cols;++c){
                const auto cell=target->cellAt(r,c);
                if(!cell.isValid()||cell.row()!=r||cell.rowSpan()!=1)continue;
                const QRectF cr=cellRectangle(target,r,c);
                if(!init){tops[r]=cr.top();bottoms[r]=cr.bottom();init=true;}
                else{tops[r]=qMin(tops[r],cr.top());bottoms[r]=qMax(bottoms[r],cr.bottom());}
            }
            if(!init){const QRectF cr=cellRectangle(target,r,0);tops[r]=cr.top();bottoms[r]=cr.bottom();}
        }
        if(pixelGrid){
            QVector<int> colX(cols+1),rowY(rows+1);
            colX[0]=qRound(dev.map(QPointF(lefts[0],0)).x());
            for(int c=1;c<cols;++c)colX[c]=qRound(dev.map(QPointF(0.5*(rights[c-1]+lefts[c]),0)).x());
            colX[cols]=qRound(dev.map(QPointF(rights[cols-1],0)).x());
            rowY[0]=qRound(dev.map(QPointF(0,tops[0])).y());
            for(int r=1;r<rows;++r)rowY[r]=qRound(dev.map(QPointF(0,0.5*(bottoms[r-1]+tops[r]))).y());
            rowY[rows]=qRound(dev.map(QPointF(0,bottoms[rows-1])).y());
            painter.save();painter.setRenderHint(QPainter::Antialiasing,false);
            if(rows>1&&rowY[1]>rowY[0]+1&&colX[cols]>colX[0]+1){
                for(int c=0;c<cols;++c){
                    if(target==table&&cells.contains({0,c}))continue;
                    if(target->cellAt(0,c).format().background().style()!=Qt::NoBrush)continue;
                    painter.fillRect(inv.mapRect(QRectF(colX[c]+1,rowY[0]+1,qMax(0,colX[c+1]-colX[c]-1),qMax(0,rowY[1]-rowY[0]-1))),headerTint);
                }
            }
            if(target==table&&!cells.isEmpty()){
                for(const auto &p:cells){
                    if(p.first<0||p.first>=rows||p.second<0||p.second>=cols)continue;
                    painter.fillRect(inv.mapRect(QRectF(colX[p.second]+1,rowY[p.first]+1,qMax(0,colX[p.second+1]-colX[p.second]-1),qMax(0,rowY[p.first+1]-rowY[p.first]-1))),selFill);
                }
            }
            for(int r=1;r<rows;++r){
                painter.setPen(QPen(r==1?headerRule:gridColor,0));
                painter.drawLine(inv.map(QPointF(colX[0]+0.5,rowY[r]+0.5)),inv.map(QPointF(colX[cols]+0.5,rowY[r]+0.5)));
            }
            painter.setPen(QPen(gridColor,0));
            for(int c=1;c<cols;++c)painter.drawLine(inv.map(QPointF(colX[c]+0.5,rowY[0]+0.5)),inv.map(QPointF(colX[c]+0.5,rowY[rows]+0.5)));
            painter.setPen(QPen(outerBorder,0));
            painter.drawLine(inv.map(QPointF(colX[0]+0.5,rowY[0]+0.5)),inv.map(QPointF(colX[cols]+0.5,rowY[0]+0.5)));
            painter.drawLine(inv.map(QPointF(colX[0]+0.5,rowY[rows]+0.5)),inv.map(QPointF(colX[cols]+0.5,rowY[rows]+0.5)));
            painter.drawLine(inv.map(QPointF(colX[0]+0.5,rowY[0]+0.5)),inv.map(QPointF(colX[0]+0.5,rowY[rows]+0.5)));
            painter.drawLine(inv.map(QPointF(colX[cols]+0.5,rowY[0]+0.5)),inv.map(QPointF(colX[cols]+0.5,rowY[rows]+0.5)));
            if(target==table&&!cells.isEmpty()){
                const qreal selPenW=std::max(2.0,std::round(2.0*dev.m11()))/dev.m11();
                painter.setPen(QPen(selBorderCol,selPenW,Qt::SolidLine,Qt::SquareCap,Qt::MiterJoin));
                for(const auto &p:cells){
                    const int r=p.first,c=p.second;
                    if(r<0||r>=rows||c<0||c>=cols)continue;
                    if(!cells.contains({r-1,c}))painter.drawLine(inv.map(QPointF(colX[c]+0.5,rowY[r]+0.5)),inv.map(QPointF(colX[c+1]+0.5,rowY[r]+0.5)));
                    if(!cells.contains({r+1,c}))painter.drawLine(inv.map(QPointF(colX[c]+0.5,rowY[r+1]+0.5)),inv.map(QPointF(colX[c+1]+0.5,rowY[r+1]+0.5)));
                    if(!cells.contains({r,c-1}))painter.drawLine(inv.map(QPointF(colX[c]+0.5,rowY[r]+0.5)),inv.map(QPointF(colX[c]+0.5,rowY[r+1]+0.5)));
                    if(!cells.contains({r,c+1}))painter.drawLine(inv.map(QPointF(colX[c+1]+0.5,rowY[r]+0.5)),inv.map(QPointF(colX[c+1]+0.5,rowY[r+1]+0.5)));
                }
            }
            painter.restore();
        } else {
            painter.setPen(QPen(gridColor,1));painter.setBrush(Qt::NoBrush);
            for(int r=0;r<rows;++r)for(int c=0;c<cols;++c)painter.drawRect(cellRectangle(target,r,c));
            if(target==table&&!cells.isEmpty()){
                painter.setPen(QPen(selBorderCol,1.5));painter.setBrush(selFill);
                for(const auto &p:cells)if(p.first<rows&&p.second<cols)painter.drawRect(cellRectangle(target,p.first,p.second));
            }
        }
    }
}
void NoteEditor::paintEvent(QPaintEvent *event) {
    {
        QPainter prePainter(viewport());
        paintSpecialBlockBackgrounds(prePainter);
    }
    QTextEdit::paintEvent(event);
    QPainter painter(viewport());
    paintSpecialBlocks(painter);
    paintCrispTables(painter);
    paintCrispChecklists(painter);
    if(imagePosition>=0){
        const auto rect=imageRectangle();
        const bool dark=Theme::isDark();
        const QColor imgBorder=dark?QColor(text("#4d9bff")):QColor(text("#2473d6"));
        const QColor handleFill=dark?QColor(text("#161a22")):QColor(Qt::white);
        bool invertible=false;
        const QTransform dev=painter.deviceTransform(),inv=dev.inverted(&invertible);
        if(invertible&&std::abs(dev.m12())<0.0001&&std::abs(dev.m21())<0.0001&&dev.m11()>0&&dev.m22()>0){
            const QRectF phys=dev.mapRect(rect);
            const qreal left=std::round(phys.left()),top=std::round(phys.top());
            const qreal right=std::max(left+2.0,std::round(phys.right())),bottom=std::max(top+2.0,std::round(phys.bottom()));
            const qreal stroke=std::max(1.0,std::round(1.5*dev.m11()));
            const qreal handle=std::max(8.0,std::round(8.0*dev.m11()));
            painter.save();painter.setRenderHint(QPainter::Antialiasing,false);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(imgBorder,stroke/dev.m11(),Qt::SolidLine,Qt::SquareCap,Qt::MiterJoin));
            const QRectF outerPhys(left-stroke+0.5,top-stroke+0.5,(right-left)+2*stroke-1.0,(bottom-top)+2*stroke-1.0);
            painter.drawRect(inv.mapRect(outerPhys));
            const QRectF handlePhys(right-handle*0.5,bottom-handle*0.5,handle,handle);
            painter.fillRect(inv.mapRect(handlePhys),handleFill);
            painter.setPen(QPen(imgBorder,0));
            painter.drawRect(inv.mapRect(QRectF(handlePhys.left()+0.5,handlePhys.top()+0.5,handlePhys.width()-1.0,handlePhys.height()-1.0)));
            painter.restore();
        } else {
            painter.setBrush(Qt::NoBrush);painter.setPen(QPen(imgBorder,1.5));
            painter.drawRect(rect.adjusted(-1,-1,1,1));
            painter.fillRect(QRectF(rect.bottomRight()-QPointF(4,4),QSizeF(8,8)),imgBorder);
        }
    }
}
void NoteEditor::keyPressEvent(QKeyEvent *event) {
    if(event->matches(QKeySequence::Copy)&&copyCells())return;
    if(auto frame=specialFrame()) {
        if((event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter)&&event->modifiers().testFlag(Qt::ControlModifier)){leaveSpecialBlock();return;}
        if(event->key()==Qt::Key_Tab&&frame->frameFormat().stringProperty(SpecialKind)==text("code")){insertPlainText(text("    "));return;}
        if(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter){
            auto cursor=textCursor();cursor.beginEditBlock();QTextEdit::keyPressEvent(event);
            auto block=textCursor().block();
            if(block.isValid()){
                QTextCursor line(block);auto format=block.blockFormat();format.setTopMargin(0);format.setBottomMargin(0);format.setLineHeight(frame->frameFormat().stringProperty(SpecialKind)==text("code")?132:128,QTextBlockFormat::ProportionalHeight);line.setBlockFormat(format);
                if(frame->frameFormat().stringProperty(SpecialKind)==text("code")){QTextCharFormat chars;chars.setFontFamilies({text("Consolas"),text("Microsoft YaHei UI")});line.select(QTextCursor::BlockUnderCursor);line.mergeCharFormat(chars);}
            }
            cursor.endEditBlock();return;
        }
    }
    if(event->key()==Qt::Key_Escape){clearObjects();return;}
    if(event->matches(QKeySequence::Undo)||event->matches(QKeySequence::Redo)){clearObjects();QTextEdit::keyPressEvent(event);return;}
    if(handleListKeyPress(event))return;
    if(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter) {
        auto cursor=textCursor();
        if(imagePosition>=0&&cursor.selectionStart()==imagePosition&&cursor.selectionEnd()==imagePosition+1) {
            cursor.setPosition(imagePosition+1);setTextCursor(cursor);
        }
        if(!cursor.hasSelection()&&currentCharFormat().isImageFormat())setCurrentCharFormat(typingFormat(currentCharFormat()));
    }
    if(event->key()==Qt::Key_Tab&&textCursor().currentTable()) {
        auto cursor=textCursor();auto target=cursor.currentTable();const auto cell=target->cellAt(cursor);
        if(cell.row()==target->rows()-1&&cell.column()==target->columns()-1&&!event->modifiers().testFlag(Qt::ShiftModifier)){target->appendRows(1);ensureBorders(target);}
        cursor.movePosition(event->modifiers().testFlag(Qt::ShiftModifier)?QTextCursor::PreviousCell:QTextCursor::NextCell);clearObjects();setTextCursor(cursor);return;
    }
    if(imagePosition>=0&&(event->key()==Qt::Key_Delete||event->key()==Qt::Key_Backspace)){auto cursor=imageCursor();cursor.removeSelectedText();clearObjects();return;}
    if(!event->text().isEmpty()||event->key()==Qt::Key_Backspace||event->key()==Qt::Key_Delete){cells.clear();imagePosition=-1;viewport()->update();}
    QTextEdit::keyPressEvent(event);
}
void NoteEditor::insertDateSeparator(const QDate &date) {
    clearObjects();
    const QDate target=date.isValid()?date:QDate::currentDate();
    const QString line=text("====================== %1 ======================").arg(target.toString(text("yyyy-MM-dd")));
    auto cursor=textCursor();
    cursor.beginEditBlock();
    if(cursor.hasSelection())cursor.removeSelectedText();
    if(!cursor.block().text().trimmed().isEmpty()){
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        cursor.insertBlock();
    } else if(!cursor.block().text().isEmpty()){
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    if(!specialFrame()){
        QTextBlockFormat bf;bf.setHeadingLevel(0);bf.setTopMargin(0);bf.setBottomMargin(0);bf.setLineHeight(124,QTextBlockFormat::ProportionalHeight);
        cursor.setBlockFormat(bf);
        QTextCharFormat cf=typingFormat(cursor.charFormat());cf.setFontWeight(QFont::Normal);cf.setFontItalic(false);
        cursor.setCharFormat(cf);
    }
    cursor.insertText(line);
    cursor.insertBlock();
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
    emit separatorInserted();
}
void NoteEditor::insertTimestamp(const QDateTime &dt) {
    clearObjects();
    const QDateTime target=dt.isValid()?dt:QDateTime::currentDateTime();
    auto cursor=textCursor();
    cursor.beginEditBlock();
    cursor.insertText(target.toString(text("yyyy-MM-dd HH:mm:ss")));
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
}
void NoteEditor::insertSectionSeparator(const QString &title) {
    clearObjects();
    const QString clean=title.trimmed();
    auto cursor=textCursor();
    cursor.beginEditBlock();
    if(cursor.hasSelection())cursor.removeSelectedText();
    if(!cursor.block().text().trimmed().isEmpty()){
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
        cursor.insertBlock();
    } else if(!cursor.block().text().isEmpty()){
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    if(!specialFrame()){
        QTextBlockFormat bf;bf.setHeadingLevel(0);bf.setTopMargin(0);bf.setBottomMargin(0);bf.setLineHeight(124,QTextBlockFormat::ProportionalHeight);
        cursor.setBlockFormat(bf);
        QTextCharFormat cf=typingFormat(cursor.charFormat());cf.setFontWeight(QFont::Normal);cf.setFontItalic(false);
        cursor.setCharFormat(cf);
    }
    if(clean.isEmpty()){
        cursor.insertText(text("===== "));
        const int mid=cursor.position();
        cursor.insertText(text(" ====="));
        cursor.setPosition(mid);
    } else {
        cursor.insertText(text("===== %1 =====").arg(clean));
        cursor.insertBlock();
    }
    cursor.endEditBlock();
    setTextCursor(cursor);ensureCursorVisible();
    emit separatorInserted();
}
void NoteEditor::contextMenuEvent(QContextMenuEvent *event) {
    QMenu *menu=createStandardContextMenu();
    const auto frame=specialFrame();
    const bool inCode=frame&&frame->frameFormat().stringProperty(SpecialKind)==text("code");
    if(!inCode){
        menu->addSeparator();
        auto insertDate=menu->addAction(Theme::icon(text("calendar")),text("插入日期分隔线"));
        insertDate->setShortcut(QKeySequence(text("Ctrl+Shift+D")));
        connect(insertDate,&QAction::triggered,this,[this]{insertDateSeparator();});
        auto timeSub=menu->addMenu(Theme::icon(text("calendar")),text("插入时间 / 小节"));
        timeSub->addAction(text("插入当前时间 (yyyy-MM-dd HH:mm:ss)"),this,[this]{insertTimestamp();});
        timeSub->addAction(text("插入小节分隔线 (===== 标题 =====)"),this,[this]{insertSectionSeparator();});
        menu->addSeparator();
        auto listSub=menu->addMenu(Theme::icon(text("list-bullet")),text("项目符号与编号"));
        for(const auto &item:QList<QPair<QString,NoteListStyle>>{
            {text("●  实心圆点"),NoteListStyle::Disc},{text("○  空心圆圈"),NoteListStyle::Circle},{text("■  实心方块"),NoteListStyle::Square},
            {text("1. 2. 3.  阿拉伯数字"),NoteListStyle::Decimal},{text("a. b. c.  小写字母"),NoteListStyle::LowerAlpha},{text("A. B. C.  大写字母"),NoteListStyle::UpperAlpha},
            {text("i. ii. iii.  小写罗马"),NoteListStyle::LowerRoman},{text("I. II. III.  大写罗马"),NoteListStyle::UpperRoman},{text("☑  待办复选列表"),NoteListStyle::Checklist}}){
            auto act=listSub->addAction(item.first,this,[this,st=item.second]{applyListStyle(st,true);});
            act->setCheckable(true);act->setChecked(currentListStyle()==item.second);
        }
        listSub->addSeparator();
        listSub->addAction(Theme::icon(text("plus")),text("直接新增 3 条圆点列表"),this,[this]{insertListItems(NoteListStyle::Disc,3);});
        listSub->addAction(Theme::icon(text("plus")),text("直接新增 3 条数字列表 (1. 2. 3.)"),this,[this]{insertListItems(NoteListStyle::Decimal,3);});
        listSub->addAction(Theme::icon(text("plus")),text("直接新增 3 条待办清单"),this,[this]{insertListItems(NoteListStyle::Checklist,3);});
        if(textCursor().block().textList()){
            listSub->addSeparator();
            if(textCursor().block().blockFormat().marker()!=QTextBlockFormat::MarkerType::NoMarker)
                listSub->addAction(text("切换待办完成状态"),this,&NoteEditor::toggleChecklistAtCursor);
            listSub->addAction(Theme::icon(text("indent-more")),text("增加列表缩进 (Tab)"),this,[this]{indentList(1);});
            listSub->addAction(Theme::icon(text("indent-less")),text("减少列表缩进 (Shift+Tab)"),this,[this]{indentList(-1);});
            listSub->addAction(Theme::icon(text("关闭")),text("取消列表"),this,[this]{applyListStyle(NoteListStyle::None,false);});
        }
    }
    if(activeTable()){
        menu->addSeparator();menu->addAction(text("选中整行"),this,&NoteEditor::selectRows);menu->addAction(text("选中整列"),this,&NoteEditor::selectColumns);menu->addAction(text("全选表格"),this,&NoteEditor::selectTable);
        menu->addAction(text("选区居中"),this,[this]{alignCells(Qt::AlignHCenter);});
    }menu->exec(event->globalPos());delete menu;
}
