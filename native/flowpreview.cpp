#include "flowpreview.h"
#include "storage.h"
#include "theme.h"

namespace {QString s(const char *value){return QString::fromUtf8(value);}}
QVector<FlowSource> flowSources(const QString &text){
    static const QRegularExpression rawDiagram(s("^\\s*(?:%%[^\\n]*\\n\\s*)*(?:flowchart\\s|graph\\s|sequenceDiagram\\b|classDiagram\\b|stateDiagram(?:-v2)?\\b|erDiagram\\b|gantt\\b|pie\\b|mindmap\\b|timeline\\b|gitGraph\\b)"));
    if(!text.contains(s("mermaid"),Qt::CaseInsensitive)){
        if(rawDiagram.match(text).hasMatch())return {{s("流程图 1"),text,0,int(text.size())}};
        return {};
    }
    QVector<FlowSource> sources;
    const auto lines=text.split(u'\n');QVector<int> positions{0};for(const auto &line:lines)positions.append(positions.last()+line.size()+1);
    const QRegularExpression fence(s("^ {0,3}(`{3,}|~{3,})([^`~]*)$"));
    const QRegularExpression closingFence(s("^ {0,3}(`{3,}|~{3,})\\s*$"));
    for(int i=0;i<lines.size();++i){
        const auto match=fence.match(lines[i]);if(!match.hasMatch())continue;
        const auto run=match.captured(1);int end=i+1;
        while(end<lines.size()){const auto closeMatch=closingFence.match(lines[end]);if(closeMatch.hasMatch()){const auto closing=closeMatch.captured(1);if(closing.size()>=run.size()&&closing[0]==run[0])break;}++end;}
        if(match.captured(2).trimmed().compare(s("mermaid"),Qt::CaseInsensitive)==0)sources.append({s("流程图 %1").arg(sources.size()+1),lines.mid(i+1,end-i-1).join(u'\n'),positions[i+1],qMax(0,positions[end]-1-positions[i+1])});
        i=end;
    }
    // Existing TXT diagrams can be previewed without rewriting the source file.
    if(sources.isEmpty()&&rawDiagram.match(text).hasMatch())sources.append({s("流程图 1"),text,0,int(text.size())});
    return sources;
}
FlowPreview::FlowPreview(const QString &workspace,QWidget *parent):QWidget(parent),root(workspace){
    setObjectName(s("flowPreview"));setAttribute(Qt::WA_StyledBackground,true);
    auto layout=new QVBoxLayout(this);layout->setContentsMargins(10,10,10,10);layout->setSpacing(8);
    auto tools=new QHBoxLayout;tools->setSpacing(5);
    selector=new QComboBox;selector->setObjectName(s("flowSelector"));selector->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);tools->addWidget(selector,1);
    web=new FlowWebView(root,this);web->setObjectName(s("flowWebView"));
    for(const auto &pair:QList<QPair<QString,QString>>{{s("−"),s("out")},{s("＋"),s("in")},{s("适应"),s("fit")}}){
        auto button=new QPushButton(pair.first);button->setMaximumWidth(52);button->setStyleSheet(s("QPushButton{padding:4px 8px;font-size:12px;}"));
        tools->addWidget(button);connect(button,&QPushButton::clicked,this,[this,name=pair.second]{web->command(name);});
    }
    auto exportButton=new QPushButton(s("导出 SVG"));exportButton->setObjectName(s("exportFlowSvg"));
    tools->addWidget(exportButton);connect(exportButton,&QPushButton::clicked,web,&FlowWebView::requestSvg);
    aiGenerateButton=new QPushButton(s("AI 生成"));aiGenerateButton->setObjectName(s("aiGenFlowBtn"));
    aiGenerateButton->setToolTip(s("用 AI 根据文字描述生成 Mermaid 流程图"));
    tools->addWidget(aiGenerateButton);connect(aiGenerateButton,&QPushButton::clicked,this,&FlowPreview::aiGenerateRequested);
    aiFixButton=new QPushButton(s("AI 修复"));aiFixButton->setObjectName(s("aiFixFlowBtn"));
    aiFixButton->setToolTip(s("将当前语法报错交给 AI 自动修正"));
    aiFixButton->hide();
    tools->addWidget(aiFixButton);
    connect(aiFixButton,&QPushButton::clicked,this,[this]{
        const int idx=selector->currentIndex();
        if(idx>=0&&idx<sources.size())emit aiFixRequested(idx,sources[idx].source,lastError,property("noteName").toString());
    });
    layout->addLayout(tools);connect(web,&FlowWebView::actionRequested,this,&FlowPreview::applyAction);
    layout->addWidget(web,1);
    status=new QLabel(s("打开 Mermaid 文件，或使用“插入 → 流程图”。"));status->setObjectName(s("flowStatus"));status->setWordWrap(true);
    layout->addWidget(status);
    connect(selector,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{web->command(s("resetView"));renderCurrent();});
    connect(web,&FlowWebView::failed,status,&QLabel::setText);
    connect(web,&FlowWebView::rendered,this,[this](const QJsonObject &result){
        nodeIds.clear();for(const auto &id:result.value(s("nodeIds")).toArray())nodeIds.append(id.toString());
        const bool ok=result.value(s("ok")).toBool();
        if(ok){
            lastError.clear();
            aiFixButton->hide();
            status->setText(s("双击编辑 · 选中后连接目标 · Esc 取消 · Ctrl+Z 撤销"));
        } else {
            lastError=result.value(s("error")).toString();
            aiFixButton->setVisible(!sources.isEmpty());
            status->setText(s("语法错误：")+lastError);
        }
    });
    connect(web,&FlowWebView::svgReady,this,[this](const QString &svg){
        const auto path=Storage::chooseFile(this,s("导出流程图 SVG"),QDir(root).filePath(s("流程图.svg")),{s("*.svg")},root);if(path.isEmpty())return;
        auto expected=Storage::snapshot(path);QString error;if(!Storage::save(path,svg.toUtf8(),expected,&error))status->setText(error);else status->setText(s("已导出：")+QDir(root).relativeFilePath(path));
    });
}
void FlowPreview::setSources(const QVector<FlowSource> &value,const QString &name,int active){
    bool same=property("noteName").toString()==name&&sources.size()==value.size();
    if(same)for(int i=0;i<value.size();++i)if(sources[i].source!=value[i].source||sources[i].title!=value[i].title){same=false;break;}
    if(same){if(active>=0)selectDiagram(active);return;}
    const bool changed=property("noteName").toString()!=name;setProperty("noteName",name);const int previous=changed?0:qMax(0,selector->currentIndex());sources=value;
    {QSignalBlocker blocker(selector);selector->clear();for(const auto &source:sources)selector->addItem(source.title);selector->setCurrentIndex(qMin(active>=0?active:previous,int(sources.size())-1));}
    if(changed)web->command(s("resetView"));
    renderCurrent();
}
void FlowPreview::selectDiagram(int index){if(index>=0&&index<selector->count())selector->setCurrentIndex(index);}
void FlowPreview::refreshTheme(){if(web)web->setDarkTheme(Theme::isDark());update();}
void FlowPreview::setAiStatus(const QString &message, bool busy){
    if(status&&!message.isEmpty())status->setText(message);
    if(aiFixButton)aiFixButton->setEnabled(!busy);
    if(aiGenerateButton)aiGenerateButton->setEnabled(!busy);
}
void FlowPreview::renderCurrent(){
    nodeIds.clear();
    lastError.clear();
    if(aiFixButton)aiFixButton->hide();
    const int index=selector->currentIndex();if(index<0||index>=sources.size()){status->setText(s("当前文件没有 Mermaid 流程图。使用“插入 → 流程图”添加。"));web->renderSource({});return;}
    const auto source=sources[index].source;if(source.size()>100000){status->setText(s("流程图超过 10 万字符，请拆成多个图再预览。"));web->renderSource({});return;}
    status->setText(s("正在绘制…"));web->renderSource(source);
}

void FlowPreview::applyAction(const QJsonObject &action){
    const auto type=action.value(s("action")).toString();if(type==s("undo")||type==s("redo")){emit historyRequested(type==s("redo"));return;}
    const int index=selector->currentIndex();const auto id=action.value(s("id")).toString();if(index<0||index>=sources.size()||!nodeIds.contains(id))return;
    const auto source=sources[index].source;QString replacement,error;
    if(type==s("rename"))replacement=renameFlowNode(source,id,action.value(s("text")).toString(),&error);
    else if(type==s("append"))replacement=appendFlowNode(source,id,action.value(s("text")).toString(),&error);
    else if(type==s("connect")){const auto target=action.value(s("target")).toString();if(!nodeIds.contains(target)||target==id)return;replacement=connectFlowNodes(source,id,target,&error);}
    else return;
    if(!error.isEmpty()){status->setText(error);return;}
    if(replacement!=source)emit sourceEdited(index,source,replacement,property("noteName").toString());
}
