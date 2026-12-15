#include "window.h"
namespace {QString t(const char *value){return QString::fromUtf8(value);}}
void MainWindow::insertCodeBlock(const QString &requestedLanguage) {
    auto note=current();if(!note)return;
    if(note->rich){note->rich->insertCodeBlock(requestedLanguage);return;}
    auto cursor=note->plain->textCursor();const auto body=cursor.selectedText().replace(QChar::ParagraphSeparator,u'\n');const auto language=requestedLanguage.isEmpty()?NoteEditor::detectCodeLanguage(body):requestedLanguage;int longest=0;auto matches=QRegularExpression(t("`+")).globalMatch(body);while(matches.hasNext())longest=qMax(longest,int(matches.next().capturedLength()));const auto fence=QString(qMax(3,longest+1),u'`');const auto prefix=(cursor.positionInBlock()?t("\n"):QString())+fence+language+u'\n';const int start=cursor.selectionStart();cursor.beginEditBlock();cursor.insertText(prefix+body+u'\n'+fence+u'\n');if(language.isEmpty()){QTextCursor header(note->plain->document());header.setPosition(start+prefix.size()-1);auto format=header.blockFormat();format.setProperty(NoteEditor::AutoCodeLanguage,true);header.setBlockFormat(format);}cursor.setPosition(start+prefix.size());cursor.setPosition(start+prefix.size()+body.size(),QTextCursor::KeepAnchor);cursor.endEditBlock();note->plain->setTextCursor(cursor);note->plain->setFocus();
}
void MainWindow::insertAlert(const QString &type) {
    auto note=current();if(!note)return;if(note->rich){note->rich->insertAlert(type);return;}
    auto cursor=note->plain->textCursor();auto lines=cursor.selectedText().replace(QChar::ParagraphSeparator,u'\n').split(u'\n');QString body;for(const auto &line:lines)body+=t("> ")+line+u'\n';const auto prefix=(cursor.positionInBlock()?t("\n"):QString())+t("> [!")+type+t("]\n");const int start=cursor.selectionStart();cursor.beginEditBlock();cursor.insertText(prefix+body);cursor.setPosition(start+prefix.size()+2);cursor.endEditBlock();note->plain->setTextCursor(cursor);note->plain->setFocus();
}
