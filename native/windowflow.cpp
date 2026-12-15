#include "window.h"
#include "flowpreview.h"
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
