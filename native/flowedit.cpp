#include "flowpreview.h"
namespace {
QString s(const char *value){return QString::fromUtf8(value);}
struct Label {QString id;int start,length;};
bool idCharacter(QChar ch){return ch.isLetterOrNumber()||ch==u'_'||ch==u'.'||ch==u'-';}
bool validId(const QString &id){return QRegularExpression(s("^[\\p{L}\\p{N}_][\\p{L}\\p{N}_.-]*$")).match(id).hasMatch();}
bool isFlow(const QString &source){return QRegularExpression(s("^\\s*(?:%%[^\\n]*\\n\\s*)*(?:flowchart|graph)\\s")).match(source).hasMatch();}
QVector<Label> labels(const QString &source){
    QVector<Label> result;
    const QList<QPair<QString,QString>> shapes{{s("((("),s(")))")},{s("[["),s("]]")},{s("(("),s("))")},{s("(["),s("])")},{s("[("),s(")]")},{s("[/"),s("/]")},{s("[\\"),s("\\]")},{s("{{"),s("}}")},{s("["),s("]")},{s("("),s(")")},{s("{"),s("}")},{s(">"),s("]")}};
    int i=0;
    while(i<source.size()){
        if(source.mid(i,2)==s("%%")){const int end=source.indexOf(u'\n',i);i=end<0?source.size():end+1;continue;}
        if(source[i]==u'"'){++i;while(i<source.size()){if(source[i]==u'\\'){i+=2;continue;}if(source[i++]==u'"')break;}continue;}
        if(!source[i].isLetterOrNumber()&&source[i]!=u'_'){++i;continue;}
        const int start=i++;while(i<source.size()&&idCharacter(source[i])){if(source.mid(i,2)==s("--"))break;++i;}
        const auto id=source.mid(start,i-start);int opening=i;while(opening<source.size()&&source[opening].isSpace())++opening;
        bool parsed=false;
        for(const auto &shape:shapes){
            if(source.mid(opening,shape.first.size())!=shape.first)continue;
            const int content=opening+shape.first.size();int end=content;bool quote=false;
            while(end<source.size()){
                if(source[end]==u'"')quote=!quote;
                if(source[end]==u'\\'&&quote){end+=2;continue;}
                if(!quote&&source.mid(end,shape.second.size())==shape.second)break;
                ++end;
            }
            if(end<source.size()){result.append({id,content,end-content});i=end+shape.second.size();parsed=true;}break;
        }
        if(!parsed&&i<=start)++i;
    }
    return result;
}
QString encoded(const QString &text){
    QString output;for(auto ch:text){if(ch==u'\r')continue;if(ch==u'\n')output+=s("<br/>");else if(ch==u'"')output+=s("#quot;");else if(ch==u'#')output+=s("#35;");else if(ch==u'&')output+=s("#38;");else if(ch==u'<')output+=s("#60;");else if(ch==u'>')output+=s("#62;");else if(ch==u'`')output+=s("#96;");else if(ch==u'\\')output+=s("#92;");else output+=ch;}return u'"'+output+u'"';
}
bool check(const QString &source,const QString &id,QString *error){
    if(!isFlow(source)||!validId(id)){if(error)*error=s("当前图形暂不支持节点编辑，请在左侧修改源码。");return false;}return true;
}
}
QString flowNodeText(const QString &source,const QString &id){
    QString text=id;for(const auto &label:labels(source))if(label.id==id)text=source.mid(label.start,label.length).trimmed();
    if(text.startsWith(u'"')&&text.endsWith(u'"'))text=text.mid(1,text.size()-2);
    text.replace(s("#quot;"),s("&quot;"));
    const QRegularExpression entity(s("#([0-9]+);"));auto matches=entity.globalMatch(text);QList<QRegularExpressionMatch> all;while(matches.hasNext())all.append(matches.next());for(auto it=all.crbegin();it!=all.crend();++it)text.replace(it->capturedStart(),it->capturedLength(),s("&#")+it->captured(1)+u';');
    return QTextDocumentFragment::fromHtml(text).toPlainText();
}
QString renameFlowNode(const QString &source,const QString &id,const QString &text,QString *error){
    if(!check(source,id,error))return {};
    auto result=source;const auto definitions=labels(source);bool found=false;for(auto it=definitions.crbegin();it!=definitions.crend();++it)if(it->id==id){result.replace(it->start,it->length,encoded(text));found=true;}
    if(!found){if(source.contains(QRegularExpression(QRegularExpression::escape(id)+s("\\s*@\\{")))){if(error)*error=s("此节点使用新版 shape 写法，请在左侧编辑 label。");return {};}result+=u'\n'+id+u'['+encoded(text)+u']';}
    return result;
}
QString appendFlowNode(const QString &source,const QString &parent,const QString &text,QString *error){
    if(!check(source,parent,error))return {};
    int number=1;QString id;do{id=s("_nodepad%1").arg(number++);}while(source.contains(QRegularExpression(s("\\b")+id+s("\\b"))));
    return source+u'\n'+id+u'['+encoded(text)+s("]\n")+parent+s(" --> ")+id;
}
QString connectFlowNodes(const QString &source,const QString &from,const QString &to,QString *error){
    if(!check(source,from,error)||!check(source,to,error))return {};
    return source+u'\n'+from+s(" --> ")+to;
}
