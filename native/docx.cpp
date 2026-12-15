#include "docx.h"
#include <algorithm>
#include "editor.h"
#include "storage.h"
#include "theme.h"
#include <cmath>
#include <array>

namespace {
QString s(const char *value) { return QString::fromUtf8(value); }
constexpr int pageWidth = 9360; // A4, 22.5 mm margins, twips
QString n(qreal value) { return QString::number(qRound64(value)); }
QString escaped(QString value) {
    // XML 1.0 cannot contain low control characters.
    for (qsizetype i=value.size(); i-->0;) {
        const ushort c=value[i].unicode();
        if ((c<32 && c!=9 && c!=10 && c!=13) || c==0xfffe || c==0xffff) value.remove(i,1);
    }
    return value.toHtmlEscaped();
}
QString tag(const char *name, const QString &value) {
    return s("<w:")+s(name)+s(" w:val=\"")+escaped(value)+s("\"/>");
}
QString alignment(Qt::Alignment a) {
    return a.testFlag(Qt::AlignHCenter)?s("center"):a.testFlag(Qt::AlignRight)?s("right"):a.testFlag(Qt::AlignJustify)?s("both"):s("left");
}

// ZIP STORE: no external zip/runtime dependency. Images already use PNG compression.
class Zip {
    struct Entry { QByteArray name; quint32 crc, size, offset; };
    QSaveFile file;
    QList<Entry> entries;
    bool ok=true;
    void bytes(const QByteArray &data) { if(file.write(data)!=data.size())ok=false; }
    void word(quint16 value) { char b[2]={char(value),char(value>>8)}; bytes(QByteArray(b,2)); }
    void dword(quint32 value) { word(quint16(value));word(quint16(value>>16)); }
public:
    explicit Zip(const QString &path):file(path) { ok=file.open(QIODevice::WriteOnly); }
    void add(const QByteArray &name,const QByteArray &data) {
        if(!ok)return;
        if (quint64(file.pos())+quint64(data.size())+name.size()+30 >= 0xffffffffULL || entries.size()>=65535) { ok=false;return; }
        static const auto table=[] { std::array<quint32,256> t{};for(quint32 i=0;i<256;++i){quint32 c=i;for(int bit=0;bit<8;++bit)c=(c>>1)^(0xedb88320U & (0U-(c&1U)));t[i]=c;}return t; }();
        quint32 crc=0xffffffffU;for(unsigned char c:data)crc=table[(crc^c)&255]^(crc>>8);crc^=0xffffffffU;
        Entry e{name,crc,quint32(data.size()),quint32(file.pos())};entries.append(e);
        dword(0x04034b50);word(20);word(0x800);word(0);word(0);word(33);dword(crc);dword(e.size);dword(e.size);word(quint16(name.size()));word(0);bytes(name);bytes(data);
    }
    bool finish(QString *error) {
        const auto offset=quint32(file.pos());
        for(const auto &e:entries) {
            dword(0x02014b50);word(20);word(20);word(0x800);word(0);word(0);word(33);dword(e.crc);dword(e.size);dword(e.size);word(quint16(e.name.size()));word(0);word(0);word(0);word(0);dword(0);dword(e.offset);bytes(e.name);
        }
        const auto length=quint32(file.pos())-offset;
        dword(0x06054b50);word(0);word(0);word(quint16(entries.size()));word(quint16(entries.size()));dword(length);dword(offset);word(0);
        if(!ok || !file.commit()) { if(error)*error=s("Word 导出写入失败：")+file.errorString();return false; }return true;
    }
};

class Writer {
public:
    QTextDocument *doc;
    Zip &zip;
    QString error;
    QString rels=s("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    QString numbering;
    QHash<QTextList*,int> lists;
    QHash<QString,QString> imageIds;
    int id=0, pictureId=0;
    Writer(QTextDocument *document,Zip &archive):doc(document),zip(archive) {}
    QString relation(const QString &type,const QString &target,bool external=false) {
        const auto rid=s("rId")+QString::number(++id);
        rels+=s("<Relationship Id=\"")+rid+s("\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/")+type+s("\" Target=\"")+escaped(target)+s("\"")+(external?s(" TargetMode=\"External\""):QString())+s("/>");return rid;
    }
    QString image(const QTextImageFormat &format,int available) {
        const QString name=format.name();
        auto resource=doc->resource(QTextDocument::ImageResource,QUrl(name));
        QImage image=qvariant_cast<QImage>(resource);
        if(image.isNull() && resource.canConvert<QPixmap>())image=qvariant_cast<QPixmap>(resource).toImage();
        if(image.isNull()) { error=s("图片无法读取，已取消导出：")+name;return {}; }
        QString rid=imageIds.value(name);
        if(rid.isEmpty()) {
            QByteArray data;
            if(doc->baseUrl().isLocalFile()) {
                const QUrl resolved=doc->baseUrl().resolved(QUrl(name));
                if(resolved.isLocalFile()) {
                    const QString filePath=resolved.toLocalFile();
                    if(Storage::writablePath(filePath)&&QFileInfo(filePath).isFile()&&QFileInfo(filePath).size()<=20*1024*1024) {
                        const QByteArray raw=Storage::read(filePath);
                        if(raw.startsWith("\x89PNG\r\n\x1a\n"))data=raw;
                    }
                }
            }
            if(data.isEmpty()) {
                QBuffer buffer(&data);buffer.open(QIODevice::WriteOnly);
                if(!image.save(&buffer,"PNG")){error=s("图片编码失败：")+name;return {};}
            }
            const auto path=s("media/image")+QString::number(imageIds.size()+1)+s(".png");
            zip.add((s("word/")+path).toUtf8(),data);rid=relation(s("image"),path);imageIds.insert(name,rid);
        }
        qreal width=format.width()>0?format.width():image.width()/qMax(1.0,image.devicePixelRatio());
        qreal height=format.height()>0?format.height():width*image.height()/qMax(1,image.width());
        const qreal scale=qMin(1.0,qMin(qMax(60,available)/(width*15),13920.0/(height*15)));
        const auto cx=n(qMax(1.0,width*scale*9525)),cy=n(qMax(1.0,height*scale*9525));
        ++pictureId;
        return s("<w:r><w:drawing><wp:inline distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\"><wp:extent cx=\"")+cx+s("\" cy=\"")+cy+s("\"/><wp:docPr id=\"")+QString::number(pictureId)+s("\" name=\"Image ")+QString::number(pictureId)+s("\"/><wp:cNvGraphicFramePr><a:graphicFrameLocks noChangeAspect=\"1\"/></wp:cNvGraphicFramePr><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><pic:pic><pic:nvPicPr><pic:cNvPr id=\"0\" name=\"Image\"/><pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip r:embed=\"")+rid+s("\"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"")+cx+s("\" cy=\"")+cy+s("\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>");
    }
    int listId(QTextList *list) {
        if(lists.contains(list))return lists.value(list);
        const int value=lists.size()+1;lists.insert(list,value);
        const auto style=list->format().style();
        QString fmt=s("bullet"),pattern=s("•");
        if(style==QTextListFormat::ListCircle)pattern=s("○");
        else if(style==QTextListFormat::ListSquare)pattern=s("▪");
        else if(style<=QTextListFormat::ListDecimal) {
            fmt=style==QTextListFormat::ListLowerAlpha?s("lowerLetter"):style==QTextListFormat::ListUpperAlpha?s("upperLetter"):style==QTextListFormat::ListLowerRoman?s("lowerRoman"):style==QTextListFormat::ListUpperRoman?s("upperRoman"):s("decimal");pattern=s("%1.");
        }
        numbering+=s("<w:abstractNum w:abstractNumId=\"")+QString::number(value)+s("\"><w:multiLevelType w:val=\"singleLevel\"/><w:lvl w:ilvl=\"0\">")+tag("start",QString::number(list->format().start()))+tag("numFmt",fmt)+tag("lvlText",pattern)+s("<w:lvlJc w:val=\"left\"/></w:lvl></w:abstractNum>");
        return value;
    }
    QString renderRun(const QTextCharFormat &cf,const QString &slice) {
        QString r=s("<w:r><w:rPr>");
        const QFont font=cf.font().resolve(doc->defaultFont());
        const auto family=font.family();r+=s("<w:rFonts w:ascii=\"")+escaped(family)+s("\" w:hAnsi=\"")+escaped(family)+s("\" w:eastAsia=\"")+escaped(family)+s("\"/>");
        if(font.weight()>=QFont::Bold)r+=s("<w:b/>");
        if(font.italic())r+=s("<w:i/>");
        if(font.strikeOut())r+=s("<w:strike/>");
        const auto pt=font.pointSizeF()>0?font.pointSizeF():font.pixelSize()>0?font.pixelSize()*0.75:11;
        if(cf.foreground().style()!=Qt::NoBrush)r+=tag("color",cf.foreground().color().name().mid(1));
        r+=tag("sz",n(pt*2))+tag("szCs",n(pt*2));
        if(font.underline())r+=tag("u",s("single"));
        if(cf.background().style()!=Qt::NoBrush)r+=s("<w:shd w:fill=\"")+cf.background().color().name().mid(1)+s("\"/>");
        r+=s("</w:rPr>");
        QString chunk;auto flush=[&]{if(!chunk.isEmpty()){r+=s("<w:t xml:space=\"preserve\">")+escaped(chunk)+s("</w:t>");chunk.clear();}};
        for(auto c:slice){if(c==u'\t'){flush();r+=s("<w:tab/>");}else if(c==QChar::LineSeparator||c==u'\n'){flush();r+=s("<w:br/>");}else chunk+=c;}flush();r+=s("</w:r>");
        if(cf.isAnchor()&&!cf.anchorHref().isEmpty())r=s("<w:hyperlink r:id=\"")+relation(s("hyperlink"),cf.anchorHref(),true)+s("\">")+r+s("</w:hyperlink>");
        return r;
    }
    QString paragraph(const QTextBlock &block,int available) {
        const auto bf=block.blockFormat();
        const auto marker=bf.marker();
        const bool isChecklist=(block.textList()!=nullptr&&marker!=QTextBlockFormat::MarkerType::NoMarker);
        QString p=s("<w:p><w:pPr>");
        if(auto list=block.textList();list&&!isChecklist)p+=s("<w:numPr><w:ilvl w:val=\"0\"/>")+tag("numId",QString::number(listId(list)))+s("</w:numPr>");
        const auto special=QTextCursor(block).currentFrame()->frameFormat();
        if(special.hasProperty(NoteEditor::SpecialKind))p+=s("<w:shd w:fill=\"")+NoteEditor::paperBlockTint(special.stringProperty(NoteEditor::SpecialKind)).name().mid(1)+s("\"/>");
        p+=s("<w:spacing w:before=\"")+n(qMax(0.0,bf.topMargin())*15)+s("\" w:after=\"")+n(qMax(0.0,bf.bottomMargin())*15)+s("\" w:line=\"240\" w:lineRule=\"auto\"/>");
        if(auto list=block.textList())p+=s("<w:ind w:left=\"")+QString::number(qMax(1,list->format().indent())*360)+s("\" w:hanging=\"240\"/>");
        p+=tag("jc",alignment(bf.alignment()));
        if(bf.headingLevel()>0)p+=tag("outlineLvl",QString::number(qMin(8,bf.headingLevel()-1)));
        p+=s("</w:pPr>");
        if(isChecklist){
            QTextCharFormat boxFmt=block.charFormat();
            p+=renderRun(boxFmt,marker==QTextBlockFormat::MarkerType::Checked?s("☑ "):s("☐ "));
        }
        const auto layoutRanges=block.layout()?block.layout()->formats():QList<QTextLayout::FormatRange>();
        for(auto it=block.begin();!it.atEnd();++it) {
            const auto f=it.fragment();if(!f.isValid())continue;const auto baseCf=f.charFormat();
            if(baseCf.isImageFormat()){p+=image(baseCf.toImageFormat(),available);continue;}
            if(layoutRanges.isEmpty()){p+=renderRun(baseCf,f.text());continue;}
            const int relStart=f.position()-block.position(),relEnd=relStart+f.length();
            QVarLengthArray<int,16> cuts;cuts.append(relStart);cuts.append(relEnd);
            for(const auto &range:layoutRanges){
                const int rs=qMax(relStart,range.start),re=qMin(relEnd,range.start+range.length);
                if(rs<re){cuts.append(rs);cuts.append(re);}
            }
            std::sort(cuts.begin(),cuts.end());
            const int uniqueCount=int(std::unique(cuts.begin(),cuts.end())-cuts.begin());
            const QString fullText=f.text();
            for(int i=0;i+1<uniqueCount;++i){
                const int segStart=cuts[i],segEnd=cuts[i+1];
                QTextCharFormat merged=baseCf;
                for(const auto &range:layoutRanges)if(range.start<=segStart&&range.start+range.length>=segEnd)merged.merge(range.format);
                p+=renderRun(merged,fullText.mid(segStart-relStart,segEnd-segStart));
            }
        }
        return p+s("</w:p>");
    }
    QString table(QTextTable *table,int available) {
        const auto tf=table->format();const auto constraints=tf.columnWidthConstraints();QList<qreal> widths;
        qreal total=0;for(int c=0;c<table->columns();++c){qreal w=available/qreal(table->columns());if(c<constraints.size()) {const auto l=constraints[c];if(l.type()==QTextLength::FixedLength)w=l.rawValue()*15;else if(l.type()==QTextLength::PercentageLength)w=available*l.rawValue()/100;}widths.append(qMax(60.0,w));total+=widths.last();}
        qreal target=total;if(tf.width().type()==QTextLength::FixedLength)target=tf.width().rawValue()*15;else if(tf.width().type()==QTextLength::PercentageLength)target=available*tf.width().rawValue()/100;
        target=qBound(60.0,target,qreal(available));for(auto &w:widths)w=w*target/total;
        QString out=s("<w:tbl><w:tblPr><w:tblW w:w=\"")+n(target)+s("\" w:type=\"dxa\"/>")+tag("jc",alignment(tf.alignment()))+s("<w:tblBorders>");
        for(const char *edge:{"top","left","bottom","right","insideH","insideV"})out+=s("<w:")+s(edge)+s(" w:val=\"single\" w:sz=\"4\" w:color=\"ADB5BD\"/>");
        out+=s("</w:tblBorders><w:tblLayout w:type=\"fixed\"/></w:tblPr><w:tblGrid>");for(auto w:widths)out+=s("<w:gridCol w:w=\"")+n(w)+s("\"/>");out+=s("</w:tblGrid>");
        for(int row=0;row<table->rows();++row) {
            qreal height=0;for(int c=0;c<table->columns();++c)height=qMax(height,table->cellAt(row,c).format().doubleProperty(NoteEditor::RowHeight));
            out+=s("<w:tr><w:trPr>");if(height>0)out+=s("<w:trHeight w:val=\"")+n(height*15)+s("\" w:hRule=\"atLeast\"/>");if(row<tf.headerRowCount())out+=s("<w:tblHeader/>");out+=s("</w:trPr>");
            for(int c=0;c<table->columns();) {
                const auto cell=table->cellAt(row,c);const auto cf=cell.format().toTableCellFormat();const int span=cell.columnSpan();qreal w=0;for(int i=0;i<span;++i)w+=widths[c+i];
                out+=s("<w:tc><w:tcPr><w:tcW w:w=\"")+n(w)+s("\" w:type=\"dxa\"/>");if(span>1)out+=tag("gridSpan",QString::number(span));if(cell.rowSpan()>1)out+=tag("vMerge",cell.row()==row?s("restart"):s("continue"));
                const qreal padding=cf.hasProperty(NoteEditor::CellPadding)?cf.doubleProperty(NoteEditor::CellPadding):tf.cellPadding();
                if(cf.background().style()!=Qt::NoBrush)out+=s("<w:shd w:fill=\"")+cf.background().color().name().mid(1)+s("\"/>");
                out+=s("<w:tcMar>");for(const char *edge:{"top","left","bottom","right"})out+=s("<w:")+s(edge)+s(" w:w=\"")+n(padding*15)+s("\" w:type=\"dxa\"/>");out+=s("</w:tcMar>");
                out+=tag("vAlign",cf.verticalAlignment()==QTextCharFormat::AlignMiddle?s("center"):cf.verticalAlignment()==QTextCharFormat::AlignBottom?s("bottom"):s("top"));
                out+=s("</w:tcPr>");bool lastParagraph=false;
                if(cell.row()==row)for(auto it=cell.begin();!it.atEnd();++it){if(it.currentFrame()){out+=frame(it.currentFrame(),qMax(60,qRound(w-padding*30)));lastParagraph=false;}else if(it.currentBlock().isValid()){out+=paragraph(it.currentBlock(),qMax(60,qRound(w-padding*30)));lastParagraph=true;}}
                if(!lastParagraph)out+=s("<w:p/>");
                out+=s("</w:tc>");c+=span;
            }out+=s("</w:tr>");
        }return out+s("</w:tbl>");
    }
    QString frame(QTextFrame *frame,int available) {
        if(auto t=qobject_cast<QTextTable*>(frame))return table(t,available);
        QString result;const auto format=frame->frameFormat();if(format.hasProperty(NoteEditor::SpecialKind)){const auto kind=format.stringProperty(NoteEditor::SpecialKind);const QMap<QString,QString> labels{{s("REMARK"),s("备注")},{s("NOTE"),s("提示")},{s("TIP"),s("建议")},{s("IMPORTANT"),s("重要")},{s("WARNING"),s("警告")},{s("CAUTION"),s("危险")}};const auto label=kind==s("code")?s("代码 ")+format.stringProperty(NoteEditor::CodeLanguage):labels.value(kind,kind);const auto fillHex=NoteEditor::paperBlockTint(kind).name().mid(1);result+=s("<w:p><w:pPr><w:keepNext/><w:shd w:fill=\"")+fillHex+s("\"/></w:pPr><w:r><w:rPr><w:b/></w:rPr><w:t>")+escaped(label)+s("</w:t></w:r></w:p>");}
        for(auto it=frame->begin();!it.atEnd();++it){if(it.currentFrame())result+=this->frame(it.currentFrame(),available);else if(it.currentBlock().isValid())result+=paragraph(it.currentBlock(),available);}return result;
    }
};
}

bool WordExport::save(QTextDocument *document,const QString &path,QString *error) {
    if(!document || !Storage::writablePath(path)){if(error)*error=s("Word 文件只能导出到当前工作区内。");return false;}
    const bool restoreDark = Theme::currentMode() == Theme::Mode::Dark;
    const auto restoreHighlighters = qScopeGuard([&]{
        if (restoreDark) {
            for (auto highlighter : document->findChildren<QSyntaxHighlighter*>()) highlighter->rehighlight();
        }
    });
    Theme::PaperExportScope paperScope;
    // Rehighlight display-only syntax ranges in-place using paper-friendly light colors without cloning the document.
    for(auto highlighter:document->findChildren<QSyntaxHighlighter*>())highlighter->rehighlight();
    Zip zip(path);Writer writer(document,zip);
    const QString header=s("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>");
    QString content;
    content.reserve(qMin<qsizetype>(16*1024*1024,qMax<qsizetype>(4096,qsizetype(document->characterCount())*6)));
    content+=header+s("<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><w:body>");
    content+=writer.frame(document->rootFrame(),pageWidth);
    if(!writer.error.isEmpty()){if(error)*error=writer.error;return false;}
    content+=s("<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1273\" w:right=\"1273\" w:bottom=\"1273\" w:left=\"1273\" w:header=\"0\" w:footer=\"0\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
    zip.add("word/document.xml",content.toUtf8());
    if(!writer.lists.isEmpty()) {
        writer.relation(s("numbering"),s("numbering.xml"));
        QString nums=header+s("<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">")+writer.numbering;
        for(int i=1;i<=writer.lists.size();++i)nums+=s("<w:num w:numId=\"")+QString::number(i)+s("\">")+tag("abstractNumId",QString::number(i))+s("</w:num>");
        zip.add("word/numbering.xml",(nums+s("</w:numbering>")).toUtf8());
    }
    zip.add("word/_rels/document.xml.rels",(header+writer.rels+s("</Relationships>")).toUtf8());
    zip.add("_rels/.rels",(header+s("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/></Relationships>")).toUtf8());
    QString types=header+s("<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Default Extension=\"png\" ContentType=\"image/png\"/><Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>");
    if(!writer.lists.isEmpty())types+=s("<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>");
    zip.add("[Content_Types].xml",(types+s("</Types>")).toUtf8());
    return zip.finish(error);
}
