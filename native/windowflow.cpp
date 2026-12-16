#include "window.h"
#include "flowpreview.h"
#include "ai_client.h"
namespace {
QString s(const char *value){return QString::fromUtf8(value);}
QList<QTextFrame*> diagramFrames(QTextFrame *parent){
    QList<QTextFrame*> result;for(auto child:parent->childFrames()){
        const auto format=child->frameFormat();
        if(format.stringProperty(NoteEditor::SpecialKind)==s("code")&&format.stringProperty(NoteEditor::CodeLanguage).compare(s("mermaid"),Qt::CaseInsensitive)==0)result.append(child);
        else result.append(diagramFrames(child));
    }return result;
}
QString frameSource(QTextFrame *frame){QStringList lines;for(auto it=frame->begin();!it.atEnd();++it)if(it.currentBlock().isValid())lines.append(it.currentBlock().text());return lines.join(u'\n');}
}
void MainWindow::insertFlowchart(){
    auto note=current();if(!note)return;
    const bool selected=(note->rich?note->rich->textCursor():note->plain->textCursor()).hasSelection();
    insertCodeBlock(s("mermaid"));
    if(note->rich&&note->rich->textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::CodeLanguage)!=s("mermaid"))return;
    if(!selected){
        auto cursor=note->rich?note->rich->textCursor():note->plain->textCursor();cursor.joinPreviousEditBlock();
        cursor.insertText(s("flowchart TD\n    A[开始] --> B{是否满足条件？}\n    B -- 是 --> C[执行操作]\n    B -- 否 --> D[调整方案]\n    D --> B\n    C --> E[结束]"));cursor.endEditBlock();
        if(note->rich){note->rich->setTextCursor(cursor);note->rich->ensureCursorVisible();}else {note->plain->setTextCursor(cursor);note->plain->ensureCursorVisible();}
    }
    showFlowPreview();
}
void MainWindow::showFlowPreview(){
    if(root.isEmpty())return;
    if(!flowDock){
        flowDock=new QDockWidget(s("流程图预览"),this);flowDock->setObjectName(s("flowDock"));flowDock->setAllowedAreas(Qt::RightDockWidgetArea|Qt::BottomDockWidgetArea);
        flowPreview=new FlowPreview(root,flowDock);flowDock->setWidget(flowPreview);addDockWidget(Qt::RightDockWidgetArea,flowDock);resizeDocks({flowDock},{520},Qt::Horizontal);
        connect(flowPreview,&FlowPreview::sourceEdited,this,&MainWindow::applyFlowEdit);
        connect(flowPreview,&FlowPreview::aiFixRequested,this,&MainWindow::aiFixFlowchart);
        connect(flowPreview,&FlowPreview::aiGenerateRequested,this,[this]{aiGenerateFlowchart();});
        connect(flowPreview,&FlowPreview::historyRequested,this,[this](bool redo){auto note=current();if(!note)return;if(note->rich){if(redo)note->rich->redo();else note->rich->undo();}else {if(redo)note->plain->redo();else note->plain->undo();}});
        connect(flowDock,&QDockWidget::visibilityChanged,this,[this](bool visible){if(visible)refreshFlowPreview();});
        connect(this,&MainWindow::workspaceChanged,flowDock,[this]{flowTimer.stop();auto old=flowDock;flowDock=nullptr;flowPreview=nullptr;old->hide();old->deleteLater();});
    }
    flowDock->show();flowDock->raise();refreshFlowPreview();
}
void MainWindow::refreshFlowPreview(){
    if(!flowPreview||!flowDock->isVisible())return;
    auto note=current();if(!note){flowPreview->setSources({},{});return;}
    QVector<FlowSource> sources;
    if(note->rich){
        for(auto frame:diagramFrames(note->document()->rootFrame()))sources.append({s("流程图 %1").arg(sources.size()+1),frameSource(frame)});
    }else if(note->document()->characterCount()<2000000)sources=flowSources(note->plain->toPlainText());
    flowPreview->setSources(sources,note->path);
}
void MainWindow::activateFlowAtCursor(){
    if(flowApplying)return;
    auto note=current();if(!note)return;int active=-1;
    if(note->rich){
        auto frame=note->rich->textCursor().currentFrame();while(frame&&frame->frameFormat().stringProperty(NoteEditor::CodeLanguage).compare(s("mermaid"),Qt::CaseInsensitive)!=0)frame=frame->parentFrame();
        if(!frame)return;
        active=diagramFrames(note->document()->rootFrame()).indexOf(frame);
    }else if(note->document()->characterCount()<2000000){
        const int position=note->plain->textCursor().position();const auto sources=flowSources(note->plain->toPlainText());for(int i=0;i<sources.size();++i)if(position>=sources[i].start&&position<=sources[i].start+sources[i].length){active=i;break;}
    }
    if(active<0)return;
    if(flowDock&&flowDock->isVisible()&&flowPreview->property("noteName").toString()==note->path&&flowPreview->selectedDiagram()==active)return;
    showFlowPreview();flowPreview->selectDiagram(active);
}
void MainWindow::applyFlowEdit(int index,const QString &expected,const QString &replacement,const QString &noteName){
    auto note=current();if(!note||note->path!=noteName)return;
    flowCursorTimer.stop();QScopedValueRollback<bool> guard(flowApplying,true);
    QTextCursor edit;
    if(note->rich){
        const auto frames=diagramFrames(note->document()->rootFrame());if(index<0||index>=frames.size()||frameSource(frames[index])!=expected){report(s("图源码已变化，请重新选择节点后编辑。"));refreshFlowPreview();return;}
        edit=frames[index]->firstCursorPosition();edit.setPosition(frames[index]->lastCursorPosition().position(),QTextCursor::KeepAnchor);
    }else{
        const auto sources=flowSources(note->plain->toPlainText());if(index<0||index>=sources.size()||sources[index].source!=expected){report(s("图源码已变化，请重新选择节点后编辑。"));refreshFlowPreview();return;}
        edit=QTextCursor(note->document());edit.setPosition(sources[index].start);edit.setPosition(sources[index].start+sources[index].length,QTextCursor::KeepAnchor);
    }
    edit.beginEditBlock();edit.insertText(replacement);edit.endEditBlock();refreshFlowPreview();
}

void MainWindow::aiGenerateFlowchart(const QString &initialDescription){
    auto note=current();
    if(!note){report(s("请先打开或新建一篇笔记，再使用 AI 生成流程图。"));return;}
    const AiProfile *prof=aiConfig.activeProfile();
    if(!prof||prof->baseUrl.trimmed().isEmpty()||prof->model.trimmed().isEmpty()){
        openAiSettings(0);
        return;
    }

    QString description=initialDescription.trimmed();
    if(description.isEmpty()){
        const QTextCursor cur=note->rich?note->rich->textCursor():note->plain->textCursor();
        if(cur.hasSelection()){
            description=cur.selectedText().replace(QChar::ParagraphSeparator,u'\n').trimmed();
        }
    }
    if(description.isEmpty()){
        bool ok=false;
        description=QInputDialog::getMultiLineText(
            this,
            s("AI 生成 Mermaid 流程图"),
            s("请描述业务流程、状态流转或系统架构（AI 将自动生成可编辑的 Mermaid 流程图）："),
            QString(),
            &ok).trimmed();
        if(!ok||description.isEmpty())return;
    }

    if(!flowAiClient)flowAiClient=new AiClient(this);
    flowAiClient->cancel();
    disconnect(flowAiClient,nullptr,this,nullptr);

    const QString targetNotePath=note->path;
    if(flowPreview)flowPreview->setAiStatus(s("AI 正在生成 Mermaid 流程图…"),true);
    state->setText(s("AI 正在生成 Mermaid 流程图…"));

    connect(flowAiClient,&AiClient::chatFinished,this,[this,targetNotePath](const QString &content,const QString &,const AiUsage &){
        if(flowPreview)flowPreview->setAiStatus(QString(),false);
        const QString code=Ai::extractMermaidCode(content);
        if(code.isEmpty()){
            state->setText(s("AI 未返回有效的 Mermaid 代码。"));
            return;
        }
        auto active=current();
        if(!active||active->path!=targetNotePath){
            state->setText(s("已生成流程图，但当前标签页已切换。"));
            return;
        }
        if(active->rich){
            QTextCursor c=active->rich->textCursor();
            if(c.hasSelection())c.setPosition(c.selectionEnd());
            active->rich->setTextCursor(c);
            insertCodeBlock(s("mermaid"));
            QTextCursor codeCur=active->rich->textCursor();
            codeCur.joinPreviousEditBlock();
            codeCur.insertText(code);
            codeCur.endEditBlock();
            active->rich->setTextCursor(codeCur);
            active->rich->ensureCursorVisible();
        } else {
            QTextCursor c=active->plain->textCursor();
            if(c.hasSelection())c.setPosition(c.selectionEnd());
            const QString prefix=(c.positionInBlock()?s("\n\n"):s("\n"));
            c.beginEditBlock();
            c.insertText(prefix+s("```mermaid\n")+code+s("\n```\n"));
            c.endEditBlock();
            active->plain->setTextCursor(c);
            active->plain->ensureCursorVisible();
        }
        state->setText(s("已通过 AI 生成并插入 Mermaid 流程图（Ctrl+Z 可撤回）"));
        if(QGuiApplication::platformName()!=s("offscreen")){
            showFlowPreview();
            refreshFlowPreview();
        }
    });
    connect(flowAiClient,&AiClient::chatFailed,this,[this](const QString &err){
        if(flowPreview)flowPreview->setAiStatus(s("AI 生成失败：")+err.section(u'\n',0,0),false);
        state->setText(s("AI 生成流程图失败：")+err.section(u'\n',0,0));
    });

    AiRequest req;
    req.profile=*prof;
    req.temperature=0.3;
    req.maxTokens=qMin(prof->maxTokens,4096);
    req.systemPrompt=s("你是 Mermaid 流程图专家。请严格只输出一个 ```mermaid 代码块，优先使用 flowchart TD 语法，节点 ID 使用简单英文数字（如 A、B、C），节点中文标签用方括号/花括号并妥善引号转义特殊字符，确保 Mermaid 12 可直接无错渲染，不要输出任何额外解释。");
    req.messages.append(AiMessage{QStringLiteral("user"),s("请根据以下描述生成清晰的 Mermaid 流程图：\n\n")+description,{},{},{},{}});
    req.stream=true;
    flowAiClient->sendChat(req,aiConfig.proxy);
}

void MainWindow::aiFixFlowchart(int index,const QString &source,const QString &error,const QString &noteName){
    auto note=current();
    if(!note||note->path!=noteName)return;
    const AiProfile *prof=aiConfig.activeProfile();
    if(!prof||prof->baseUrl.trimmed().isEmpty()||prof->model.trimmed().isEmpty()){
        openAiSettings(0);
        return;
    }

    if(!flowAiClient)flowAiClient=new AiClient(this);
    flowAiClient->cancel();
    disconnect(flowAiClient,nullptr,this,nullptr);

    if(flowPreview)flowPreview->setAiStatus(s("AI 正在分析报错并修复流程图…"),true);
    state->setText(s("AI 正在修复 Mermaid 语法错误…"));

    connect(flowAiClient,&AiClient::chatFinished,this,[this,index,source,noteName](const QString &content,const QString &,const AiUsage &){
        if(flowPreview)flowPreview->setAiStatus(QString(),false);
        const QString fixed=Ai::extractMermaidCode(content);
        if(fixed.isEmpty()){
            if(flowPreview)flowPreview->setAiStatus(s("AI 未返回可应用的 Mermaid 源码。"),false);
            return;
        }
        applyFlowEdit(index,source,fixed,noteName);
        state->setText(s("已应用 AI 修复后的 Mermaid 源码（Ctrl+Z 可撤回）"));
    });
    connect(flowAiClient,&AiClient::chatFailed,this,[this](const QString &err){
        if(flowPreview)flowPreview->setAiStatus(s("AI 修复失败：")+err.section(u'\n',0,0),false);
        state->setText(s("AI 修复流程图失败：")+err.section(u'\n',0,0));
    });

    AiRequest req;
    req.profile=*prof;
    req.temperature=0.2;
    req.maxTokens=qMin(prof->maxTokens,4096);
    req.systemPrompt=s("你是 Mermaid 12 语法修复专家。请根据报错修复用户提供的 Mermaid 源码，保持原有业务含义和节点结构不变。严格只输出一个修复后的 ```mermaid 代码块，不要输出任何额外说明。");
    req.messages.append(AiMessage{
        QStringLiteral("user"),
        s("以下是报错的 Mermaid 源码：\n```mermaid\n%1\n```\n\n渲染报错信息：\n%2\n\n请输出修复后的 Mermaid 代码。").arg(source,error),
        {},{},{},{}
    });
    req.stream=true;
    flowAiClient->sendChat(req,aiConfig.proxy);
}
