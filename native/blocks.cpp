#include "editor.h"
#include "theme.h"
#include <cmath>
namespace {
QString t(const char *text){return QString::fromUtf8(text);}
QString cleanLanguage(QString language){language=language.trimmed();if(language==t("nodepad-plain"))return t("text");return QRegularExpression(t("^[A-Za-z0-9_+#.\\-]{0,40}$")).match(language).hasMatch()?language:t("text");}
QString label(const QString &kind){if(kind==t("REMARK"))return t("备注");if(kind==t("NOTE"))return t("提示");if(kind==t("TIP"))return t("建议");if(kind==t("IMPORTANT"))return t("重要");if(kind==t("CAUTION"))return t("危险");return t("警告");}
QFont headerFont(QTextDocument *document){auto font=document->defaultFont();font.setPointSizeF(9);font.setBold(true);font.setStyleStrategy(QFont::PreferAntialias);return font;}
QColor lightTint(const QString &kind){
    if(kind==t("REMARK"))return QColor(t("#f0f3f5"));
    if(kind==t("NOTE"))return QColor(t("#edf4fa"));
    if(kind==t("TIP"))return QColor(t("#edf5ef"));
    if(kind==t("IMPORTANT"))return QColor(t("#f3eff8"));
    if(kind==t("CAUTION"))return QColor(t("#fbeeee"));
    if(kind==t("code"))return QColor(t("#f3f5f4"));
    return QColor(t("#fcf6e9"));
}
QColor tint(const QString &kind){
    if(!Theme::isDark())return lightTint(kind);
    if(kind==t("REMARK"))return QColor(t("#161920"));
    if(kind==t("NOTE"))return QColor(t("#121a24"));
    if(kind==t("TIP"))return QColor(t("#111d18"));
    if(kind==t("IMPORTANT"))return QColor(t("#191524"));
    if(kind==t("CAUTION"))return QColor(t("#211417"));
    if(kind==t("code"))return QColor(t("#12151b"));
    return QColor(t("#201a12"));
}
QColor accent(const QString &kind){
    if(!Theme::isDark()){
        if(kind==t("REMARK"))return QColor(t("#72828e"));
        if(kind==t("NOTE"))return QColor(t("#527ea1"));
        if(kind==t("TIP"))return QColor(t("#58866a"));
        if(kind==t("IMPORTANT"))return QColor(t("#8a6aa4"));
        if(kind==t("CAUTION"))return QColor(t("#b36666"));
        if(kind==t("code"))return QColor(t("#7b8780"));
        return QColor(t("#aa8544"));
    }
    if(kind==t("REMARK"))return QColor(t("#8393a3"));
    if(kind==t("NOTE"))return QColor(t("#58a6ff"));
    if(kind==t("TIP"))return QColor(t("#46c285"));
    if(kind==t("IMPORTANT"))return QColor(t("#ae82fa"));
    if(kind==t("CAUTION"))return QColor(t("#f46862"));
    if(kind==t("code"))return QColor(t("#8b95a5"));
    return QColor(t("#dca338"));
}
QColor blockBorder(const QString &kind,bool isCode){
    if(!Theme::isDark())return isCode?QColor(t("#d5ded9")):accent(kind).lighter(158);
    if(isCode)return QColor(t("#242a35"));
    if(kind==t("REMARK"))return QColor(t("#272d38"));
    if(kind==t("NOTE"))return QColor(t("#20344a"));
    if(kind==t("TIP"))return QColor(t("#1e3a2c"));
    if(kind==t("IMPORTANT"))return QColor(t("#31254a"));
    if(kind==t("CAUTION"))return QColor(t("#452328"));
    return QColor(t("#3f311b"));
}
QList<QTextFrame*> frames(QTextFrame *parent){QList<QTextFrame*> result;for(auto child:parent->childFrames()){if(child->frameFormat().hasProperty(NoteEditor::SpecialKind))result.append(child);result.append(frames(child));}return result;}
}
QColor NoteEditor::paperBlockTint(const QString &kind){
    return lightTint(kind);
}
QColor NoteEditor::blockTextColor(const QString &kind){
    if(!Theme::isDark()){
        if(kind==t("REMARK"))return QColor(t("#53626d"));
        if(kind==t("NOTE"))return QColor(t("#345c7a"));
        if(kind==t("TIP"))return QColor(t("#34624b"));
        if(kind==t("IMPORTANT"))return QColor(t("#71528c"));
        if(kind==t("CAUTION"))return QColor(t("#994747"));
        if(kind==t("WARNING"))return QColor(t("#866020"));
        return QColor(t("#24292e"));
    }
    if(kind==t("REMARK"))return QColor(t("#bcc6d2"));
    if(kind==t("NOTE"))return QColor(t("#a6d1ff"));
    if(kind==t("TIP"))return QColor(t("#96e6be"));
    if(kind==t("IMPORTANT"))return QColor(t("#d6bfff"));
    if(kind==t("CAUTION"))return QColor(t("#ffaba5"));
    if(kind==t("WARNING"))return QColor(t("#f2cf83"));
    return QColor(t("#dce3ec"));
}
QString NoteEditor::detectCodeLanguage(const QString &code) {
    // Bound recognition work even when pasting a large log. Never execute pasted text.
    const auto sample=code.left(32768).trimmed();if(sample.isEmpty())return {};
    auto matches=[&](const char *pattern){return QRegularExpression(t(pattern),QRegularExpression::MultilineOption).match(sample).hasMatch();};
    if(matches(R"(^\s*(?:flowchart\s|graph\s|sequenceDiagram\b|classDiagram\b|stateDiagram(?:-v2)?\b|erDiagram\b|gantt\b|pie\b|mindmap\b|timeline\b|gitGraph\b))"))return t("mermaid");
    if(code.size()<=32768&&(sample.startsWith(u'{')||sample.startsWith(u'['))){QJsonParseError error;QJsonDocument::fromJson(code.toUtf8(),&error);if(error.error==QJsonParseError::NoError)return t("json");}
    if(matches(R"(^\s*(?i:select|insert\s+into|update|delete\s+from|create\s+(?:table|view|index)|alter\s+table|with\s+\w+\s+as\s*\()\b)"))return t("sql");
    if(matches(R"(^\s*(?:#include\s*[<"]|using\s+namespace\s+std|int\s+main\s*\()|\bstd::)"))return t("cpp");
    if(matches(R"(^\s*(?:package\s+[\w.]+;|import\s+java\.|public\s+(?:(?:final|abstract)\s+)?class\s+)|\bSystem\.out\.)"))return t("java");
    if(matches(R"(^\s*(?:async\s+def\s+|def\s+\w+\s*\(|from\s+[\w.]+\s+import\s|import\s+[\w.]+\s*$|#!.*python)|\bprint\s*\()"))return t("python");
    if(matches(R"(^\s*(?:export\s+)?(?:interface\s+\w+|type\s+\w+\s*=)|\b(?:const|let)\s+\w+\s*:\s*(?:string|number|boolean)\b)"))return t("typescript");
    if(matches(R"(\b(?:const|let|var)\s+\w+\s*=|\bfunction\s*[\w$]*\s*\(|=>|\bconsole\.log\s*\()"))return t("javascript");
    if(matches(R"(^\s*(?i:<!doctype\s+html|<html\b|<(?:div|span|body|head|p|script)\b))"))return t("html");
    if(matches(R"(^\s*<\?xml\b|<([A-Za-z_][\w:.-]*)\b[^>]*>.*</\1\s*>)"))return t("xml");
    if(matches(R"(^\s*(?:#!.*(?:bash|/sh)|(?:sudo|echo|cd|export|chmod|mkdir|docker|git|npm|pip)\s+))"))return t("bash");
    if(matches(R"(^\s*(?:Get|Set|New|Remove|Write|Import|Invoke)-[A-Za-z]+\b|^\s*\$\w+\s*=)"))return t("powershell");
    return {};
}
void NoteEditor::updateCodeLanguage(QTextFrame *frame) {
    if(!frame||!frame->frameFormat().boolProperty(AutoCodeLanguage))return;
    QString body;for(auto it=frame->begin();!it.atEnd();++it)if(it.currentBlock().isValid())body+=it.currentBlock().text()+u'\n';
    auto format=frame->frameFormat();const auto language=detectCodeLanguage(body);if(format.stringProperty(CodeLanguage)==language)return;
    format.setProperty(CodeLanguage,language);frame->setFrameFormat(format);for(auto it=frame->begin();!it.atEnd();++it)if(it.currentBlock().isValid())blockHighlighter->rehighlightBlock(it.currentBlock());viewport()->update();
}
QTextFrame *NoteEditor::specialFrame() const {
    for(auto frame=textCursor().currentFrame();frame&&frame!=document()->rootFrame();frame=frame->parentFrame())if(frame->frameFormat().hasProperty(SpecialKind))return frame;
    return nullptr;
}
QTextFrame *NoteEditor::createSpecialBlock(QTextCursor cursor,const QString &kind,const QString &language,const QString &body,bool markdownBody) {
    QTextFrameFormat format;format.setProperty(SpecialKind,kind);format.setProperty(CodeLanguage,cleanLanguage(language));format.setProperty(AutoCodeLanguage,kind==t("code")&&language.isEmpty());
    format.setBackground(Qt::transparent);format.setBorder(0);format.setBorderStyle(QTextFrameFormat::BorderStyle_None);
    format.setPadding(12);format.setTopMargin(std::ceil(QFontMetricsF(headerFont(document())).height())+12);format.setBottomMargin(10);
    auto frame=cursor.insertFrame(format);cursor=frame->firstCursorPosition();
    QTextCharFormat characters;characters.setFont(document()->defaultFont());if(kind==t("code"))characters.setFontFamilies({t("Consolas"),t("Microsoft YaHei UI")});cursor.setCharFormat(characters);
    if(markdownBody)cursor.insertMarkdown(body);else cursor.insertText(body);
    styleSpecialBlock(frame);setTextCursor(cursor);return frame;
}
void NoteEditor::insertCodeBlock(const QString &language) {
    auto cursor=textCursor();if(cursor.currentTable()||specialFrame()||cursor.selectedText().contains(QChar::ObjectReplacementCharacter)){emit problem(t("请在普通正文中选中文字或放置光标，再插入代码块；Ctrl+Enter 可离开当前块。"));return;}
    const auto body=cursor.selectedText().replace(QChar::ParagraphSeparator,u'\n');cursor.beginEditBlock();cursor.removeSelectedText();auto frame=createSpecialBlock(cursor,t("code"),language.isEmpty()?detectCodeLanguage(body):language,body,false);auto format=frame->frameFormat();format.setProperty(AutoCodeLanguage,language.isEmpty());frame->setFrameFormat(format);cursor.endEditBlock();clearObjects();setFocus();setTextCursor(frame->lastCursorPosition());ensureCursorVisible();
}
void NoteEditor::insertAlert(const QString &type) {
    const auto kind=type.toUpper();if(!QStringList{t("NOTE"),t("TIP"),t("IMPORTANT"),t("WARNING"),t("CAUTION"),t("REMARK")}.contains(kind))return;
    auto cursor=textCursor();if(cursor.currentTable()||specialFrame()||cursor.selectedText().contains(QChar::ObjectReplacementCharacter)){emit problem(t("请先在普通正文中放置光标或选中文字；Ctrl+Enter 可离开当前块。"));return;}
    const auto body=cursor.selectedText().replace(QChar::ParagraphSeparator,u'\n');cursor.beginEditBlock();cursor.removeSelectedText();auto frame=createSpecialBlock(cursor,kind,{},body,false);cursor.endEditBlock();clearObjects();setFocus();setTextCursor(frame->lastCursorPosition());ensureCursorVisible();
}
void NoteEditor::styleSpecialBlock(QTextFrame *frame) {
    if(!frame||!frame->frameFormat().hasProperty(SpecialKind))return;
    const bool code=frame->frameFormat().stringProperty(SpecialKind)==t("code");
    const qreal lineHeight=code?132:128;
    for(auto it=frame->begin();!it.atEnd();++it){const auto block=it.currentBlock();if(!block.isValid())continue;QTextCursor cursor(block);auto format=block.blockFormat();if(format.topMargin()!=0||format.bottomMargin()!=0||format.lineHeightType()!=QTextBlockFormat::ProportionalHeight||format.lineHeight()!=lineHeight){format.setTopMargin(0);format.setBottomMargin(0);format.setLineHeight(lineHeight,QTextBlockFormat::ProportionalHeight);cursor.setBlockFormat(format);}if(code){QTextCharFormat chars;chars.setFontFamilies({t("Consolas"),t("Microsoft YaHei UI")});cursor.select(QTextCursor::BlockUnderCursor);cursor.mergeCharFormat(chars);}}
}
void NoteEditor::styleSpecialBlocks() {
    for(auto frame:frames(document()->rootFrame()))styleSpecialBlock(frame);
}
void NoteEditor::leaveSpecialBlock() {
    auto frame=specialFrame();if(!frame)return;auto cursor=frame->lastCursorPosition();cursor.setPosition(frame->lastPosition()+1);setTextCursor(cursor);setCurrentCharFormat(QTextCharFormat());setFocus();
}
void NoteEditor::paintSpecialBlockBackgrounds(QPainter &painter) {
    const auto allFrames=frames(document()->rootFrame());
    if(allFrames.isEmpty())return;
    bool invertible=false;
    const QTransform dev=painter.deviceTransform(),inv=dev.inverted(&invertible);
    const bool pixelGrid=invertible&&std::abs(dev.m12())<0.0001&&std::abs(dev.m21())<0.0001&&dev.m11()>0&&dev.m22()>0;
    const bool dark=Theme::isDark();
    for(auto frame:allFrames) {
        const auto rawRect=document()->documentLayout()->frameBoundingRect(frame).translated(documentOffset());
        if(!rawRect.intersects(viewport()->rect()))continue;
        const auto format=frame->frameFormat();
        const QRectF rectangle(rawRect.left(),rawRect.top(),rawRect.width(),qMax(20.0,rawRect.height()-format.bottomMargin()));
        const auto kind=format.stringProperty(SpecialKind);
        const bool isCode=kind==t("code");
        const QColor fill=tint(kind);
        const QColor headerFill=isCode?(dark?QColor(t("#181c24")):QColor(t("#eaeeec"))):fill;
        if(pixelGrid){
            const QRectF phys=dev.mapRect(rectangle);
            const qreal left=std::round(phys.left()),top=std::round(phys.top());
            const qreal right=std::max(left+4.0,std::round(phys.right())),bottom=std::max(top+4.0,std::round(phys.bottom()));
            const qreal headerBottom=std::min(bottom-1.0,std::round(dev.map(QPointF(rectangle.left(),rectangle.top()+format.topMargin()+2)).y()));
            painter.save();painter.setRenderHint(QPainter::Antialiasing,false);
            painter.fillRect(inv.mapRect(QRectF(left,top,right-left,bottom-top)),fill);
            if(isCode)painter.fillRect(inv.mapRect(QRectF(left,top,right-left,std::max(1.0,headerBottom-top))),headerFill);
            painter.restore();
        } else {
            painter.fillRect(rectangle,fill);
            if(isCode)painter.fillRect(QRectF(rectangle.left(),rectangle.top(),rectangle.width(),format.topMargin()+4),headerFill);
        }
    }
}
void NoteEditor::paintSpecialBlocks(QPainter &painter) {
    const auto allFrames=frames(document()->rootFrame());
    if(allFrames.isEmpty())return;
    bool invertible=false;
    const QTransform dev=painter.deviceTransform(),inv=dev.inverted(&invertible);
    const bool pixelGrid=invertible&&std::abs(dev.m12())<0.0001&&std::abs(dev.m21())<0.0001&&dev.m11()>0&&dev.m22()>0;
    const bool dark=Theme::isDark();
    for(auto frame:allFrames) {
        const auto rawRect=document()->documentLayout()->frameBoundingRect(frame).translated(documentOffset());if(!rawRect.intersects(viewport()->rect()))continue;
        const auto format=frame->frameFormat();
        const QRectF rectangle(rawRect.left(),rawRect.top(),rawRect.width(),qMax(20.0,rawRect.height()-format.bottomMargin()));
        const auto kind=format.stringProperty(SpecialKind);const auto language=format.stringProperty(CodeLanguage);
        const bool isCode=kind==t("code");
        const QColor accentColor=accent(kind),borderColor=blockBorder(kind,isCode);
        painter.save();
        if(pixelGrid){
            const QRectF phys=dev.mapRect(rectangle);
            const qreal left=std::round(phys.left()),top=std::round(phys.top());
            const qreal right=std::max(left+4.0,std::round(phys.right())),bottom=std::max(top+4.0,std::round(phys.bottom()));
            const qreal headerBottom=std::min(bottom-1.0,std::round(dev.map(QPointF(rectangle.left(),rectangle.top()+format.topMargin()+2)).y()));
            painter.save();painter.setRenderHint(QPainter::Antialiasing,false);
            if(isCode){
                painter.setPen(QPen(dark?QColor(t("#232935")):QColor(t("#dce3df")),0));
                painter.drawLine(inv.map(QPointF(left+1.0,headerBottom+0.5)),inv.map(QPointF(right-1.0,headerBottom+0.5)));
            } else {
                const qreal barW=std::max(3.0,std::round(3.0*dev.m11()));
                painter.fillRect(inv.mapRect(QRectF(left,top,barW,bottom-top)),accentColor);
            }
            painter.setPen(QPen(borderColor,0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(inv.mapRect(QRectF(left+0.5,top+0.5,right-left-1.0,bottom-top-1.0)));
            painter.restore();
        } else {
            painter.setPen(QPen(borderColor,1));painter.setBrush(Qt::NoBrush);
            painter.drawRect(rectangle);
        }
        const auto font=headerFont(document());painter.setFont(font);
        painter.setPen(isCode?(dark?QColor(t("#8d98a8")):QColor(t("#53635b"))):accentColor);
        painter.setRenderHint(QPainter::TextAntialiasing,true);
        const qreal textLeft=rectangle.left()+(isCode?12:14);
        painter.drawText(QRectF(textLeft,rectangle.top(),rectangle.width()-24,format.topMargin()+2),Qt::AlignLeft|Qt::AlignVCenter,isCode?(language.isEmpty()?t("代码 · 自动识别"):language):label(kind));
        painter.restore();
    }
}
QString NoteEditor::prepareSpecialBlocks(const QString &content,QVector<SpecialBlock> &blocks) {
    const auto lines=content.split(u'\n');QStringList output;const QRegularExpression opening(t("^ {0,3}(`{3,}|~{3,})([^`~]*)$"));const QRegularExpression closingFence(t("^ {0,3}(`{3,}|~{3,})\\s*$"));const QRegularExpression alert(t("^ {0,3}>\\s*\\[!(NOTE|TIP|IMPORTANT|WARNING|CAUTION|REMARK)\\]\\s*$"),QRegularExpression::CaseInsensitiveOption);const QRegularExpression quoted(t("^ {0,3}> ?(.*)$"));
    for(int i=0;i<lines.size();++i) {
        const auto fence=opening.match(lines[i]);if(fence.hasMatch()) {
            const auto run=fence.captured(1);const auto language=fence.captured(2).trimmed();int end=i+1;
            while(end<lines.size()){const auto closeMatch=closingFence.match(lines[end]);if(closeMatch.hasMatch()){const auto closing=closeMatch.captured(1);if(closing.size()>=run.size()&&closing[0]==run[0])break;}++end;}
            if(language==t("nodepad-plain")){for(int j=i;j<qMin(end+1,int(lines.size()));++j)output.append(lines[j]);i=end;continue;}
            const auto token=t("NODEPADBLOCK")+QUuid::createUuid().toString(QUuid::Id128);blocks.append({token,t("code"),cleanLanguage(language),lines.mid(i+1,end-i-1).join(u'\n')});output.append(u'\n'+token+u'\n');i=end;continue;
        }
        const auto match=alert.match(lines[i]);if(match.hasMatch()) {
            QStringList body;int end=i+1;while(end<lines.size()){auto line=quoted.match(lines[end]);if(!line.hasMatch())break;body.append(line.captured(1));++end;}
            const auto token=t("NODEPADBLOCK")+QUuid::createUuid().toString(QUuid::Id128);blocks.append({token,match.captured(1).toUpper(),{},body.join(u'\n')});output.append(u'\n'+token+u'\n');i=end-1;continue;
        }
        output.append(lines[i]);
    }
    return output.join(u'\n');
}
void NoteEditor::restoreSpecialBlocks(const QVector<SpecialBlock> &blocks) {
    if(blocks.isEmpty())return;
    setUndoRedoEnabled(false);
    for(const auto &block:blocks){auto cursor=document()->find(block.token);if(cursor.isNull())continue;cursor.removeSelectedText();createSpecialBlock(cursor,block.kind,block.language,block.body,block.kind!=t("code"));}
    blockHighlighter->rehighlight();setUndoRedoEnabled(true);document()->setModified(false);moveCursor(QTextCursor::Start);
}
