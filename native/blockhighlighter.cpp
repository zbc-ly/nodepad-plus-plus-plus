#include "blockhighlighter.h"
#include "editor.h"
#include "theme.h"
namespace {
QString s(const char *value){return QString::fromUtf8(value);}
QTextFrame *special(const QTextBlock &block){if(!block.isValid())return nullptr;for(auto frame=QTextCursor(block).currentFrame();frame;frame=frame->parentFrame())if(frame->frameFormat().hasProperty(NoteEditor::SpecialKind))return frame;return nullptr;}
QSet<QString> words(const char *value){const auto list=s(value).split(u' ',Qt::SkipEmptyParts);return QSet<QString>(list.begin(),list.end());}
const QHash<QString,QSet<QString>> &keywords(){
    static const QSet<QString> c=words("alignas auto bool break case catch char class const constexpr continue default delete do double else enum explicit extern false final float for friend if inline int interface long namespace new nullptr operator override private protected public return short signed sizeof static struct switch template this throw true try typedef typename union unsigned using virtual void volatile while");
    static const QSet<QString> js=words("async await break case catch class const continue debugger default delete do else export extends false finally for from function if import in instanceof let new null of return static super switch this throw true try typeof undefined var void while yield interface type implements private public readonly enum as");
    static const auto python=words("and as assert async await break class continue def del elif else except False finally for from global if import in is lambda None nonlocal not or pass raise return True try while with yield");
    static const auto shell=words("if then else elif fi for while do done in case esac function export local return exit true false");
    static const QHash<QString,QSet<QString>> result{
        {s("cpp"),c},{s("c"),c},{s("c++"),c},{s("csharp"),c},{s("c#"),c},
        {s("java"),c+words("abstract assert boolean byte extends finally implements import instanceof null package super synchronized throws transient var")},
        {s("javascript"),js},{s("js"),js},{s("typescript"),js},{s("ts"),js},
        {s("python"),python},{s("py"),python},
        {s("sql"),words("select from where and or not null as join left right inner outer full cross on group by order asc desc having limit offset union all distinct insert into values update set delete create alter drop table view index primary key foreign references default case when then else end with recursive over partition exists between like in is true false begin commit rollback grant count sum max min avg")},
        {s("mermaid"),words("flowchart graph TB TD BT LR RL subgraph end direction classDef class style linkStyle click sequenceDiagram participant actor as activate deactivate alt else opt loop par and rect note over left right of classDiagram stateDiagram erDiagram gantt pie mindmap timeline gitGraph")},
        {s("json"),words("true false null")},{s("bash"),shell},{s("sh"),shell},
        {s("powershell"),words("if else elseif foreach for while do until switch function param return break continue try catch finally throw in begin process end")}
    };return result;
}
}
void BlockHighlighter::highlightBlock(const QString &text){
    setCurrentBlockState(-1);
    const auto blk=currentBlock();
    auto frame=special(blk);
    if((!frame||frame->frameFormat().stringProperty(NoteEditor::SpecialKind)!=s("code"))
       &&blk.textList()&&blk.blockFormat().marker()==QTextBlockFormat::MarkerType::Checked){
        QTextCharFormat doneFmt;
        doneFmt.setForeground(Theme::isDark()?QColor(s("#6d7788")):QColor(s("#7b8982")));
        doneFmt.setFontStrikeOut(true);
        setFormat(0,text.size(),doneFmt);
        return;
    }
    if(!frame)return;
    const auto frameFormat=frame->frameFormat();const auto kind=frameFormat.stringProperty(NoteEditor::SpecialKind);
    if(kind!=s("code")){setFormat(0,text.size(),NoteEditor::blockTextColor(kind));return;}
    const auto language=frameFormat.stringProperty(NoteEditor::CodeLanguage).toLower();
    const bool dark=Theme::isDark();
    const QColor base     = dark ? QColor(s("#dce3ec")) : QColor(s("#24292e"));
    const QColor keyword  = dark ? QColor(s("#d48bf0")) : QColor(s("#9b2393"));
    const QColor string   = dark ? QColor(s("#e6a96b")) : QColor(s("#986018"));
    const QColor comment  = dark ? QColor(s("#6e8b7b")) : QColor(s("#60834b"));
    const QColor number   = dark ? QColor(s("#6cb6ff")) : QColor(s("#176eb1"));
    const QColor function = dark ? QColor(s("#b695f8")) : QColor(s("#7352a0"));
    const QColor property = dark ? QColor(s("#79c0ff")) : QColor(s("#275d86"));
    setFormat(0,text.size(),base);
    const bool xml=language==s("xml")||language==s("html");
    const bool hashComment=language==s("python")||language==s("py")||language==s("bash")||language==s("sh")||language==s("powershell");
    const bool sql=language==s("sql");const bool js=language==s("javascript")||language==s("js")||language==s("typescript")||language==s("ts");
    const bool cComment=js||sql||language==s("cpp")||language==s("c++")||language==s("c")||language==s("java")||language==s("csharp")||language==s("c#");
    if(!xml&&!keywords().contains(language))return;
    const auto languageKeywords=keywords().value(language);
    int state=special(currentBlock().previous())==frame?qMax(0,previousBlockState()):0;
    int i=0;
    while(i<text.size()){
        const int start=i;
        if(state){
            const auto endToken=state==1?s("*/"):state==2?QString(3,u'\''):state==3?QString(3,u'"'):state==4?s("`"):s("-->");
            const auto end=text.indexOf(endToken,i);if(end<0){setFormat(i,text.size()-i,(state==1||state==5)?comment:string);setCurrentBlockState(state);return;}
            i=end+endToken.size();setFormat(start,i-start,(state==1||state==5)?comment:string);state=0;continue;
        }
        if(xml&&text.mid(i,4)==s("<!--")){state=5;i+=4;const int end=text.indexOf(s("-->"),i);if(end<0){setFormat(start,text.size()-start,comment);setCurrentBlockState(state);return;}i=end+3;setFormat(start,i-start,comment);state=0;continue;}
        if(cComment&&text.mid(i,2)==s("/*")){state=1;i+=2;const int end=text.indexOf(s("*/"),i);if(end<0){setFormat(start,text.size()-start,comment);setCurrentBlockState(state);return;}i=end+2;setFormat(start,i-start,comment);state=0;continue;}
        if((language==s("mermaid")&&text.mid(i,2)==s("%%"))||(hashComment&&text[i]==u'#')||(sql&&text.mid(i,2)==s("--"))||(cComment&&!sql&&text.mid(i,2)==s("//"))){setFormat(i,text.size()-i,comment);break;}
        if(text[i]==u'\''||text[i]==u'"'||(js&&text[i]==u'`')){
            const auto quote=text[i];const bool triple=(language==s("python")||language==s("py"))&&text.mid(i,3)==QString(3,quote);
            const auto endToken=QString(triple?3:1,quote);i+=endToken.size();bool closed=false;
            while(i<text.size()){
                if(text[i]==u'\\'){i=qMin(i+2,int(text.size()));continue;}
                if(text.mid(i,endToken.size())==endToken){i+=endToken.size();if(sql&&!triple&&i<text.size()&&text[i]==quote){++i;continue;}closed=true;break;}++i;
            }
            setFormat(start,i-start,string);if(!closed&&(triple||quote==u'`')){setCurrentBlockState(triple?(quote==u'\''?2:3):4);return;}continue;
        }
        if(text[i].isDigit()&&(i==0||!text[i-1].isLetterOrNumber())){++i;while(i<text.size()&&(text[i].isLetterOrNumber()||text[i]==u'.'||text[i]==u'_'))++i;setFormat(start,i-start,number);continue;}
        if(xml&&text[i]==u'<'){
            ++i;if(i<text.size()&&(text[i]==u'/'||text[i]==u'?'||text[i]==u'!'))++i;while(i<text.size()&&(text[i].isLetterOrNumber()||s("_:-").contains(text[i])))++i;setFormat(start,i-start,keyword);continue;
        }
        if(text[i].isLetter()||text[i]==u'_'||text[i]==u'$'){
            ++i;while(i<text.size()&&(text[i].isLetterOrNumber()||text[i]==u'_'||text[i]==u'$'))++i;
            const auto word=text.mid(start,i-start);int next=i;while(next<text.size()&&text[next].isSpace())++next;
            if(languageKeywords.contains(sql?word.toLower():word))setFormat(start,i-start,keyword);
            else if(next<text.size()&&text[next]==u'(')setFormat(start,i-start,function);
            else if((next<text.size()&&(text[next]==u':'||(xml&&text[next]==u'=')))||word[0].isUpper())setFormat(start,i-start,property);
            continue;
        }
        ++i;
    }
    setCurrentBlockState(0);
}
