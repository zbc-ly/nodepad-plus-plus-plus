#include "window.h"
#include "history.h"
#include "docx.h"
#include "imagehandler.h"
#include "flowpreview.h"
#include "finddialog.h"
#include "theme.h"
#include "ai_types.h"
#include "ai_config.h"
#include "ai_client.h"
#include "ai_panel.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>
class TestEditor : public NoteEditor { public: using NoteEditor::insertFromMimeData; };
class TestTextEditor : public TextEditor { public: using TextEditor::insertFromMimeData; };

class NativeTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void workspaceBoundary();
    void workspaceMemory();
    void findReplace();
    void saveInWorkspace();
    void temporaryFiles();
    void fileMovesAndMenus();
    void deleteFilesAndFolders();
    void organizeAuxiliaryFolders();
    void tabOverflowList();
    void compactWorkspace();
    void codeBlocksAndAlerts();
    void blockInsertionPosition();
    void blockAppearance();
    void flowcharts();
    void flowEditing();
    void storageConflict();
    void renameExternalChange();
    void sessionAndNavigation();
    void historyRestore();
    void clipboardGrid();
    void resolveByReload();
    void preserveMarkdown();
    void moveLinks();
    void largePaste();
    void tables();
    void images();
    void imageSharpness();
    void imagePasteEnter();
    void windowRoundTrip();
    void legacyAndInput();
    void tableVerticalAlignment();
    void markdownStorage();
    void wordExport();
    void performanceAndStability();
    void visualClarity();
    void themeSwitching();
    void richAndPlainLists();
    void dateSeparatorAndOutline();
    void aiConfigAndDpapi();
    void aiClientProtocolsMock();
    void aiPanelSelectionAndMermaid();
    void aiSmartContextAndWorkspaceTools();
};
void NativeTests::initTestCase() {
    QVERIFY(QDir().mkpath(QStringLiteral(".test-workspaces")));
}
void NativeTests::workspaceBoundary() {
    QTemporaryDir work(QDir::current().filePath(QStringLiteral(".test-workspaces/work-XXXXXX")));
    QTemporaryDir outside(QDir::current().filePath(QStringLiteral(".test-workspaces/outside-XXXXXX")));
    Storage::Snapshot disk;QString error;Storage::useWorkspace(QString());
    QVERIFY(!Storage::save(work.filePath(QStringLiteral("blocked.md")),QByteArray("x"),disk,&error));
    Storage::useWorkspace(work.path());Storage::configureSettings(work.path());
    const auto external=outside.filePath(QStringLiteral("blocked.md"));
    QVERIFY(!Storage::save(external,QByteArray("x"),disk,&error));QVERIFY(!QFileInfo::exists(external));
    QVERIFY(!Storage::withinWorkspace(work.path(),work.path()+QStringLiteral("/../outside/escape.md")));
    QVERIFY(Storage::save(work.filePath(QStringLiteral("ok.md")),QByteArray("ok"),disk,&error));
    QTimer::singleShot(50,[]{if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
    QVERIFY(Storage::chooseWorkspace().isEmpty());
    { MainWindow window(work.path(),false);QVERIFY(window.workspaceReady());window.newNote(false,false);window.current()->rich->insertPlainText(QStringLiteral("session"));QVERIFY(window.saveCurrent());
      QTimer::singleShot(50,[]{if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});QVERIFY(Storage::chooseFile(&window,QStringLiteral("workspace dialog"),work.path(),{QStringLiteral("*.md")}).isEmpty());window.close(); }
    QVERIFY(QFileInfo::exists(work.filePath(QStringLiteral(".nodepad/state.ini"))));
    QVERIFY(!QFileInfo::exists(work.filePath(QStringLiteral(".nodepad/workspace.lock"))));
}
void NativeTests::workspaceMemory() {
    QTemporaryDir appDir(QDir::current().filePath(QStringLiteral(".test-workspaces/app-XXXXXX")));
    QTemporaryDir first(QDir::current().filePath(QStringLiteral(".test-workspaces/first-XXXXXX")));
    QTemporaryDir second(QDir::current().filePath(QStringLiteral(".test-workspaces/second-XXXXXX")));
    QVERIFY(Storage::lastWorkspace(appDir.path()).isEmpty());
    QVERIFY(Storage::rememberWorkspace(appDir.path(),first.path()));
    QCOMPARE(Storage::lastWorkspace(appDir.path()),QFileInfo(first.path()).canonicalFilePath());
    {
    MainWindow window(first.path(),false);window.show();window.newNote(true,false);
    window.current()->plain->insertPlainText(QStringLiteral("切换前保存"));
    const auto notePath=window.current()->path;
    QSignalSpy changed(&window,&MainWindow::workspaceChanged);
    connect(&window,&MainWindow::workspaceChanged,&window,[&](const QString &root){QVERIFY(Storage::rememberWorkspace(appDir.path(),root));});
    QAction *switchAction=nullptr;
    for(auto action:window.findChildren<QAction*>())if(action->text()==QStringLiteral("切换工作区…"))switchAction=action;
    QVERIFY(switchAction);
    QTimer::singleShot(50,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;dialog->findChild<QLineEdit*>()->setText(second.path());dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
    switchAction->trigger();
    QCOMPARE(changed.count(),1);QCOMPARE(window.libraryRoot(),QFileInfo(second.path()).canonicalFilePath());
    QCOMPARE(Storage::lastWorkspace(appDir.path()),window.libraryRoot());
    QVERIFY(Storage::read(notePath).contains(QStringLiteral("切换前保存").toUtf8()));
    QTimer::singleShot(50,[]{if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
    switchAction->trigger();QCOMPARE(changed.count(),1);
    window.close();
    }
    QVERIFY(second.remove());QVERIFY(Storage::lastWorkspace(appDir.path()).isEmpty());
    QFile corrupt(appDir.filePath(QStringLiteral("nodepad-workspace.json")));QVERIFY(corrupt.open(QIODevice::WriteOnly));corrupt.write("invalid json");corrupt.close();
    QVERIFY(Storage::lastWorkspace(appDir.path()).isEmpty());
    QVERIFY(!Storage::rememberWorkspace(appDir.path(),QString()));
}
namespace {
bool runShortcut(MainWindow &w,const QString &key){
    for(auto a:w.findChildren<QAction*>())if(a->shortcut()==QKeySequence(key)){a->trigger();return true;}
    return false;
}
}
void NativeTests::sessionAndNavigation(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/session-XXXXXX")));
    auto md=dir.filePath(QStringLiteral("readme.md")),txt=dir.filePath(QStringLiteral("list.txt"));
    QFile f(md);QVERIFY(f.open(QIODevice::WriteOnly));f.write("# One\n\n> quote\n\nUse `a_b` here\n\n## Two\n\n```cpp\nreturn 1;\n```\n");f.close();
    QFile g(txt);QVERIFY(g.open(QIODevice::WriteOnly));g.write(QByteArray("a line\n").repeated(300)+"needle text");g.close();
    int pos=0,scroll=0;
    {
        MainWindow w(dir.path());w.show();QVERIFY(w.openFile(md));
        auto n=w.current();QVERIFY(n->rich);
        auto output=n->rich->markdown();
        QVERIFY2(output.contains(QStringLiteral("> quote")),qPrintable(output));
        QVERIFY2(output.contains(QStringLiteral("`a_b`")),qPrintable(output));
        QTimer::singleShot(60,[]{
            auto d=QApplication::activeModalWidget();if(!d)return;
            auto list=d->findChild<QListWidget*>();QVERIFY(list);QCOMPARE(list->count(),2);
            list->setCurrentRow(1);QTest::keyClick(d->findChild<QLineEdit*>(),Qt::Key_Return);
        });
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+Alt+O")));QCOMPARE(n->rich->textCursor().block().text(),QStringLiteral("Two"));
        n->rich->setTextCursor(n->document()->find(QStringLiteral("return 1;")));
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+Alt+C")));QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("return 1;"));
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+D")));
        auto original=Storage::read(md);
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+/")));QVERIFY(w.current()->markdownSource);
        QCOMPARE(Storage::read(md),original);
        QTimer::singleShot(240,[]{
            auto d=QApplication::activeModalWidget();if(!d)return;
            auto filter=d->findChild<QLineEdit*>();
            auto list=d->findChild<QListWidget*>();
            const bool pinned=list->count()>0&&list->item(0)->text().startsWith(QStringLiteral("★"));
            filter->setText(QStringLiteral("list.txt"));QTest::keyClick(filter,Qt::Key_Return);QVERIFY(pinned);
        });
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+P")));QCOMPARE(w.current()->path,txt);
        auto plain=w.current()->plain;plain->moveCursor(QTextCursor::End);QTest::qWait(50);
        pos=plain->textCursor().position();scroll=plain->verticalScrollBar()->value();QVERIFY(scroll>0);
        QVERIFY(w.close());
    }
    {
        MainWindow w(dir.path());w.show();QTest::qWait(80);
        QCOMPARE(w.tabWidget()->count(),2);QCOMPARE(w.current()->path,txt);
        QCOMPARE(w.findChildren<QPlainTextEdit*>(QStringLiteral("plainEditor")).size(),1);
        QCOMPARE(w.current()->plain->textCursor().position(),pos);QCOMPARE(w.current()->plain->verticalScrollBar()->value(),scroll);
        w.tabWidget()->setCurrentIndex(0);QVERIFY(w.current());QVERIFY(w.current()->markdownSource);
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+/")));QVERIFY(w.current()->rich);
        w.tabWidget()->tabCloseRequested(0);QCOMPARE(w.tabWidget()->count(),1);
        QVERIFY(runShortcut(w,QStringLiteral("Ctrl+Alt+T")));QCOMPARE(w.current()->path,md);
        auto search=w.findChild<QLineEdit*>(QStringLiteral("workspaceSearch"));search->setText(QStringLiteral("needle"));
        QListWidget *results=nullptr;for(auto list:w.findChildren<QListWidget*>())if(list->objectName().isEmpty())results=list;
        QVERIFY(results);QTRY_COMPARE(results->count(),1);
        QVERIFY(results->item(0)->text().contains(QStringLiteral("needle text")));
        results->itemClicked(results->item(0));QCOMPARE(w.current()->path,txt);
        QCOMPARE(w.current()->plain->textCursor().selectedText(),QStringLiteral("needle"));w.close();
    }
}
void NativeTests::historyRestore(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/history-XXXXXX")));
    MainWindow w(dir.path(),true);const auto path=dir.filePath(QStringLiteral("note.md"));
    QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("[ref](test.txt)\n\nhello\n");f.close();
    QVERIFY(w.openFile(path));auto n=w.current();n->rich->append(QStringLiteral("change"));
    QVERIFY(w.saveCurrent());QCOMPARE(History::entries(dir.path(),path).size(),1);
    auto sub=dir.filePath(QStringLiteral("sub"));QVERIFY(QDir().mkdir(sub));QVERIFY(w.moveFile(path,sub));
    QTimer::singleShot(50,[]{
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
        dialog->grab().save(QStringLiteral("test-results/history.png"));dialog->accept();
    });
    QVERIFY(runShortcut(w,QStringLiteral("Ctrl+Alt+H")));
    QCOMPARE(Storage::read(n->path),QByteArray("[ref](../test.txt)\n\nhello\n"));
    QCOMPARE(History::entries(dir.path(),n->path).size(),2);
    QVERIFY(!n->document()->isModified());
}
void NativeTests::clipboardGrid(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/grid-XXXXXX")));
    Storage::useWorkspace(dir.path());TestEditor e;e.libraryRoot=dir.path();
    e.insertTable(3,3);auto table=e.activeTable();e.selectCells(table,1,1,1,1);
    QMimeData mime;mime.setText(QStringLiteral("a\tb\r\nc\td\r\n"));e.insertFromMimeData(&mime);
    QCOMPARE(table->cellAt(2,2).firstCursorPosition().block().text(),QStringLiteral("d"));
    QVERIFY(e.copyCells());QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("a\tb\nc\td"));
    e.undo();QCOMPARE(table->cellAt(1,1).firstCursorPosition().block().text(),QString());
}
void NativeTests::resolveByReload(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/reload-XXXXXX")));
    MainWindow w(dir.path(),true);w.newNote(true,false);auto n=w.current();
    QFile f(n->path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("external");f.close();
    n->plain->appendPlainText(QStringLiteral("local"));
    QTimer::singleShot(50,[]{
        if(auto d=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
            for(auto b:d->buttons())if(d->buttonRole(b)==QMessageBox::DestructiveRole){b->click();return;}
            d->reject();
        }
    });
    QVERIFY(w.saveCurrent());QCOMPARE(n->plain->toPlainText(),QStringLiteral("external"));QVERIFY(w.close());
}
void NativeTests::renameExternalChange(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/rename-XXXXXX")));
    MainWindow w(dir.path(),true); w.newNote(true,false);
    auto n=w.current();const auto path=n->path;
    QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("external");file.close();
    QTimer answer;
    connect(&answer,&QTimer::timeout,[]{
        if(auto d=qobject_cast<QInputDialog*>(QApplication::activeModalWidget())){d->setTextValue(QStringLiteral("renamed"));d->accept();}
        else if(auto d=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))d->reject();
    });
    answer.start(25);
    for(auto a:w.findChildren<QAction*>())if(a->shortcut()==QKeySequence(Qt::Key_F2))a->trigger();
    QCOMPARE(n->path,path);QCOMPARE(Storage::read(path),QByteArray("external"));
}
void NativeTests::preserveMarkdown(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/md-XXXXXX")));
    MainWindow w(dir.path(),true);const auto path=dir.filePath(QStringLiteral("metadata.md"));
    const QByteArray header("\xef\xbb\xbf---\r\ntitle: Hello\r\n---\r\n");
    QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(header+"# Heading\r\n\r\nBody\r\n");f.close();
    QVERIFY(w.openFile(path));auto n=w.current();QVERIFY(n->rich);
    n->rich->moveCursor(QTextCursor::End);n->rich->insertPlainText(QStringLiteral(" more"));
    QVERIFY(w.saveTab(n,false));QVERIFY(Storage::read(path).startsWith(header));QVERIFY(Storage::read(path).contains("Body more"));
}
void NativeTests::moveLinks(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/link-XXXXXX")));
    MainWindow w(dir.path(),true);const auto path=dir.filePath(QStringLiteral("links.md"));
    QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("[ref](test.txt#part) [web](https://example.org)\n\nBody\n");f.close();
    QVERIFY(w.openFile(path));auto sub=dir.filePath(QStringLiteral("sub"));QVERIFY(QDir().mkdir(sub));
    QVERIFY(w.moveFile(path,sub));auto n=w.current();n->rich->append(QStringLiteral("more"));
    QVERIFY(w.saveTab(n,false));const auto saved=Storage::read(n->path);
    QVERIFY(saved.contains("../test.txt#part"));QVERIFY(saved.contains("https://example.org"));
}
void NativeTests::storageConflict() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());auto path=dir.filePath(QStringLiteral("note.txt"));Storage::Snapshot expected;QString error;
    QVERIFY(Storage::save(path,QByteArray("first"),expected,&error));QVERIFY(Storage::save(path,QByteArray("second"),expected,&error));
    QCOMPARE(Storage::read(dir.filePath(QStringLiteral(".nodepad/backups/note.txt.previous"))),QByteArray("first"));
    QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("external");file.close();
    QVERIFY(!Storage::save(path,QByteArray("lost"),expected,&error));QCOMPARE(Storage::read(path),QByteArray("external"));
}
void NativeTests::largePaste() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());TestEditor editor;editor.libraryRoot=dir.path();editor.resize(1100,750);editor.show();
    editor.loadContent(QString(),dir.filePath(QStringLiteral("large.html")),false);
    QString content;for(int i=0;i<9383;++i)content+=QStringLiteral("%1 日常记录：测试中文、空格  缩进 <tag> & 数据 123456789\n").arg(i);
    QMimeData *mime=new QMimeData;mime->setText(content);mime->setHtml(QStringLiteral("<pre><span>")+content.toHtmlEscaped()+QStringLiteral("</span></pre>"));QApplication::clipboard()->setMimeData(mime);
    QElapsedTimer timer;timer.start();editor.paste();const auto paste=timer.elapsed();QCOMPARE(editor.toPlainText(),content);QVERIFY2(paste<3000,"9383-line paste exceeded 3 seconds");
    editor.undo();QCOMPARE(editor.toPlainText(),QString());editor.redo();QCOMPARE(editor.toPlainText(),content);
    const auto html=editor.serialized();NoteEditor reopened;reopened.libraryRoot=dir.path();timer.restart();reopened.loadContent(html,dir.filePath(QStringLiteral("large.html")),false);const auto reopen=timer.elapsed();QCOMPARE(reopened.toPlainText(),content);
    auto cursor=reopened.textCursor();cursor.movePosition(QTextCursor::End);reopened.setTextCursor(cursor);QTest::keyClicks(&reopened,QStringLiteral("continue"));QVERIFY(reopened.toPlainText().endsWith(QStringLiteral("continue")));
    qInfo()<<"LARGE_RICH_TEXT lines=9383 chars="<<content.size()<<"paste_ms="<<paste<<"reopen_ms="<<reopen;
    editor.moveCursor(QTextCursor::End);editor.ensureCursorVisible();QTest::qWait(60);QDir().mkpath(QStringLiteral("test-results"));editor.grab().save(QStringLiteral("test-results/native-line-numbers.png"));
    TextEditor plain;plain.resize(1100,700);plain.setFont(QFont(QStringLiteral("Consolas"),11));plain.setPlainText(content);plain.show();plain.moveCursor(QTextCursor::End);plain.ensureCursorVisible();QTest::qWait(60);plain.grab().save(QStringLiteral("test-results/native-txt-line-numbers.png"));QCOMPARE(plain.toPlainText(),content);
    const auto source=qEnvironmentVariable("SHIYE_TEST_SOURCE");if(!source.isEmpty()) {
        const QByteArray original=Storage::read(source);const auto hash=QCryptographicHash::hash(original,QCryptographicHash::Sha256);
        QString actual=QString::fromUtf8(original);if(actual.startsWith(QChar(0xfeff)))actual.remove(0,1);actual.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
        editor.clear();QMimeData data;data.setText(actual);timer.restart();editor.insertFromMimeData(&data);qInfo()<<"REAL_SOURCE paste_ms="<<timer.elapsed()<<"chars="<<actual.size();QCOMPARE(QCryptographicHash::hash(editor.toPlainText().toUtf8(),QCryptographicHash::Sha256),QCryptographicHash::hash(actual.toUtf8(),QCryptographicHash::Sha256));
        reopened.loadContent(editor.serialized(),dir.filePath(QStringLiteral("source-copy.html")),false);QCOMPARE(QCryptographicHash::hash(reopened.toPlainText().toUtf8(),QCryptographicHash::Sha256),QCryptographicHash::hash(actual.toUtf8(),QCryptographicHash::Sha256));QCOMPARE(QCryptographicHash::hash(Storage::read(source),QCryptographicHash::Sha256),hash);
    }
}
void NativeTests::tables() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(1100,700);editor.show();editor.loadContent(QString(),dir.filePath(QStringLiteral("table.html")),false);editor.insertTable(4,5);
    auto target=editor.activeTable();QVERIFY(target);QCOMPARE(target->rows(),4);QCOMPARE(target->columns(),5);
    for(int r=0;r<4;++r)for(int c=0;c<5;++c){auto cursor=target->cellAt(r,c).firstCursorPosition();cursor.insertText(QStringLiteral("单元格 %1,%2").arg(r+1).arg(c+1));}
    editor.selectCells(target,0,0,1,2);QCOMPARE(editor.selectedCells().size(),6);editor.alignCells(Qt::AlignHCenter);
    for(int r=0;r<2;++r)for(int c=0;c<3;++c)QCOMPARE(target->cellAt(r,c).firstCursorPosition().blockFormat().alignment(),Qt::AlignHCenter);
    editor.setSelectedRowHeight(80);editor.setSelectedColumnWidth(120);QApplication::processEvents();
    QCOMPARE(target->format().columnWidthConstraints()[0].rawValue(),120.0);QVERIFY(editor.cellRectangle(target,0,0).height()>=75);
    editor.selectCells(target,0,0,0,0);editor.setSelectedRowHeight(28);QApplication::processEvents();QVERIFY(editor.cellRectangle(target,0,0).height()<editor.cellRectangle(target,1,0).height());
    editor.selectCells(target,1,1,1,1);editor.selectRows();QCOMPARE(editor.selectedCells().size(),5);editor.selectCells(target,1,1,1,1);editor.selectColumns();QCOMPARE(editor.selectedCells().size(),4);
    // Actual pointer events: rectangle selection, column and row boundary drag.
    editor.selectCells(target,0,0,0,0);auto a=editor.cellRectangle(target,0,0);auto b=editor.cellRectangle(target,1,1);
    QTest::mousePress(editor.viewport(),Qt::LeftButton,Qt::NoModifier,a.center().toPoint());QTest::mouseMove(editor.viewport(),b.center().toPoint(),30);QTest::mouseRelease(editor.viewport(),Qt::LeftButton,Qt::NoModifier,b.center().toPoint());QCOMPARE(editor.selectedCells().size(),4);
    const auto oldWidth=target->format().columnWidthConstraints()[0].rawValue();auto edge=editor.cellRectangle(target,0,0);QPoint point(qRound(edge.right()),qRound(edge.center().y()));
    QTest::mousePress(editor.viewport(),Qt::LeftButton,Qt::NoModifier,point);QTest::mouseMove(editor.viewport(),point+QPoint(30,0),30);QTest::mouseRelease(editor.viewport(),Qt::LeftButton,Qt::NoModifier,point+QPoint(30,0));QVERIFY(target->format().columnWidthConstraints()[0].rawValue()>oldWidth+20);
    auto row=editor.cellRectangle(target,1,0);QPoint bottom(qRound(row.center().x()),qRound(row.bottom()));const auto oldHeight=row.height();
    QTest::mousePress(editor.viewport(),Qt::LeftButton,Qt::NoModifier,bottom);QTest::mouseMove(editor.viewport(),bottom+QPoint(0,30),30);QTest::mouseRelease(editor.viewport(),Qt::LeftButton,Qt::NoModifier,bottom+QPoint(0,30));QVERIFY(editor.cellRectangle(target,1,0).height()>oldHeight+20);
    const auto html=editor.serialized();NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.resize(1100,700);reopened.loadContent(html,dir.filePath(QStringLiteral("table.html")),false);auto cursor=reopened.textCursor();cursor.movePosition(QTextCursor::NextBlock);reopened.setTextCursor(cursor);auto list=reopened.document()->rootFrame()->childFrames();QVERIFY(!list.isEmpty());auto restored=qobject_cast<QTextTable*>(list.first());QVERIFY(restored);QCOMPARE(restored->rows(),4);QCOMPARE(restored->columns(),5);QCOMPARE(restored->format().columnWidthConstraints()[0].rawValue(),target->format().columnWidthConstraints()[0].rawValue());
    editor.selectCells(target,2,2,2,2);editor.changeStructure(QStringLiteral("below"));QCOMPARE(target->rows(),5);editor.selectCells(target,2,2,2,2);editor.changeStructure(QStringLiteral("right"));QCOMPARE(target->columns(),6);editor.selectCells(target,2,2,2,2);editor.changeStructure(QStringLiteral("rows"));QCOMPARE(target->rows(),4);
    editor.undo();QCOMPARE(target->rows(),5);QVERIFY(!editor.document()->rootFrame()->childFrames().isEmpty());
    editor.selectCells(target,0,0,1,2);QTest::qWait(80);
    QDir().mkpath(QStringLiteral("test-results"));editor.grab().save(QStringLiteral("test-results/native-table.png"));
    QFile debug(QStringLiteral("test-results/native-table.html"));QVERIFY(debug.open(QIODevice::WriteOnly));debug.write(editor.serialized().toUtf8());
}
void NativeTests::images() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(900,650);editor.show();editor.loadContent(QString(),dir.filePath(QStringLiteral("image.html")),false);
    QImage image(120,60,QImage::Format_ARGB32);image.fill(QColor(QStringLiteral("#88bbee")));const qreal originalWidth=120/editor.viewport()->devicePixelRatioF();editor.insertLocalImage(image);QCOMPARE(editor.imageWidth(),qRound(originalWidth));editor.setImageWidth(240);QCOMPARE(editor.imageWidth(),240);editor.restoreImageSize();QCOMPARE(editor.imageWidth(),qRound(originalWidth));
    auto rect=editor.imageRectangle();QVERIFY(qAbs(rect.width()-originalWidth)<.01);auto start=rect.bottomRight().toPoint();QTest::mousePress(editor.viewport(),Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(editor.viewport(),start+QPoint(80,40),30);QTest::mouseRelease(editor.viewport(),Qt::LeftButton,Qt::NoModifier,start+QPoint(80,40));QCOMPARE(editor.imageWidth(),qRound(originalWidth+80));
    NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.loadContent(editor.serialized(),dir.filePath(QStringLiteral("image.html")),false);auto cursor=QTextCursor(reopened.document());cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);QVERIFY(cursor.charFormat().isImageFormat());QCOMPARE(cursor.charFormat().toImageFormat().width(),originalWidth+80);QVERIFY(!qvariant_cast<QImage>(reopened.document()->resource(QTextDocument::ImageResource,QUrl(cursor.charFormat().toImageFormat().name()))).isNull());
    editor.undo();QCOMPARE(editor.imageWidth(),qRound(originalWidth));
}
void NativeTests::imagePasteEnter() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/image-enter-XXXXXX")));
    Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(1000,700);editor.show();
    editor.loadContent(QString(),dir.filePath(QStringLiteral("paste.md")),true);
    QImage image(320,160,QImage::Format_ARGB32);image.fill(QColor(QStringLiteral("#88bbee")));
    QApplication::clipboard()->setImage(image);editor.setFocus();QTest::keyClick(&editor,Qt::Key_V,Qt::ControlModifier);
    QCOMPARE(editor.toPlainText().count(QChar::ObjectReplacementCharacter),1);
    QTest::keyClick(&editor,Qt::Key_Return);
    QVERIFY2(!editor.currentCharFormat().isImageFormat(),"Enter after a pasted image must restore a text format");
    QTest::keyClicks(&editor,QStringLiteral("after image"));
    QCOMPARE(editor.toPlainText(),QString(QChar::ObjectReplacementCharacter)+QStringLiteral("\nafter image"));
    QCOMPARE(editor.serialized().count(QStringLiteral("<img ")),1);
    auto cursor=editor.textCursor();cursor.movePosition(QTextCursor::Start);editor.setTextCursor(cursor);QApplication::processEvents();
    QTest::mouseClick(editor.viewport(),Qt::LeftButton,Qt::NoModifier,editor.cursorRect(cursor).center());
    QVERIFY(editor.imageWidth()>0);const auto bounds=editor.imageRectangle();
    QTest::mouseClick(editor.viewport(),Qt::LeftButton,Qt::NoModifier,QPoint(qRound(bounds.right()+80),qRound(bounds.center().y())));
    QCOMPARE(editor.imageWidth(),0);QVERIFY(editor.imageRectangle().isEmpty());
    NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.loadContent(editor.serialized(),dir.filePath(QStringLiteral("paste.md")),false);
    QCOMPARE(reopened.toPlainText(),editor.toPlainText());QCOMPARE(reopened.serialized().count(QStringLiteral("<img ")),1);
    // Enter with the image itself selected should move below it, not delete it.
    editor.loadContent(QString(),dir.filePath(QStringLiteral("selected.md")),true);editor.insertLocalImage(image);
    const auto imageBounds=editor.imageRectangle();QTest::mouseClick(editor.viewport(),Qt::LeftButton,Qt::NoModifier,imageBounds.center().toPoint());
    QVERIFY(editor.textCursor().hasSelection());QTest::keyClick(&editor,Qt::Key_Return);
    QCOMPARE(editor.toPlainText(),QString(QChar::ObjectReplacementCharacter)+u'\n');
    QVERIFY(!editor.currentCharFormat().isImageFormat());QTest::keyClicks(&editor,QStringLiteral("text"));
    QCOMPARE(editor.serialized().count(QStringLiteral("<img ")),1);
    editor.undo();QCOMPARE(editor.toPlainText().count(QChar::ObjectReplacementCharacter),1);
    editor.redo();QCOMPARE(editor.toPlainText(),QString(QChar::ObjectReplacementCharacter)+QStringLiteral("\ntext"));
}
void NativeTests::windowRoundTrip() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());MainWindow window(dir.path(),true);window.show();window.newNote(false,false);QVERIFY(window.current());auto note=window.current();QVERIFY(note->rich);note->rich->insertPlainText(QStringLiteral("本地保存验证\n第二行"));QVERIFY(window.saveCurrent());const auto path=note->path;QVERIFY(Storage::read(path).contains(QStringLiteral("本地保存验证").toUtf8()));
    MainWindow reopened(dir.path(),true);QVERIFY(reopened.openFile(path));QCOMPARE(reopened.current()->rich->toPlainText(),QStringLiteral("本地保存验证\n第二行"));
    const auto html=dir.filePath(QStringLiteral("old.html"));QFile original(html);QVERIFY(original.open(QIODevice::WriteOnly));original.write("<p>Old text</p>");original.close();QVERIFY(window.openFile(html));QVERIFY(window.current()->path.endsWith(QStringLiteral(".md")));window.current()->rich->insertPlainText(QStringLiteral("new"));QVERIFY(window.saveCurrent());QCOMPARE(Storage::read(html),QByteArray("<p>Old text</p>"));
    window.newNote(true,false);QVERIFY(window.current()->plain);window.current()->plain->insertPlainText(QStringLiteral("text\n"));QVERIFY(window.saveCurrent());
    auto textNote=window.current();textNote->plain->insertPlainText(QStringLiteral("auto-save"));QTRY_VERIFY_WITH_TIMEOUT(!textNote->document()->isModified(),2000);QVERIFY(Storage::read(textNote->path).contains("auto-save"));
    window.tabWidget()->setCurrentIndex(0);auto rich=window.current()->rich;auto end=rich->textCursor();end.movePosition(QTextCursor::End);end.insertBlock();rich->setTextCursor(end);rich->insertTable(4,5);auto table=rich->activeTable();table->cellAt(0,0).firstCursorPosition().insertText(QStringLiteral("项目"));table->cellAt(0,1).firstCursorPosition().insertText(QStringLiteral("说明"));rich->selectCells(table,0,0,1,1);rich->setSelectedRowHeight(48);QTest::qWait(120);QVERIFY(window.saveCurrent());
    QDir().mkpath(QStringLiteral("test-results"));window.grab().save(QStringLiteral("test-results/native-window.png"));
    auto closing=window.current();const auto closingPath=closing->path;closing->rich->insertPlainText(QStringLiteral("close flush"));
    QMetaObject::invokeMethod(window.tabWidget(),"tabCloseRequested",Qt::DirectConnection,Q_ARG(int,0));QTest::qWait(1000);QVERIFY(Storage::read(closingPath).contains("close flush"));
}
void NativeTests::legacyAndInput() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(1000,650);editor.show();
    const QString legacy=QStringLiteral("<table data-col-widths=\"80,220\"><tr data-row-height=\"70\"><td>A</td><td>B</td></tr><tr><td>C</td><td>D</td></tr></table>");
    editor.loadContent(legacy,dir.filePath(QStringLiteral("legacy.md")),true);const auto frames=editor.document()->rootFrame()->childFrames();QVERIFY(!frames.isEmpty());auto table=qobject_cast<QTextTable*>(frames.first());QVERIFY(table);QCOMPARE(table->format().columnWidthConstraints()[0].rawValue(),80.0);QVERIFY(editor.cellRectangle(table,0,0).height()>=65);
    editor.loadContent(QString(),dir.filePath(QStringLiteral("input.html")),false);QInputMethodEvent commit;commit.setCommitString(QStringLiteral("第一行"));QApplication::sendEvent(&editor,&commit);QTest::keyClick(&editor,Qt::Key_Return);QInputMethodEvent second;second.setCommitString(QStringLiteral("第二行"));QApplication::sendEvent(&editor,&second);QCOMPARE(editor.toPlainText(),QStringLiteral("第一行\n第二行"));
    QCOMPARE(editor.document()->begin().blockFormat().topMargin(),editor.document()->begin().next().blockFormat().topMargin());QCOMPARE(editor.document()->begin().blockFormat().bottomMargin(),editor.document()->begin().next().blockFormat().bottomMargin());
    QImage image(200,100,QImage::Format_ARGB32);image.fill(Qt::green);image.setDevicePixelRatio(2);editor.insertLocalImage(image);QCOMPARE(editor.imageWidth(),100);editor.setImageWidth(150);
    NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.resize(1000,650);reopened.show();reopened.loadContent(editor.serialized(),dir.filePath(QStringLiteral("input.html")),false);auto cursor=reopened.textCursor();cursor.movePosition(QTextCursor::End);cursor.movePosition(QTextCursor::PreviousCharacter);reopened.setTextCursor(cursor);QApplication::processEvents();
    const auto rect=reopened.cursorRect(cursor);QTest::mouseClick(reopened.viewport(),Qt::LeftButton,Qt::NoModifier,rect.center());reopened.restoreImageSize();QCOMPARE(reopened.imageWidth(),100);
}
void NativeTests::tableVerticalAlignment() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(1000,650);editor.show();
    editor.loadContent(QString(),dir.filePath(QStringLiteral("vertical.html")),false);editor.insertTable(2,3);auto target=editor.activeTable();
    for(int r=0;r<2;++r)for(int c=0;c<3;++c)target->cellAt(r,c).firstCursorPosition().insertText(QStringLiteral("对齐 %1").arg(c+1));
    editor.selectTable();editor.setSelectedRowHeight(100);
    auto y=[&](int c){return editor.cursorRect(target->cellAt(0,c).firstCursorPosition()).top();};
    const int top=y(0);
    editor.selectCells(target,0,1,0,1);editor.verticalAlignCells(QTextCharFormat::AlignMiddle);
    editor.selectCells(target,0,2,0,2);editor.verticalAlignCells(QTextCharFormat::AlignBottom);
    QApplication::processEvents();
    QVERIFY2(y(1)>top+20,"Middle alignment must visibly move the text, not just set a format property");
    QVERIFY2(y(2)>y(1)+20,"Bottom alignment must visibly move the text below the middle");
    QVERIFY(std::abs(editor.cellRectangle(target,0,0).top()-editor.cellRectangle(target,0,2).top())<2);
    const int middle=y(1),bottom=y(2);
    editor.selectCells(target,0,0,0,2);editor.verticalAlignCells(QTextCharFormat::AlignMiddle);QVERIFY(std::abs(y(0)-y(2))<=1);
    editor.undo();QCOMPARE(y(0),top);QCOMPARE(y(1),middle);QCOMPARE(y(2),bottom);
    editor.selectCells(target,0,0,0,2);editor.setSelectedRowHeight(140);QVERIFY(y(1)>middle+15);QVERIFY(y(2)>bottom+30);
    const QString html=editor.serialized();NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.resize(1000,650);reopened.show();reopened.loadContent(html,dir.filePath(QStringLiteral("vertical.html")),false);
    auto restored=qobject_cast<QTextTable*>(reopened.document()->rootFrame()->childFrames().first());QVERIFY(restored);
    const int a=reopened.cursorRect(restored->cellAt(0,0).firstCursorPosition()).top(),b=reopened.cursorRect(restored->cellAt(0,1).firstCursorPosition()).top(),c=reopened.cursorRect(restored->cellAt(0,2).firstCursorPosition()).top();QVERIFY(b>a+35);QVERIFY(c>b+35);
    QDir().mkpath(QStringLiteral("test-results"));reopened.grab().save(QStringLiteral("test-results/native-vertical-alignment.png"));
}
void NativeTests::markdownStorage() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/case-XXXXXX")));Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(1000,650);editor.show();
    const QString path=dir.filePath(QStringLiteral("note.md"));editor.loadMarkdown(QString(),path);
    const QString original=QStringLiteral("第一行\n\n第三行  \n   缩进\n<tag> & [x] **字面符号**\n");editor.setPlainText(original);
    const auto md=editor.markdown();QFile diagnostic(QStringLiteral("test-results/markdown-sample.md"));if(diagnostic.open(QIODevice::WriteOnly))diagnostic.write(md.toUtf8());
    NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.loadMarkdown(md,path,editor.layout());QCOMPARE(reopened.toPlainText(),original);
    editor.clear();editor.insertTable(4,5);auto table=editor.activeTable();table->cellAt(0,0).firstCursorPosition().insertText(QStringLiteral("标题"));table->cellAt(1,0).firstCursorPosition().insertText(QStringLiteral("内容"));editor.selectTable();editor.setSelectedRowHeight(90);editor.setSelectedColumnWidth(100);editor.verticalAlignCells(QTextCharFormat::AlignMiddle);editor.alignCells(Qt::AlignHCenter);
    auto end=editor.textCursor();end.movePosition(QTextCursor::End);editor.setTextCursor(end);QImage image(120,60,QImage::Format_ARGB32);image.fill(Qt::blue);editor.insertLocalImage(image);editor.setImageWidth(240);
    auto bytes=editor.markdown().toUtf8();QVERIFY(!bytes.contains("<p"));Storage::Snapshot disk,layoutDisk;QString error;QVERIFY(Storage::saveMarkdown(path,bytes,editor.layout(),disk,layoutDisk,&error));
    reopened.loadMarkdown(QString::fromUtf8(Storage::read(path)),path,Storage::readLayout(path,bytes));auto frames=reopened.document()->rootFrame()->childFrames();QVERIFY(!frames.isEmpty());auto restored=qobject_cast<QTextTable*>(frames.first());QVERIFY(restored);QCOMPARE(restored->rows(),4);QCOMPARE(restored->columns(),5);QCOMPARE(restored->format().columnWidthConstraints()[0].rawValue(),100.0);QCOMPARE(restored->cellAt(1,0).firstCursorPosition().blockFormat().alignment(),Qt::AlignHCenter);QVERIFY(restored->cellAt(1,0).format().verticalAlignment()==QTextCharFormat::AlignMiddle);
    int imageCount=0;for(auto b=reopened.document()->begin();b.isValid();b=b.next())for(auto it=b.begin();!it.atEnd();++it){auto fragment=it.fragment();if(fragment.charFormat().isImageFormat()){++imageCount;QCOMPARE(fragment.charFormat().toImageFormat().width(),240.0);}}
    QCOMPARE(imageCount,1);QVERIFY(Storage::readLayout(path,bytes+"external edit").isEmpty());
    const auto baseline=reopened.toPlainText();
    for(int pass=0;pass<4;++pass){const auto next=reopened.markdown();QFile debug(QStringLiteral("test-results/md-cycle-%1.md").arg(pass));if(debug.open(QIODevice::WriteOnly))debug.write(next.toUtf8());const auto meta=reopened.layout();reopened.loadMarkdown(next,path,meta);QCOMPARE(reopened.toPlainText(),baseline);}
    MainWindow window(dir.path(),true);QVERIFY(window.openFile(path));QVERIFY(window.current()->path==path);window.current()->rich->insertPlainText(QStringLiteral("继续"));QVERIFY(window.saveCurrent());
    const QString large=dir.filePath(QStringLiteral("large.md"));Storage::Snapshot largeDisk;QByteArray payload(1100000,'x');QVERIFY(Storage::save(large,payload,largeDisk,&error));QVERIFY(window.openFile(large));QVERIFY(window.current()->plain);QVERIFY(window.current()->markdownSource);
}
void NativeTests::wordExport() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/word-XXXXXX")));
    Storage::useWorkspace(dir.path());NoteEditor editor;editor.libraryRoot=dir.path();
    editor.loadContent(QString(),dir.filePath(QStringLiteral("word.md")),false);
    editor.insertPlainText(QStringLiteral("中文图文导出 <测试> & 空格  保留"));
    auto cursor=editor.textCursor();cursor.insertBlock();QTextCharFormat bold;bold.setFontWeight(QFont::Bold);cursor.insertText(QStringLiteral("粗体"),bold);cursor.insertBlock();editor.setTextCursor(cursor);
    editor.insertTable(4,5);auto table=editor.textCursor().currentTable();QVERIFY(table);
    table->cellAt(0,0).firstCursorPosition().insertText(QStringLiteral("项目"));table->cellAt(1,1).firstCursorPosition().insertText(QStringLiteral("单元格"));
    editor.selectTable();editor.alignCells(Qt::AlignHCenter);editor.setSelectedRowHeight(70);editor.verticalAlignCells(QTextCharFormat::AlignMiddle);
    cursor=editor.textCursor();cursor.setPosition(table->lastPosition()+1);cursor.insertBlock();editor.setTextCursor(cursor);
    QImage image(120,60,QImage::Format_RGB32);image.fill(Qt::blue);editor.insertLocalImage(image);editor.setImageWidth(180);
    cursor=editor.textCursor();cursor.movePosition(QTextCursor::End);cursor.insertBlock();QTextListFormat lf;lf.setStyle(QTextListFormat::ListDecimal);cursor.createList(lf);cursor.insertText(QStringLiteral("第一项"));cursor.insertBlock();cursor.insertText(QStringLiteral("第二项"));
    const auto before=editor.toPlainText();const bool modified=editor.document()->isModified();QString error;
    const QString path=dir.filePath(QStringLiteral("export.docx"));
    QVERIFY2(WordExport::save(editor.document(),path,&error),qPrintable(error));
    QCOMPARE(editor.toPlainText(),before);QCOMPARE(editor.document()->isModified(),modified);
    const auto bytes=Storage::read(path);QVERIFY(bytes.startsWith("PK\x03\x04"));QVERIFY(bytes.contains("word/media/image1.png"));QVERIFY(bytes.contains("w:vAlign w:val=\"center\""));QVERIFY(bytes.contains("w:trHeight w:val=\"1050\""));QVERIFY(bytes.contains("cx=\"1714500\""));QVERIFY(bytes.contains("word/numbering.xml"));
    QDir().mkpath(QStringLiteral("test-results"));const QString fixture=QDir::current().filePath(QStringLiteral("test-results/word-export.docx"));Storage::useWorkspace(QDir::currentPath());QVERIFY(WordExport::save(editor.document(),fixture,&error));
    Storage::useWorkspace(dir.path());const auto outside=QDir::current().filePath(QStringLiteral("test-results/blocked.docx"));QVERIFY(!WordExport::save(editor.document(),outside,&error));QVERIFY(!QFileInfo::exists(outside));
    auto fragment=editor.document()->begin();while(fragment.isValid()){bool found=false;for(auto it=fragment.begin();!it.atEnd();++it){if(it.fragment().charFormat().isImageFormat()){QTextCursor c(editor.document());c.setPosition(it.fragment().position());c.setPosition(c.position()+1,QTextCursor::KeepAnchor);QTextImageFormat f;f.setName(QStringLiteral("missing.png"));c.setCharFormat(f);found=true;break;}}if(found)break;fragment=fragment.next();}
    const auto hash=Storage::snapshot(path).hash;QVERIFY(!WordExport::save(editor.document(),path,&error));QCOMPARE(Storage::snapshot(path).hash,hash);
    QTextDocument plain;plain.setPlainText(QStringLiteral("文本\t制表符\n\n最后一行"));QVERIFY(WordExport::save(&plain,dir.filePath(QStringLiteral("plain.docx")),&error));
    QString large;for(int i=0;i<9383;++i)large+=QStringLiteral("%1 工作记录 中文 空格  <符号>\n").arg(i);
    plain.setPlainText(large);QElapsedTimer timer;timer.start();QVERIFY(WordExport::save(&plain,dir.filePath(QStringLiteral("large.docx")),&error));
    qInfo()<<"WORD_EXPORT lines=9383 ms="<<timer.elapsed();QVERIFY(timer.elapsed()<3000);
    MainWindow window(dir.path(),true);window.newNote(false,false);auto note=window.current();QVERIFY(note&&note->rich);note->rich->insertPlainText(QStringLiteral("尚未保存的正文"));
    const auto notePath=note->path;const auto originalDisk=Storage::snapshot(notePath).hash;
    QAction *exportAction=nullptr;for(auto action:window.findChildren<QAction*>())if(action->text().contains(QStringLiteral("导出 Word"))){exportAction=action;break;}QVERIFY(exportAction);
    QTimer dialogs;connect(&dialogs,&QTimer::timeout,&window,[]{auto dialog=QApplication::activeModalWidget();if(!dialog)return;if(auto msg=qobject_cast<QMessageBox*>(dialog)){msg->accept();return;}if(auto box=dialog->findChild<QDialogButtonBox*>())box->button(QDialogButtonBox::Ok)->click();});dialogs.start(30);exportAction->trigger();dialogs.stop();
    QVERIFY(QFileInfo::exists(QDir(QFileInfo(notePath).absolutePath()).filePath(QFileInfo(notePath).completeBaseName()+QStringLiteral(".docx"))));
    QCOMPARE(Storage::snapshot(notePath).hash,originalDisk);QCOMPARE(note->path,notePath);QVERIFY(note->document()->isModified());
    window.resize(1200,760);window.show();QTest::qWait(40);window.grab().save(QStringLiteral("test-results/word-export-menu.png"));
}
void NativeTests::findReplace() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/find-XXXXXX")));
    MainWindow window(dir.path(),true);window.show();window.newNote(true,false);
    auto editor=window.current()->plain;editor->setPlainText(QStringLiteral("Fire fire fireman\n火灾 火灾\nitem12 item34"));editor->moveCursor(QTextCursor::Start);
    FindDialog dialog(&window);dialog.openPage(true);
    auto query=dialog.findChild<QComboBox*>(QStringLiteral("findText"));auto replacement=dialog.findChild<QComboBox*>(QStringLiteral("replaceText"));auto mode=dialog.findChild<QComboBox*>(QStringLiteral("searchMode"));
    auto button=[&](const char *name){auto b=dialog.findChild<QPushButton*>(QString::fromLatin1(name));QVERIFY(b);b->click();};
    auto box=[&](const char *name){return dialog.findChild<QCheckBox*>(QString::fromLatin1(name));};
    query->setEditText(QStringLiteral("fire"));button("countMatches");QVERIFY(dialog.findChild<QLabel*>(QStringLiteral("findStatus"))->text().contains(QStringLiteral("3 处匹配")));dialog.next();QCOMPARE(editor->textCursor().selectionStart(),0);dialog.next();QCOMPARE(editor->textCursor().selectionStart(),5);
    box("wholeWord")->setChecked(true);dialog.next();QCOMPARE(editor->textCursor().selectionStart(),0);
    box("matchCase")->setChecked(true);dialog.next();QCOMPARE(editor->textCursor().selectionStart(),5);
    box("wrapSearch")->setChecked(false);dialog.next();QCOMPARE(editor->textCursor().selectionStart(),5);
    replacement->setEditText(QStringLiteral("flame"));button("replaceOne");QVERIFY(editor->toPlainText().startsWith(QStringLiteral("Fire flame fireman")));editor->undo();
    box("matchCase")->setChecked(false);replacement->setEditText(QStringLiteral("替换"));button("replaceAll");QVERIFY(editor->toPlainText().startsWith(QStringLiteral("替换 替换 fireman")));editor->undo();QVERIFY(editor->toPlainText().startsWith(QStringLiteral("Fire fire fireman")));
    box("wholeWord")->setChecked(false);mode->setCurrentIndex(2);query->setEditText(QStringLiteral("item(\\d+)"));replacement->setEditText(QStringLiteral("编号$1"));button("replaceAll");QVERIFY(editor->toPlainText().endsWith(QStringLiteral("编号12 编号34")));editor->undo();
    query->setEditText(QStringLiteral("["));const auto unchanged=editor->toPlainText();button("replaceAll");QCOMPARE(editor->toPlainText(),unchanged);
    mode->setCurrentIndex(1);query->setEditText(QStringLiteral("\\n"));replacement->setEditText(QStringLiteral("\\t"));button("replaceAll");QVERIFY(editor->toPlainText().contains(u'\t'));editor->undo();QCOMPARE(editor->toPlainText(),unchanged);
    // A scoped replacement cannot touch identical text outside the captured range.
    auto cursor=editor->textCursor();cursor.setPosition(0);cursor.setPosition(4,QTextCursor::KeepAnchor);editor->setTextCursor(cursor);dialog.openPage(true);box("selectionOnly")->setChecked(true);
    mode->setCurrentIndex(0);query->setEditText(QStringLiteral("Fire"));replacement->setEditText(QStringLiteral("ONE"));button("replaceAll");QVERIFY(editor->toPlainText().startsWith(QStringLiteral("ONE fire fireman")));editor->undo();
    // Zero-width regular expressions terminate, insert at every match, and undo in one step.
    box("selectionOnly")->setChecked(false);mode->setCurrentIndex(2);query->setEditText(QStringLiteral("^"));replacement->setEditText(QStringLiteral(">"));button("replaceAll");QVERIFY(editor->toPlainText().startsWith(u'>'));QVERIFY(editor->toPlainText().contains(QStringLiteral("\n>")));editor->undo();QCOMPARE(editor->toPlainText(),unchanged);
    // Search positions inside tables use QTextDocument offsets, preserving cells and images.
    dialog.hide();window.newNote(false,false);auto rich=window.current()->rich;rich->insertPlainText(QStringLiteral("火灾\n"));rich->insertTable(2,2);auto table=rich->textCursor().currentTable();QVERIFY(table);
    auto cell=table->cellAt(1,1).firstCursorPosition();cell.insertText(QStringLiteral("火灾"));const int position=table->cellAt(1,1).firstCursorPosition().position();
    rich->moveCursor(QTextCursor::Start);dialog.openPage(true);mode->setCurrentIndex(0);query->setEditText(QStringLiteral("火灾"));replacement->setEditText(QStringLiteral("安全"));dialog.next();dialog.next();QCOMPARE(rich->textCursor().selectionStart(),position);
    button("replaceAll");QCOMPARE(table->rows(),2);QCOMPARE(table->columns(),2);QVERIFY(rich->toPlainText().contains(QStringLiteral("安全")));rich->undo();QVERIFY(rich->toPlainText().contains(QStringLiteral("火灾")));
    QImage picture(30,20,QImage::Format_RGB32);picture.fill(Qt::green);rich->document()->addResource(QTextDocument::ImageResource,QUrl(QStringLiteral("find-test.png")),picture);rich->moveCursor(QTextCursor::End);rich->textCursor().insertImage(QStringLiteral("find-test.png"));
    const int imageCount=rich->document()->toRawText().count(QChar(0xfffc));QCOMPARE(imageCount,1);
    mode->setCurrentIndex(2);query->setEditText(QStringLiteral("."));replacement->setEditText(QStringLiteral("X"));button("replaceAll");QCOMPARE(rich->document()->toRawText().count(QChar(0xfffc)),imageCount);QCOMPARE(table->rows(),2);QCOMPARE(table->columns(),2);rich->undo();mode->setCurrentIndex(0);
    // Exercise a realistic large log without rebuilding the editor's document.
    window.newNote(true,false);editor=window.current()->plain;QString log;for(int i=0;i<9383;++i)log+=QStringLiteral("工作记录 fire %1\n").arg(i);editor->setPlainText(log);
    dialog.openPage(true);query->setEditText(QStringLiteral("fire"));replacement->setEditText(QStringLiteral("done"));QElapsedTimer timer;timer.start();button("replaceAll");QVERIFY(timer.elapsed()<3000);QCOMPARE(editor->toPlainText().count(QStringLiteral("done")),9383);editor->undo();QCOMPARE(editor->toPlainText(),log);
    QDir().mkpath(QStringLiteral("test-results"));dialog.grab().save(QStringLiteral("test-results/find-replace.png"));
}
void NativeTests::saveInWorkspace() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/TXT-XXXXXX")));
    QVERIFY(dir.isValid());
    const auto child=dir.filePath(QStringLiteral("1-资料"));
    QVERIFY(QDir().mkpath(QDir(child).filePath(QStringLiteral("笔记"))));
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("2-项目"))));
    QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("3-学习"))));
    MainWindow window(dir.path(),true);window.show();
    auto sidebar=window.findChild<QTreeView*>(QStringLiteral("fileTree"));QVERIFY(sidebar);
    auto files=qobject_cast<QFileSystemModel*>(sidebar->model());QVERIFY(files);
    QTRY_VERIFY(files->index(child).isValid());
    for(bool plain:{false,true}){
        sidebar->setCurrentIndex(files->index(child));
        window.newNote(plain);
        auto note=window.current();QVERIFY(note&&note->draft);
        const auto filename=QFileInfo(note->path).fileName();
        const auto name=QStringLiteral("工作日志.md");
        QTimer::singleShot(100,&window,[&]{
            auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});
            auto tree=dialog->findChild<QTreeView*>();QVERIFY(tree);
            auto model=qobject_cast<QFileSystemModel*>(tree->model());QVERIFY(model);
            auto path=dialog->findChild<QLineEdit*>();QVERIFY(path);
            QCOMPARE(path->text(),dir.filePath(filename));
            QCOMPARE(model->filePath(tree->rootIndex()),dir.path());
            QTRY_VERIFY(!tree->visualRect(model->index(child)).isEmpty());
            const auto internal=model->index(dir.filePath(QStringLiteral(".nodepad")));
            QVERIFY(!internal.isValid()||tree->isRowHidden(internal.row(),tree->rootIndex()));
            if(!plain){
                dialog->grab().save(QStringLiteral("test-results/save-workspace.png"));
                path->setText(dir.filePath(name));
                auto clickFolder=[&]{QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,tree->visualRect(model->index(child)).center());};
                clickFolder();
                QCOMPARE(path->text(),QDir(child).filePath(name));
                QCOMPARE(model->filePath(tree->rootIndex()),child);
                QTRY_VERIFY(!tree->visualRect(model->index(QDir(child).filePath(QStringLiteral("笔记")))).isEmpty());
                auto clickButton=[&](const QString &text){
                    for(auto button:dialog->findChildren<QPushButton*>())
                        if(button->text()==text){button->click();return;}
                };
                clickButton(QStringLiteral("上一级"));
                QCOMPARE(model->filePath(tree->rootIndex()),dir.path());
                path->selectAll();
                path->insert(QDir(child).filePath(name));
                QCOMPARE(model->filePath(tree->rootIndex()),child);
                clickButton(QStringLiteral("工作区根目录"));
                QCOMPARE(model->filePath(tree->rootIndex()),dir.path());
                QTRY_VERIFY(!tree->visualRect(model->index(child)).isEmpty());
                QCOMPARE(path->text(),dir.filePath(name));
                clickFolder();path->setText(name);
            }
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        QVERIFY(window.saveCurrent());QVERIFY(!note->draft);
        QCOMPARE(note->path,plain?dir.filePath(filename):QDir(child).filePath(name));
        QVERIFY(QFileInfo::exists(note->path));
        QVERIFY(window.saveCurrent());
    }
}
void NativeTests::temporaryFiles() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/drafts-XXXXXX")));
    QString plainPath,richPath;
    {
        MainWindow window(dir.path(),false);window.show();window.newNote(true);
        auto note=window.current();QVERIFY(note->draft);plainPath=note->path;note->plain->insertPlainText(QStringLiteral("重启电脑仍保留的临时文字"));
        QTest::qWait(1100);QVERIFY(Storage::read(plainPath).contains(QStringLiteral("临时文字").toUtf8()));QVERIFY(window.tabWidget()->tabText(0).contains(QStringLiteral("临时")));
        window.newNote(false);note=window.current();richPath=note->path;note->rich->insertPlainText(QStringLiteral("临时图文"));note->rich->insertTable(2,3);
        QImage image(80,40,QImage::Format_RGB32);image.fill(Qt::red);auto cursor=note->rich->textCursor();cursor.movePosition(QTextCursor::End);note->rich->setTextCursor(cursor);note->rich->insertLocalImage(image);
        window.close();
    }
    QVERIFY(QDir(dir.path()).entryList({QStringLiteral("*.md"),QStringLiteral("*.txt")},QDir::Files).isEmpty());
    {
        MainWindow window(dir.path(),false);window.show();QCOMPARE(window.tabWidget()->count(),2);
        window.tabWidget()->setCurrentIndex(0);QVERIFY(window.current()->draft);QVERIFY(window.current()->plain->toPlainText().contains(QStringLiteral("临时文字")));
        window.tabWidget()->setCurrentIndex(1);auto note=window.current();QVERIFY(note->draft);QVERIFY(note->rich->toPlainText().contains(QStringLiteral("临时图文")));QCOMPARE(note->rich->document()->toRawText().count(QChar(0xfffc)),1);
        const auto destination=dir.filePath(QStringLiteral("正式图文.md"));
        QTimer::singleShot(40,[&]{auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(dialog){dialog->findChild<QLineEdit*>()->setText(destination);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();}});
        QVERIFY(window.saveCurrent());QVERIFY(!note->draft);QCOMPARE(note->path,destination);QVERIFY(!QFileInfo::exists(richPath));QVERIFY(QFileInfo::exists(destination));QVERIFY(!window.tabWidget()->tabText(1).contains(QStringLiteral("临时")));
        NoteEditor reopened;reopened.libraryRoot=dir.path();const auto bytes=Storage::read(destination);reopened.loadMarkdown(QString::fromUtf8(bytes),destination,Storage::readLayout(destination,bytes));
        QCOMPARE(reopened.document()->toRawText().count(QChar(0xfffc)),1);
        for(auto block=reopened.document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it)if(it.fragment().charFormat().isImageFormat())QVERIFY(!qvariant_cast<QImage>(reopened.document()->resource(QTextDocument::ImageResource,QUrl(it.fragment().charFormat().toImageFormat().name()))).isNull());
        window.resize(1200,760);QTest::qWait(60);window.grab().save(QStringLiteral("test-results/style-rich.png"));
        const int before=window.tabWidget()->count();QTest::mouseDClick(window.tabWidget(),Qt::LeftButton,Qt::NoModifier,QPoint(window.tabWidget()->width()-15,12));QCOMPARE(window.tabWidget()->count(),before+1);QVERIFY(window.current()->draft);
        window.resize(1200,760);QTest::qWait(50);window.grab().save(QStringLiteral("test-results/temporary-tabs.png"));window.close();
    }
    {
        MainWindow window(dir.path(),false);QCOMPARE(window.tabWidget()->count(),3);QVERIFY(QFileInfo::exists(plainPath));
        window.tabWidget()->setCurrentIndex(0);auto note=window.current();QVERIFY(note->draft);note->plain->insertPlainText(QStringLiteral("异常退出前"));QTest::qWait(1100);
        // Destructor without closeEvent represents a process ending after its recovery write.
    }
    {MainWindow window(dir.path(),false);window.tabWidget()->setCurrentIndex(0);QVERIFY(window.current()->plain->toPlainText().contains(QStringLiteral("异常退出前")));
     window.newNote(true);const auto discardPath=window.current()->path;const int count=window.tabWidget()->count();
     QTimer::singleShot(40,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->button(QMessageBox::Cancel)->click();});QTest::mouseClick(window.tabWidget()->tabBar()->tabButton(count-1,QTabBar::RightSide),Qt::LeftButton);QCOMPARE(window.tabWidget()->count(),count);QVERIFY(QFileInfo::exists(discardPath));
     QTimer::singleShot(40,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->button(QMessageBox::Discard)->click();});window.tabWidget()->tabCloseRequested(count-1);QCOMPARE(window.tabWidget()->count(),count-1);QVERIFY(!QFileInfo::exists(discardPath));window.close();}
}
void NativeTests::fileMovesAndMenus() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/move-XXXXXX")));
    QDir().mkpath(dir.filePath(QStringLiteral("target folder")));MainWindow window(dir.path(),true);window.show();window.newNote(false,false);
    auto note=window.current();note->rich->insertPlainText(QStringLiteral("图文移动"));note->rich->insertTable(2,2);QImage image(80,40,QImage::Format_RGB32);image.fill(Qt::blue);auto cursor=note->rich->textCursor();cursor.movePosition(QTextCursor::End);note->rich->setTextCursor(cursor);note->rich->insertLocalImage(image);QVERIFY(window.saveCurrent());
    const auto source=note->path;const auto folder=dir.filePath(QStringLiteral("target folder"));QVERIFY(window.moveFile(source,folder));const auto target=QDir(folder).filePath(QFileInfo(source).fileName());QCOMPARE(note->path,target);QVERIFY(!QFileInfo::exists(source));QVERIFY(QFileInfo::exists(Storage::layoutPath(target)));
    for(auto block=note->document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it)if(it.fragment().charFormat().isImageFormat()){const auto name=it.fragment().charFormat().toImageFormat().name();const auto path=note->document()->baseUrl().resolved(QUrl(name)).toLocalFile();QVERIFY(QFileInfo::exists(path));}
    note->rich->insertPlainText(QStringLiteral("移动后继续编辑"));QVERIFY(window.saveCurrent());QVERIFY(window.moveFile(target,dir.path()));QVERIFY(QFileInfo::exists(source));
    window.newNote(true,false);auto plain=window.current();plain->plain->insertPlainText(QStringLiteral("文字拖动后保存"));const auto plainSource=plain->path;QVERIFY(window.moveFile(plainSource,folder));QCOMPARE(plain->plain->toPlainText(),QStringLiteral("文字拖动后保存"));QVERIFY(!QFileInfo::exists(plainSource));
    auto model=window.findChild<QFileSystemModel*>();auto tree=window.findChild<QTreeView*>(QStringLiteral("fileTree"));QVERIFY(model&&tree);QTRY_VERIFY(model->index(source).isValid());tree->setCurrentIndex(model->index(source));tree->scrollTo(model->index(source));
    QTimer::singleShot(50,[]{if(auto menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){for(auto action:menu->actions())if(action->text()==QStringLiteral("复制完整路径")){menu->setActiveAction(action);QTest::keyClick(menu,Qt::Key_Return);break;}}});
    tree->customContextMenuRequested(tree->visualRect(model->index(source)).center());QCOMPARE(QApplication::clipboard()->text(),QDir::toNativeSeparators(source));
    // Move an unopened note too; code examples must not be rewritten as image links.
    QDir().mkpath(dir.filePath(QStringLiteral("assets")));const auto loose=dir.filePath(QStringLiteral("loose.md"));const auto asset=dir.filePath(QStringLiteral("assets/loose.png"));QVERIFY(image.save(asset));
    const QByteArray looseBody("# Title\n![image](assets/loose.png)\n```nodepad-plain\n![literal](sample.png)\n```\n");Storage::Snapshot looseDisk;QString error;QVERIFY(Storage::save(loose,looseBody,looseDisk,&error));const int tabCount=window.tabWidget()->count();QVERIFY(window.moveFile(loose,folder));QCOMPARE(window.tabWidget()->count(),tabCount);const auto movedBody=Storage::read(QDir(folder).filePath(QStringLiteral("loose.md")));QVERIFY(movedBody.contains("../assets/loose.png"));QVERIFY(movedBody.contains("![literal](sample.png)"));
    // The move operation must not overwrite an existing file or cross the workspace boundary.
    const auto occupied=QDir(folder).filePath(QFileInfo(source).fileName());QFile existing(occupied);QVERIFY(existing.open(QIODevice::WriteOnly));existing.write("keep");existing.close();
    QTimer::singleShot(40,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->accept();});QVERIFY(!window.moveFile(source,folder));QCOMPARE(Storage::read(occupied),QByteArray("keep"));QVERIFY(QFileInfo::exists(source));
    QTimer::singleShot(40,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->accept();});QVERIFY(!window.moveFile(source,QFileInfo(dir.path()).absolutePath()));QVERIFY(QFileInfo::exists(source));
}
void NativeTests::deleteFilesAndFolders() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/delete-XXXXXX")));
    MainWindow window(dir.path(),true);window.show();window.newNote(false,false);auto note=window.current();const auto source=note->path;note->rich->insertPlainText(QStringLiteral("删除前保存的内容"));note->rich->insertTable(2,2);
    window.newNote(true,false);const auto other=window.current();const auto otherPath=other->path;
    const auto confirm=[](QMessageBox::StandardButton button){QTimer::singleShot(40,[button]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->button(button)->click();});};
    confirm(QMessageBox::No);QVERIFY(!window.trashPath(source));QVERIFY(QFileInfo::exists(source));QCOMPARE(window.tabWidget()->count(),2);
    auto tree=window.findChild<QTreeView*>(QStringLiteral("fileTree"));auto model=window.findChild<QFileSystemModel*>();QTRY_VERIFY(model->index(source).isValid());tree->scrollTo(model->index(source));
    // Choose the context menu item for a file that is not the active tab.
    QTimer::singleShot(50,[]{if(auto menu=qobject_cast<QMenu*>(QApplication::activePopupWidget())){menu->grab().save(QStringLiteral("test-results/delete-menu.png"));for(auto action:menu->actions())if(action->objectName()==QStringLiteral("deleteFile")){menu->setActiveAction(action);QTest::keyClick(menu,Qt::Key_Return);break;}}});
    QTimer::singleShot(130,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->button(QMessageBox::Yes)->click();});
    tree->customContextMenuRequested(tree->visualRect(model->index(source)).center());
    QVERIFY(!QFileInfo::exists(source));QVERIFY(!QFileInfo::exists(Storage::layoutPath(source)));QCOMPARE(window.tabWidget()->count(),1);QCOMPARE(window.current(),other);QVERIFY(QFileInfo::exists(otherPath));
    const auto trash=dir.filePath(QStringLiteral(".nodepad/trash"));auto entries=QDir(trash).entryList(QDir::Dirs|QDir::NoDotAndDotDot);QCOMPARE(entries.size(),1);
    const auto entry=QDir(trash).filePath(entries.first());const auto payload=QDir(entry).filePath(QFileInfo(source).fileName());QVERIFY(Storage::read(payload).contains(QStringLiteral("删除前保存").toUtf8()));QVERIFY(QFileInfo::exists(Storage::layoutPath(payload)));
    const auto metadata=QJsonDocument::fromJson(Storage::read(QDir(entry).filePath(QStringLiteral(".recovery.json")))).object();QCOMPARE(metadata.value(QStringLiteral("originalPath")).toString(),source);
    // Recovering at the recorded path restores the body and layout without transformation.
    QVERIFY(QFile::rename(payload,source));QVERIFY(QFile::rename(Storage::layoutPath(payload),Storage::layoutPath(source)));QVERIFY(window.openFile(source));QVERIFY(window.current()->rich->toPlainText().contains(QStringLiteral("删除前保存")));
    const auto folder=dir.filePath(QStringLiteral("folder"));QDir().mkpath(folder);const auto nested=QDir(folder).filePath(QStringLiteral("nested.txt"));QFile file(nested);QVERIFY(file.open(QIODevice::WriteOnly));file.write("nested");file.close();QVERIFY(window.openFile(nested));window.current()->plain->insertPlainText(QStringLiteral("最新修改"));
    confirm(QMessageBox::Yes);QVERIFY(window.trashPath(folder));QVERIFY(!QFileInfo::exists(folder));QCOMPARE(window.tabWidget()->count(),2);
    bool preserved=false;for(const auto &name:QDir(trash).entryList(QDir::Dirs|QDir::NoDotAndDotDot)){const auto candidate=QDir(trash).filePath(name+QStringLiteral("/folder/nested.txt"));if(QFileInfo::exists(candidate)){QVERIFY(Storage::read(candidate).contains(QStringLiteral("最新修改").toUtf8()));preserved=true;}}QVERIFY(preserved);
    for(const auto &blocked:{dir.path(),dir.filePath(QStringLiteral(".nodepad"))}){QTimer::singleShot(40,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->accept();});QVERIFY(!window.trashPath(blocked));QVERIFY(QFileInfo::exists(blocked));}
}
void NativeTests::organizeAuxiliaryFolders() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/organize-XXXXXX")));
    Storage::useWorkspace(dir.path());const auto legacyAssets=dir.filePath(QStringLiteral("assets"));const auto folder=dir.filePath(QStringLiteral("notes"));
    QDir().mkpath(legacyAssets);QDir().mkpath(folder);QDir().mkpath(dir.filePath(QStringLiteral("notes/.shiye-backup")));QDir().mkpath(dir.filePath(QStringLiteral(".shiye-trash/old-entry")));
    QImage image(80,40,QImage::Format_RGB32);image.fill(Qt::red);QVERIFY(image.save(QDir(legacyAssets).filePath(QStringLiteral("pic.png"))));
    const auto write=[](const QString &path,const QByteArray &bytes){QFile file(path);return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();};
    QVERIFY(write(dir.filePath(QStringLiteral("notes/.shiye-backup/old.txt.previous")),QByteArray("old backup")));QVERIFY(write(dir.filePath(QStringLiteral(".shiye-trash/old-entry/deleted.txt")),QByteArray("deleted content")));
    const auto note=QDir(folder).filePath(QStringLiteral("rich.md"));const QByteArray body("| A | B |\n| --- | --- |\n| text | other |\n\n![image](../assets/pic.png)\n\n```nodepad-plain\n![literal](../assets/pic.png)\n```\n");
    NoteEditor rich;rich.libraryRoot=dir.path();rich.loadMarkdown(QString::fromUtf8(body),note);auto cursor=rich.textCursor();cursor.setPosition(1);rich.setTextCursor(cursor);auto table=cursor.currentTable();QVERIFY(table);rich.selectCells(table,0,0,1,1);rich.setSelectedRowHeight(72);const auto layout=rich.layout();
    Storage::Snapshot disk,layoutDisk;QString error;QVERIFY(Storage::saveMarkdown(note,body,layout,disk,layoutDisk,&error));
    QVERIFY(Storage::organizeWorkspace(dir.path(),&error));QVERIFY(!QFileInfo::exists(legacyAssets));QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("notes/.shiye-backup"))));QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral(".shiye-trash"))));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral(".nodepad/assets/pic.png"))));QCOMPARE(Storage::read(dir.filePath(QStringLiteral(".nodepad/backups/notes/old.txt.previous"))),QByteArray("old backup"));QCOMPARE(Storage::read(dir.filePath(QStringLiteral(".nodepad/trash/old-entry/deleted.txt"))),QByteArray("deleted content"));
    const auto migrated=Storage::read(note);QVERIFY(migrated.contains("../.nodepad/assets/pic.png"));QVERIFY(migrated.contains("![literal](../assets/pic.png)"));QCOMPARE(Storage::readLayout(note,migrated),layout);
    const auto hash=Storage::snapshot(note).hash;QVERIFY(Storage::organizeWorkspace(dir.path(),&error));QCOMPARE(Storage::snapshot(note).hash,hash);
    // Even an old backup opened after consolidation can still resolve its legacy image URL.
    NoteEditor old;old.libraryRoot=dir.path();old.loadMarkdown(QString::fromUtf8(body),note);
    bool imageLoaded=false;for(auto block=old.document()->begin();block.isValid();block=block.next())for(auto it=block.begin();!it.atEnd();++it)if(it.fragment().charFormat().isImageFormat()){const auto name=it.fragment().charFormat().toImageFormat().name();QVERIFY(!qvariant_cast<QImage>(old.document()->resource(QTextDocument::ImageResource,QUrl(name))).isNull());imageLoaded=true;}QVERIFY(imageLoaded);QVERIFY(old.markdown().contains(QStringLiteral("../.nodepad/assets/pic.png")));
    // The same backup name from another folder must not overwrite the first folder's history.
    const auto second=dir.filePath(QStringLiteral("another/note.txt"));QDir().mkpath(QFileInfo(second).absolutePath());Storage::Snapshot expected;QVERIFY(Storage::save(second,QByteArray("one"),expected,&error));QVERIFY(Storage::save(second,QByteArray("two"),expected,&error));QCOMPARE(Storage::read(Storage::backupPath(dir.path(),second)),QByteArray("one"));
    // Existing different legacy backups are retained separately when merging on a subsequent run.
    QDir().mkpath(dir.filePath(QStringLiteral("notes/.shiye-backup")));QVERIFY(write(dir.filePath(QStringLiteral("notes/.shiye-backup/old.txt.previous")),QByteArray("different backup")));QVERIFY(Storage::organizeWorkspace(dir.path(),&error));QCOMPARE(Storage::read(dir.filePath(QStringLiteral(".nodepad/backups/notes/old.txt.previous"))),QByteArray("old backup"));QCOMPARE(QDir(dir.filePath(QStringLiteral(".nodepad/backups/notes"))).entryList({QStringLiteral("old.txt.previous.legacy-*")},QDir::Files).size(),1);
}
void NativeTests::compactWorkspace(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/chrome-XXXXXX")));
    const auto path=dir.filePath(QStringLiteral("每日工作记录.md"));
    QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write("# Title\n\nBody\n");f.close();
    {
        MainWindow w(dir.path());w.resize(1300,850);w.show();w.activateWindow();
        QVERIFY(w.openFile(path));auto r=w.current()->rich;QVERIFY(r);r->setFocus();
        QTest::qWait(120);
        auto header=w.menuWidget();auto menus=w.findChild<QMenuBar*>(QStringLiteral("mainMenu"));
        auto tools=w.findChild<QToolBar*>(QStringLiteral("mainTools"));
        auto side=w.findChild<QWidget*>(QStringLiteral("workspaceSidebar"));
        auto tree=w.findChild<QTreeView*>(QStringLiteral("fileTree"));
        QVERIFY(header&&menus&&tools&&side&&tree);
        QTRY_VERIFY(tree->selectionModel()->hasSelection());
        QCOMPARE(menus->actions().size(),5);
        const auto top=[&]{return r->viewport()->mapTo(&w,QPoint()).y();};
        const auto origin=top();const auto h=r->viewport()->height();
        qInfo()<<"Compact editor top and viewport height"<<origin<<h;
        QVERIFY(origin<=82);QVERIFY(h>=735);
        QVERIFY(w.windowTitle().contains(QFileInfo(path).fileName()));
        QVERIFY(menus->geometry().right()<tools->geometry().left());
        QVERIFY(w.findChild<QToolButton*>(QStringLiteral("newNoteButton"))->isVisible());
        auto btn=w.findChild<QToolButton*>(QStringLiteral("numberListButton"));QVERIFY(btn);
        QCOMPARE(btn->toolButtonStyle(),Qt::ToolButtonTextBesideIcon);
        for(auto width:{1000,760,540,1300}){
            w.resize(width,650);QTest::qWait(30);QCOMPARE(w.width(),width);
            QCOMPARE(top(),origin);QVERIFY(menus->geometry().right()<tools->geometry().left());
            if(width==1000)QCOMPARE(btn->toolButtonStyle(),Qt::ToolButtonIconOnly);
            if(width==760){
                auto more=tools->findChild<QToolButton*>(QStringLiteral("qt_toolbar_ext_button"));
                QVERIFY(more&&more->isVisible()&&more->width()>=20);
            }
        }
        w.resize(1300,850);QTest::qWait(40);
        QCOMPARE(btn->toolButtonStyle(),Qt::ToolButtonTextBesideIcon);
        QTest::keyClick(r,Qt::Key_F11);
        QTRY_VERIFY(!header->isVisible());QVERIFY(!side->isVisible());QVERIFY(!w.statusBar()->isVisible());
        QTRY_VERIFY(top()<40);QVERIFY(r->viewport()->height()>h);
        QVERIFY(!r->document()->isModified());
        r->moveCursor(QTextCursor::End);r->insertPlainText(QStringLiteral("focus-save"));
        QTest::keyClick(r,Qt::Key_S,Qt::ControlModifier);
        QVERIFY(Storage::read(path).contains("focus-save"));
        QTest::keyClick(r,Qt::Key_F11);QTRY_VERIFY(header->isVisible());QTRY_COMPARE(top(),origin);
        QVERIFY(side->isVisible());QVERIFY(w.statusBar()->isVisible());
        QTest::keyClick(r,Qt::Key_E,Qt::ControlModifier|Qt::ShiftModifier);QTRY_VERIFY(!side->isVisible());
        QTest::keyClick(r,Qt::Key_F11);QTest::keyClick(r,Qt::Key_F11);QVERIFY(!side->isVisible());
        QTest::keyClick(r,Qt::Key_K,Qt::ControlModifier);QTRY_VERIFY(side->isVisible());
        auto search=w.findChild<QLineEdit*>(QStringLiteral("workspaceSearch"));QTRY_VERIFY(search->hasFocus());
        r->setFocus();
        QTest::keyClick(r,Qt::Key_F,Qt::AltModifier);
        auto file=menus->actions().first()->menu();QTRY_VERIFY(file->isVisible());file->hide();
        w.newNote(true);
        QVERIFY(!tree->selectionModel()->hasSelection());
        w.tabWidget()->setCurrentIndex(0);
        QVERIFY(tree->selectionModel()->hasSelection());
        w.findChild<QSplitter*>()->setSizes({315,980});QTest::qWait(20);QVERIFY(w.close());
    }
    MainWindow restored(dir.path());restored.show();QTest::qWait(80);
    auto side=restored.findChild<QWidget*>(QStringLiteral("workspaceSidebar"));
    QVERIFY(side->isVisible());QVERIFY(qAbs(side->width()-315)<=3);
    restored.close();
}
void NativeTests::tabOverflowList() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/tabs-XXXXXX")));
    MainWindow window(dir.path(),true);window.resize(1000,720);window.show();for(int i=0;i<18;++i)window.newNote(true,false);QTest::qWait(80);
    auto tabs=window.tabWidget();auto bar=tabs->tabBar();auto left=bar->findChild<QToolButton*>(QStringLiteral("scrollTabsLeft"));auto right=bar->findChild<QToolButton*>(QStringLiteral("scrollTabsRight"));QVERIFY(left&&right);QVERIFY(left->isVisible()&&right->isVisible());
    const auto current=tabs->currentWidget();const int initial=bar->tabRect(0).left();QTest::mouseClick(left,Qt::LeftButton);QVERIFY(bar->tabRect(0).left()>initial);QCOMPARE(tabs->currentWidget(),current);const int afterLeft=bar->tabRect(0).left();QTest::mouseClick(right,Qt::LeftButton);QVERIFY(bar->tabRect(0).left()<afterLeft);QCOMPARE(tabs->currentWidget(),current);
    auto more=window.findChild<QToolButton*>(QStringLiteral("moreTabsButton"));QVERIFY(more);QTest::mouseClick(more,Qt::LeftButton);auto popup=window.findChild<QFrame*>(QStringLiteral("tabListPopup"));auto list=window.findChild<QListWidget*>(QStringLiteral("openTabsList"));auto filter=window.findChild<QLineEdit*>(QStringLiteral("openTabsFilter"));QVERIFY(popup&&list&&filter);QVERIFY(popup->isVisible());QCOMPARE(list->count(),18);
    const auto first=tabs->widget(0);auto choose=list->itemWidget(list->item(0))->findChild<QToolButton*>(QStringLiteral("chooseOpenTab"));QVERIFY(choose);QTest::mouseClick(choose,Qt::LeftButton);QCOMPARE(tabs->currentWidget(),first);QVERIFY(!popup->isVisible());
    QTest::mouseClick(more,Qt::LeftButton);auto closing=QPointer<QWidget>(tabs->widget(1));const auto closingPath=qvariant_cast<QWidget*>(list->item(1)->data(Qt::UserRole));QCOMPARE(closing.data(),closingPath);bar->moveTab(1,7);
    auto close=list->itemWidget(list->item(1))->findChild<QToolButton*>(QStringLiteral("closeOpenTab"));QTest::mouseClick(close,Qt::LeftButton);QTRY_COMPARE(tabs->count(),17);QTRY_COMPARE(list->count(),17);QCOMPARE(tabs->currentWidget(),first);QTRY_VERIFY(closing.isNull());QVERIFY(popup->isVisible());
    filter->setText(QStringLiteral("(10)"));QCOMPARE(list->count(),1);filter->setText(QStringLiteral("no-such-open-file"));QCOMPARE(list->count(),0);filter->clear();QCOMPARE(list->count(),17);
    popup->hide();window.newNote(true);const auto draft=window.current();QVERIFY(draft->draft);const auto draftPath=draft->path;QTest::mouseClick(more,Qt::LeftButton);QCOMPARE(list->count(),18);list->scrollToBottom();QTest::qWait(40);
    close=list->itemWidget(list->item(list->count()-1))->findChild<QToolButton*>(QStringLiteral("closeOpenTab"));QTimer::singleShot(50,[]{if(auto message=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))message->button(QMessageBox::Cancel)->click();});QTest::mouseClick(close,Qt::LeftButton);QTRY_VERIFY(popup->isVisible());QCOMPARE(tabs->count(),18);QVERIFY(QFileInfo::exists(draftPath));
    window.grab().save(QStringLiteral("test-results/tab-overflow.png"));popup->grab().save(QStringLiteral("test-results/open-tabs-popup.png"));popup->hide();window.close();
}
void NativeTests::codeBlocksAndAlerts() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/blocks-XXXXXX")));Storage::useWorkspace(dir.path());
    const auto path=dir.filePath(QStringLiteral("blocks.md"));TestEditor editor;editor.libraryRoot=dir.path();editor.resize(1000,760);editor.show();editor.loadMarkdown(QString(),path);
    const auto code=QStringLiteral("select '<x>&';\n    -- 中文与缩进\n\n```\n> [!WARNING]\n");editor.insertPlainText(code);editor.selectAll();editor.insertCodeBlock(QStringLiteral("sql"));
    QVERIFY(editor.markdown().contains(QStringLiteral("````sql\n")+code+QStringLiteral("\n````")));QCOMPARE(editor.textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::SpecialKind),QStringLiteral("code"));
    editor.undo();QCOMPARE(editor.toPlainText(),code);editor.redo();QVERIFY(!editor.document()->rootFrame()->childFrames().isEmpty());auto restoredCode=editor.document()->rootFrame()->childFrames().first();QCOMPARE(restoredCode->frameFormat().stringProperty(NoteEditor::SpecialKind),QStringLiteral("code"));editor.setTextCursor(restoredCode->lastCursorPosition());
    QTest::keyClick(&editor,Qt::Key_Return);QTest::keyClick(&editor,Qt::Key_Tab);QVERIFY(editor.markdown().contains(QStringLiteral("    \n````")));
    QTest::keyClick(&editor,Qt::Key_Return,Qt::ControlModifier);QCOMPARE(editor.textCursor().currentFrame(),editor.document()->rootFrame());
    editor.insertAlert(QStringLiteral("WARNING"));editor.insertPlainText(QStringLiteral("请先备份，再执行删除操作 <&>。"));
    QTest::keyClick(&editor,Qt::Key_Return);editor.insertPlainText(QStringLiteral("第二行提醒。"));QTest::keyClick(&editor,Qt::Key_Return,Qt::ControlModifier);editor.insertPlainText(QStringLiteral("普通正文"));
    auto markdown=editor.markdown();QVERIFY(markdown.contains(QStringLiteral("> [!WARNING]")));QVERIFY(markdown.contains(QStringLiteral("第二行提醒")));
    NoteEditor reopened;reopened.libraryRoot=dir.path();for(int i=0;i<3;++i){reopened.loadMarkdown(markdown,path,editor.layout());const auto next=reopened.markdown();QCOMPARE(next,markdown);markdown=next;}
    QVERIFY(reopened.toPlainText().contains(QStringLiteral("请先备份")));QVERIFY(reopened.toPlainText().contains(QStringLiteral("普通正文")));
    const auto imported=QStringLiteral("```python\nprint('<&>')\n```\n\n> [!NOTE]\n> note\n\n> [!TIP]\n> tip\n\n> [!IMPORTANT]\n> **important**\n\n> [!WARNING]\n> warning\n\n> [!CAUTION]\n> caution\n");reopened.loadMarkdown(imported,path);
    auto frames=reopened.document()->rootFrame()->childFrames();int count=0;for(auto frame:frames)if(frame->frameFormat().hasProperty(NoteEditor::SpecialKind))++count;QCOMPARE(count,6);
    const auto all=reopened.markdown();for(const auto &type:{QStringLiteral("NOTE"),QStringLiteral("TIP"),QStringLiteral("IMPORTANT"),QStringLiteral("WARNING"),QStringLiteral("CAUTION")})QVERIFY(all.contains(QStringLiteral("[!")+type+u']'));QVERIFY(all.contains(QStringLiteral("**important**")));
    QString error;QVERIFY(WordExport::save(reopened.document(),dir.filePath(QStringLiteral("blocks.docx")),&error));QVERIFY(Storage::read(dir.filePath(QStringLiteral("blocks.docx"))).contains("important"));
    // Literal examples in the application's plain-text fences must stay literal.
    const auto literal=QStringLiteral("```nodepad-plain\n> [!WARNING]\n```\n");reopened.loadMarkdown(literal,path);QVERIFY(reopened.document()->rootFrame()->childFrames().isEmpty());QVERIFY(reopened.toPlainText().contains(QStringLiteral("> [!WARNING]")));
    // The menu commands also work in a plain-text tab, inserting editable Markdown source.
    MainWindow window(dir.path(),true);window.show();window.newNote(true,false);auto plain=window.current()->plain;plain->insertPlainText(QStringLiteral("select 1;"));plain->selectAll();QAction *codeAction=nullptr,*warningAction=nullptr;for(auto action:window.findChildren<QAction*>()){if(action->text()==QStringLiteral("代码块"))codeAction=action;if(action->text()==QStringLiteral("警告"))warningAction=action;}QVERIFY(codeAction&&warningAction);
    codeAction->trigger();QVERIFY(plain->toPlainText().contains(QStringLiteral("```sql\nselect 1;\n```")));plain->undo();QCOMPARE(plain->toPlainText(),QStringLiteral("select 1;"));plain->selectAll();warningAction->trigger();QVERIFY(plain->toPlainText().contains(QStringLiteral("> [!WARNING]\n> select 1;")));
    window.newNote(false,false);window.current()->rich->loadMarkdown(imported,path);window.resize(1200,850);QTest::qWait(80);window.grab().save(QStringLiteral("test-results/code-alert-tools.png"));window.close();
}
void NativeTests::blockInsertionPosition() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/block-position-XXXXXX")));Storage::useWorkspace(dir.path());
    MainWindow window(dir.path(),true);window.resize(1100,760);window.show();window.newNote(false,false);auto editor=window.current()->rich;
    editor->setPlainText(QStringLiteral("ordinary line\n").repeated(1200));
    auto cursor=QTextCursor(editor->document()->findBlockByNumber(900));editor->setTextCursor(cursor);editor->setFocus();editor->ensureCursorVisible();QTest::qWait(60);
    const int original=cursor.position();QVERIFY(editor->verticalScrollBar()->value()>0);
    QAction *warning=nullptr;for(auto action:window.findChildren<QAction*>())if(action->text()==QStringLiteral("警告"))warning=action;QVERIFY(warning);warning->trigger();
    QTest::qWait(1000);
    qInfo()<<"block cursor"<<editor->textCursor().position()<<"expected"<<original<<"scroll"<<editor->verticalScrollBar()->value()<<"rect"<<editor->cursorRect();
    QCOMPARE(editor->textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::SpecialKind),QStringLiteral("WARNING"));
    QVERIFY(editor->textCursor().position()>=original);QVERIFY(editor->viewport()->rect().intersects(editor->cursorRect()));QVERIFY(editor->verticalScrollBar()->value()>0);
    QTest::keyClicks(editor,QStringLiteral("warning stays here"));QTest::keyClick(editor,Qt::Key_Return,Qt::ControlModifier);
    QAction *codeAction=nullptr;for(auto action:window.findChildren<QAction*>())if(action->shortcut()==QKeySequence(QStringLiteral("Ctrl+Shift+K")))codeAction=action;QVERIFY(codeAction);
    codeAction->trigger();QVERIFY(!QApplication::activeModalWidget());QVERIFY(editor->textCursor().position()>original);QVERIFY(editor->viewport()->rect().intersects(editor->cursorRect()));
    const QList<QPair<QString,QString>> samples={
        {QStringLiteral("SELECT * FROM notes WHERE id = 1;"),QStringLiteral("sql")},
        {QStringLiteral("def hello(name):\n    print(name)"),QStringLiteral("python")},
        {QStringLiteral("const answer = () => 42;"),QStringLiteral("javascript")},
        {QStringLiteral("public class Hello { public static void main(String[] args) {} }"),QStringLiteral("java")},
        {QStringLiteral("{\"enabled\": true, \"count\": 3}"),QStringLiteral("json")},
        {QStringLiteral("#include <iostream>\nint main() { return 0; }"),QStringLiteral("cpp")},
        {QStringLiteral("<root><name>notes</name></root>"),QStringLiteral("xml")},
        {QStringLiteral("#!/bin/bash\necho hello"),QStringLiteral("bash")},
        {QStringLiteral("ordinary words"),QString()}
    };
    TestEditor automatic;automatic.resize(900,600);automatic.show();automatic.insertCodeBlock();
    for(const auto &sample:samples){
        QMimeData mime;mime.setText(sample.first);automatic.insertFromMimeData(&mime);
        QCOMPARE(automatic.textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::CodeLanguage),sample.second);
        QVERIFY(automatic.viewport()->rect().intersects(automatic.cursorRect()));
        automatic.undo();QCOMPARE(automatic.textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::CodeLanguage),QString());
    }
    QMimeData sqlPaste;sqlPaste.setText(QStringLiteral("select 1;"));automatic.insertFromMimeData(&sqlPaste);QVERIFY(automatic.markdown().contains(QStringLiteral("```sql\nselect 1;\n```")));
    TestEditor reopened;reopened.loadMarkdown(automatic.markdown(),dir.filePath(QStringLiteral("auto.md")));QVERIFY(reopened.markdown().contains(QStringLiteral("```sql")));
    reopened.loadMarkdown(QStringLiteral("```\n\n```\n"),dir.filePath(QStringLiteral("empty.md")));reopened.setTextCursor(reopened.document()->rootFrame()->childFrames().first()->firstCursorPosition());reopened.insertFromMimeData(&sqlPaste);QCOMPARE(reopened.textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::CodeLanguage),QStringLiteral("sql"));
    QTest::qWait(1000);QVERIFY(editor->verticalScrollBar()->value()>0);QVERIFY(editor->viewport()->rect().intersects(editor->cursorRect()));
    // Explicit language labels survive pasting a sample in another language.
    TestEditor explicitLanguage;explicitLanguage.insertCodeBlock(QStringLiteral("sql"));QMimeData data;data.setText(QStringLiteral("print('hello')"));explicitLanguage.insertFromMimeData(&data);QCOMPARE(explicitLanguage.textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::CodeLanguage),QStringLiteral("sql"));
    window.newNote(true,false);codeAction->trigger();auto source=window.current()->plain;QCOMPARE(source->toPlainText(),QStringLiteral("```\n\n```\n"));
    TestTextEditor sourcePaste;sourcePaste.setPlainText(source->toPlainText());QTextCursor header(sourcePaste.document());auto headerFormat=header.blockFormat();headerFormat.setProperty(NoteEditor::AutoCodeLanguage,true);header.setBlockFormat(headerFormat);header.movePosition(QTextCursor::NextBlock);sourcePaste.setTextCursor(header);QMimeData sourceData;sourceData.setText(QStringLiteral("def hello():\n    pass"));sourcePaste.insertFromMimeData(&sourceData);QVERIFY(sourcePaste.toPlainText().contains(QStringLiteral("```python\ndef hello():\n    pass\n```")));sourcePaste.undo();QCOMPARE(sourcePaste.toPlainText(),QStringLiteral("```\n\n```\n"));
    window.close();
}
void NativeTests::blockAppearance() {
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/block-colors-XXXXXX")));Storage::useWorkspace(dir.path());
    const auto path=dir.filePath(QStringLiteral("colors.md"));
    const auto javascript=QStringLiteral("import { plotUpdate } from \"@/apis/toolsAPI\";\nconst particle = { count: 42, enabled: true };\n// comment with \"quotes\" and 123\n/* multi-line\n comment */ const value = 'text';\nconsole.log(value);");
    NoteEditor editor;editor.resize(1000,950);editor.libraryRoot=dir.path();editor.show();
    editor.loadMarkdown(QStringLiteral("> [!TIP]\n> Green advice text.\n\n```javascript\n")+javascript+QStringLiteral("\n```\n\n> [!REMARK]\n> A remark for later.\n\n> [!WARNING]\n> Please back up first.\n"),path);
    QTest::qWait(80);const auto markdown=editor.markdown();QVERIFY(!editor.document()->isModified());
    auto colorAt=[](const QTextBlock &block,int offset){QColor color;for(const auto &range:block.layout()->formats())if(offset>=range.start&&offset<range.start+range.length)color=range.format.foreground().color();return color;};
    auto layout=editor.document()->documentLayout();QTextFrame *code=nullptr,*remark=nullptr;int count=0;
    for(auto frame:editor.document()->rootFrame()->childFrames()){
        const auto kind=frame->frameFormat().stringProperty(NoteEditor::SpecialKind);if(kind.isEmpty())continue;++count;
        const auto block=frame->firstCursorPosition().block();QFont headerFont(editor.document()->defaultFont());headerFont.setPointSizeF(9);headerFont.setBold(true);
        const auto titleBottom=layout->frameBoundingRect(frame).top()+8+QFontMetricsF(headerFont).height();
        QVERIFY2(layout->blockBoundingRect(block).top()>=titleBottom+8,"Block title overlaps the first body line");
        if(kind==QStringLiteral("code"))code=frame;else {QCOMPARE(colorAt(block,0),NoteEditor::blockTextColor(kind));if(kind==QStringLiteral("REMARK"))remark=frame;}
    }
    QCOMPARE(count,4);QVERIFY(code&&remark);
    auto block=code->firstCursorPosition().block();QCOMPARE(colorAt(block,0),QColor(QStringLiteral("#9b2393")));QCOMPARE(colorAt(block,block.text().indexOf(u'"')),QColor(QStringLiteral("#986018")));
    block=block.next();QCOMPARE(colorAt(block,block.text().indexOf(QStringLiteral("42"))),QColor(QStringLiteral("#176eb1")));QCOMPARE(colorAt(block,block.text().indexOf(QStringLiteral("count"))),QColor(QStringLiteral("#275d86")));
    block=block.next();QCOMPARE(colorAt(block,0),QColor(QStringLiteral("#60834b")));block=block.next().next();QCOMPARE(colorAt(block,1),QColor(QStringLiteral("#60834b")));QCOMPARE(colorAt(block,block.text().indexOf(QStringLiteral("const"))),QColor(QStringLiteral("#9b2393")));
    editor.setTextCursor(remark->lastCursorPosition());editor.insertPlainText(QStringLiteral(" More text"));QTest::qWait(20);QCOMPARE(colorAt(editor.textCursor().block(),editor.textCursor().positionInBlock()-1),NoteEditor::blockTextColor(QStringLiteral("REMARK")));editor.undo();QCOMPARE(editor.markdown(),markdown);
    NoteEditor reopened;reopened.loadMarkdown(markdown,path);QCOMPARE(reopened.markdown(),markdown);QVERIFY(reopened.markdown().contains(QStringLiteral("[!REMARK]")));
    const bool modified=editor.document()->isModified();QString error;QVERIFY(WordExport::save(editor.document(),dir.filePath(QStringLiteral("colors.docx")),&error));const auto word=Storage::read(dir.filePath(QStringLiteral("colors.docx")));QVERIFY(word.contains("9b2393"));QVERIFY(word.contains("53626d"));QCOMPARE(editor.markdown(),markdown);QCOMPARE(editor.document()->isModified(),modified);
    // Uncolored source remains intact and the language-specific lexers stay isolated.
    const QList<QPair<QString,QString>> samples={{QStringLiteral("sql"),QStringLiteral("SELECT 1 FROM notes; -- comment")},{QStringLiteral("python"),QStringLiteral("def hello():\n    print('text') # comment")},{QStringLiteral("java"),QStringLiteral("public class Example { int n = 2; }")},{QStringLiteral("cpp"),QStringLiteral("int main() { return 0; }")},{QStringLiteral("json"),QStringLiteral("{\"ready\": true}")},{QStringLiteral("html"),QStringLiteral("<div class=\"box\">text</div>")}};
    for(const auto &sample:samples){NoteEditor syntax;syntax.loadMarkdown(QStringLiteral("```")+sample.first+u'\n'+sample.second+QStringLiteral("\n```\n"),path);QTest::qWait(1);auto first=syntax.document()->rootFrame()->childFrames().first()->firstCursorPosition().block();QSet<QRgb> colors;for(const auto &range:first.layout()->formats())colors.insert(range.format.foreground().color().rgb());QVERIFY(colors.size()>1);QVERIFY(syntax.markdown().contains(sample.second));QVERIFY(!syntax.document()->isModified());}
    MainWindow window(dir.path(),true);window.newNote(false,false);QAction *remarkAction=nullptr;for(auto action:window.findChildren<QAction*>())if(action->text()==QStringLiteral("备注"))remarkAction=action;QVERIFY(remarkAction);remarkAction->trigger();auto note=window.current()->rich;QCOMPARE(note->textCursor().currentFrame()->frameFormat().stringProperty(NoteEditor::SpecialKind),QStringLiteral("REMARK"));note->insertPlainText(QStringLiteral("New remark"));QTest::keyClick(note,Qt::Key_Return,Qt::ControlModifier);note->insertPlainText(QStringLiteral("Ordinary body"));QTest::qWait(10);QVERIFY(note->textCursor().block().layout()->formats().isEmpty());window.close();
    editor.moveCursor(QTextCursor::Start);editor.grab().save(QStringLiteral("test-results/block-appearance.png"));
}
void NativeTests::flowcharts(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/flow-XXXXXX")));dir.setAutoRemove(false);Storage::useWorkspace(dir.path());
    const auto source=QStringLiteral("flowchart TD\n A[开始] --> B{是否通过？}\n B -- 是 --> C[完成]\n B -- 否 --> A");
    const auto markdown=QStringLiteral("```mermaid\n")+source+QStringLiteral("\n```\n");
    QCOMPARE(flowSources(markdown).size(),1);QCOMPARE(flowSources(source).size(),1);QCOMPARE(flowSources(QStringLiteral("```nodepad-plain\n")+markdown+QStringLiteral("\n```\n")).size(),0);
    NoteEditor note;note.loadMarkdown(markdown,dir.filePath(QStringLiteral("diagram.md")));QCOMPARE(note.document()->rootFrame()->childFrames().first()->frameFormat().stringProperty(NoteEditor::CodeLanguage),QStringLiteral("mermaid"));QVERIFY(note.markdown().contains(source));
    FlowWebView web(dir.path());web.resize(1000,800);QSignalSpy result(&web,&FlowWebView::rendered),failure(&web,&FlowWebView::failed),svg(&web,&FlowWebView::svgReady),capture(&web,&FlowWebView::captured);web.show();web.renderSource(source);
    QTRY_VERIFY_WITH_TIMEOUT(!result.isEmpty()||!failure.isEmpty(),20000);QVERIFY2(failure.isEmpty(),failure.isEmpty()?"":qPrintable(failure.first().first().toString()));
    auto rendered=result.last().first().toJsonObject();qInfo()<<"MERMAID"<<rendered;QVERIFY2(rendered.value(QStringLiteral("ok")).toBool(),qPrintable(rendered.value(QStringLiteral("error")).toString()));QCOMPARE(rendered.value(QStringLiteral("nodes")).toInt(),3);
    web.requestSvg();QTRY_VERIFY_WITH_TIMEOUT(!svg.isEmpty(),5000);QVERIFY(svg.last().first().toString().contains(QStringLiteral("开始")));QXmlStreamReader xml(svg.last().first().toString());while(!xml.atEnd())xml.readNext();QVERIFY(!xml.hasError());
    web.renderSource(QStringLiteral("flowchart TD\n A[unterminated"));QTRY_VERIFY_WITH_TIMEOUT(result.size()>1,5000);QVERIFY(!result.last().first().toJsonObject().value(QStringLiteral("ok")).toBool());
    const auto fixtures=qEnvironmentVariable("NODEPAD_MERMAID_FIXTURES");if(!fixtures.isEmpty()){
        QDirIterator files(fixtures,{QStringLiteral("*.txt")},QDir::Files,QDirIterator::Subdirectories);int diagrams=0;
        while(files.hasNext()){
            const auto path=files.next();const auto bytes=Storage::read(path);const auto actual=QString::fromUtf8(bytes);const int previous=result.size();web.renderSource(actual);QTRY_VERIFY_WITH_TIMEOUT(result.size()>previous,15000);
            rendered=result.last().first().toJsonObject();qInfo()<<"REAL_MERMAID"<<QFileInfo(path).fileName()<<rendered;QVERIFY2(rendered.value(QStringLiteral("ok")).toBool(),qPrintable(rendered.value(QStringLiteral("error")).toString()));QVERIFY(rendered.value(QStringLiteral("nodes")).toInt()>20);
            const int saved=capture.size();const auto screenshot=dir.filePath(QStringLiteral("flow-%1.png").arg(++diagrams));web.capture(screenshot);QTRY_VERIFY_WITH_TIMEOUT(capture.size()>saved,5000);QVERIFY(capture.last().first().toBool());QVERIFY(QImage(screenshot).save(QStringLiteral("test-results/mermaid-%1.png").arg(diagrams)));QCOMPARE(Storage::read(path),bytes);
        }
        QCOMPARE(diagrams,2);
    }
    MainWindow window(dir.path(),true);window.resize(1450,950);window.show();window.newNote(false,false);QAction *insert=nullptr;for(auto action:window.findChildren<QAction*>())if(action->text()==QStringLiteral("流程图"))insert=action;QVERIFY(insert);insert->trigger();QVERIFY(window.current()->rich->markdown().contains(QStringLiteral("```mermaid\nflowchart TD")));auto dock=window.findChild<QDockWidget*>(QStringLiteral("flowDock"));QVERIFY(dock&&dock->isVisible());auto preview=dock->findChild<FlowPreview*>();QVERIFY(preview);QSignalSpy live(preview->webView(),&FlowWebView::rendered);QTRY_VERIFY_WITH_TIMEOUT(!live.isEmpty(),15000);QVERIFY(live.last().first().toJsonObject().value(QStringLiteral("ok")).toBool());
    window.current()->rich->undo();QVERIFY(!window.current()->rich->markdown().contains(QStringLiteral("```mermaid")));QTRY_VERIFY_WITH_TIMEOUT(live.size()>1,5000);QCOMPARE(live.last().first().toJsonObject().value(QStringLiteral("nodes")).toInt(),0);window.close();
}
void NativeTests::flowEditing(){
    const auto original=QStringLiteral("flowchart TD\n %% A[comment]\n A[\"old<br/>line\"] --> B{Check}\n B --> A\n style A fill:#eee");QString error;
    QCOMPARE(flowNodeText(original,QStringLiteral("A")),QStringLiteral("old\nline"));
    const auto label=QStringLiteral("修改 \"引号\" [括号]\n第二行 <&>#");
    const auto renamed=renameFlowNode(original,QStringLiteral("A"),label,&error);QVERIFY(error.isEmpty());QCOMPARE(flowNodeText(renamed,QStringLiteral("A")),label);QVERIFY(renamed.contains(QStringLiteral("%% A[comment]")));QVERIFY(renamed.contains(QStringLiteral("B{Check}")));QVERIFY(renamed.contains(QStringLiteral("style A fill:#eee")));
    const auto duplicate=renameFlowNode(QStringLiteral("flowchart TD\n A[one] --> B\n A[two]"),QStringLiteral("A"),QStringLiteral("three"));QCOMPARE(duplicate.count(QStringLiteral("[\"three\"]")),2);
    const auto bare=renameFlowNode(QStringLiteral("flowchart LR\n A --> B"),QStringLiteral("B"),QStringLiteral("New"));QVERIFY(bare.endsWith(QStringLiteral("B[\"New\"]")));
    const auto added=appendFlowNode(original,QStringLiteral("A"),QStringLiteral("Child"));QVERIFY(added.endsWith(QStringLiteral("A --> _nodepad1")));QVERIFY(connectFlowNodes(original,QStringLiteral("A"),QStringLiteral("B")).endsWith(QStringLiteral("A --> B")));
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/flow-edit-XXXXXX")));dir.setAutoRemove(false);Storage::useWorkspace(dir.path());MainWindow window(dir.path(),true);window.resize(1400,900);window.show();window.newNote(false,false);
    QAction *insert=nullptr;for(auto action:window.findChildren<QAction*>())if(action->text()==QStringLiteral("流程图"))insert=action;QVERIFY(insert);insert->trigger();auto editor=window.current()->rich;auto dock=window.findChild<QDockWidget*>(QStringLiteral("flowDock"));auto preview=dock->findChild<FlowPreview*>();auto web=preview->webView();QSignalSpy live(web,&FlowWebView::rendered);QTRY_VERIFY_WITH_TIMEOUT(!live.isEmpty(),15000);qInfo()<<"EDITABLE_NODES"<<live.last().first().toJsonObject();QCOMPARE(live.last().first().toJsonObject().value(QStringLiteral("nodeIds")).toArray().size(),5);
    auto first=editor->textCursor().currentFrame();const auto templateMd=editor->markdown();
    editor->setTextCursor(first->firstCursorPosition());QTest::qWait(20);dock->hide();QTest::mouseClick(editor->viewport(),Qt::LeftButton,Qt::NoModifier,editor->cursorRect().center());QTRY_VERIFY(dock->isVisible());
    QSignalSpy ui(web,&FlowWebView::uiChanged),shot(web,&FlowWebView::captured);
    web->command(QStringLiteral("selectNode"),QStringLiteral("A"));QTRY_VERIFY(!ui.isEmpty());QTRY_COMPARE(ui.last().first().toJsonObject().value(QStringLiteral("selected")).toString(),QStringLiteral("A"));
    const double baseScale=ui.last().first().toJsonObject().value(QStringLiteral("scale")).toDouble();web->command(QStringLiteral("in"));QTRY_VERIFY(ui.last().first().toJsonObject().value(QStringLiteral("scale")).toDouble()>baseScale);const double zoomed=ui.last().first().toJsonObject().value(QStringLiteral("scale")).toDouble();
    web->command(QStringLiteral("editNode"),QStringLiteral("A"));QTRY_VERIFY(ui.last().first().toJsonObject().value(QStringLiteral("editorOpen")).toBool());QVERIFY(!QApplication::activeModalWidget());
    const auto screenshot=dir.filePath(QStringLiteral("inline-editor.png"));web->capture(screenshot);QTRY_VERIFY_WITH_TIMEOUT(!shot.isEmpty(),5000);QVERIFY(shot.last().first().toBool());QVERIFY(QImage(screenshot).save(QStringLiteral("test-results/flow-inline-editor.png")));
    const int before=live.size();web->command(QStringLiteral("setEditorText"),label);web->command(QStringLiteral("saveEdit"));QTRY_VERIFY(editor->markdown().contains(QStringLiteral("#quot;")));QTRY_VERIFY_WITH_TIMEOUT(live.size()>before,5000);QVERIFY(live.last().first().toJsonObject().value(QStringLiteral("ok")).toBool());QCOMPARE(live.last().first().toJsonObject().value(QStringLiteral("scale")).toDouble(),zoomed);
    int prior=live.size();web->command(QStringLiteral("undo"));QTRY_COMPARE(editor->markdown(),templateMd);QTRY_VERIFY(live.size()>prior);
    web->command(QStringLiteral("appendNode"),QStringLiteral("A"));QTRY_COMPARE(ui.last().first().toJsonObject().value(QStringLiteral("editing")).toString(),QStringLiteral("append"));web->command(QStringLiteral("setEditorText"),QStringLiteral("后续节点"));web->command(QStringLiteral("saveEdit"));QTRY_VERIFY(editor->markdown().contains(QStringLiteral("A --> _nodepad1")));QTRY_COMPARE_WITH_TIMEOUT(live.last().first().toJsonObject().value(QStringLiteral("nodes")).toInt(),6,5000);
    prior=live.size();web->command(QStringLiteral("undo"));QTRY_COMPARE(editor->markdown(),templateMd);QTRY_VERIFY(live.size()>prior);
    web->command(QStringLiteral("connectMode"),QStringLiteral("A"));QTRY_COMPARE(ui.last().first().toJsonObject().value(QStringLiteral("connecting")).toString(),QStringLiteral("A"));QVERIFY(!QApplication::activeModalWidget());web->command(QStringLiteral("cancel"));QTRY_COMPARE(ui.last().first().toJsonObject().value(QStringLiteral("connecting")).toString(),QString());QCOMPARE(editor->markdown(),templateMd);
    web->command(QStringLiteral("connectMode"),QStringLiteral("A"));QTRY_COMPARE(ui.last().first().toJsonObject().value(QStringLiteral("connecting")).toString(),QStringLiteral("A"));web->command(QStringLiteral("selectNode"),QStringLiteral("E"));QTRY_VERIFY(editor->markdown().contains(QStringLiteral("A --> E")));prior=live.size();web->command(QStringLiteral("undo"));QTRY_COMPARE(editor->markdown(),templateMd);QTRY_VERIFY(live.size()>prior);
    // Two diagrams: clicking either block selects its own preview, including after closing the dock.
    editor->setTextCursor(first->lastCursorPosition());QTest::keyClick(editor,Qt::Key_Return,Qt::ControlModifier);insert->trigger();auto second=editor->textCursor().currentFrame();auto selector=preview->findChild<QComboBox*>(QStringLiteral("flowSelector"));QTRY_COMPARE(selector->currentIndex(),1);editor->setTextCursor(first->firstCursorPosition());QTRY_COMPARE(selector->currentIndex(),0);editor->setTextCursor(second->firstCursorPosition());QTRY_COMPARE(selector->currentIndex(),1);
    // A stale edit from another diagram/version must not overwrite the current code.
    const auto unchanged=editor->markdown();QTimer::singleShot(30,[]{if(auto warning=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))warning->accept();});preview->sourceEdited(0,QStringLiteral("stale"),QStringLiteral("bad"),window.current()->path);QCOMPARE(editor->markdown(),unchanged);QVERIFY(window.saveCurrent());NoteEditor reopened;reopened.loadMarkdown(QString::fromUtf8(Storage::read(window.current()->path)),window.current()->path);QCOMPARE(reopened.markdown(),editor->markdown());window.close();
}
void NativeTests::imageSharpness(){
    // High-frequency content exposes nearest-neighbour aliasing on downscale.
    QTextDocument document;SharpImageHandler handler;QTextImageFormat format;format.setName(QStringLiteral("sample"));
    QImage checker(64,64,QImage::Format_RGB32);for(int y=0;y<64;++y)for(int x=0;x<64;++x)checker.setPixel(x,y,(x+y)%2?qRgb(255,255,255):qRgb(0,0,0));document.addResource(QTextDocument::ImageResource,QUrl(format.name()),checker);
    QImage reduced(8,8,QImage::Format_ARGB32);reduced.fill(Qt::white);{QPainter painter(&reduced);handler.drawObject(&painter,QRectF(0,0,8,8),&document,0,format);}for(int y=0;y<8;++y)for(int x=0;x<8;++x)QVERIFY(qRed(reduced.pixel(x,y))>=120&&qRed(reduced.pixel(x,y))<=135);
    QImage original(160,80,QImage::Format_RGB32);for(int y=0;y<80;++y)for(int x=0;x<160;++x)original.setPixel(x,y,qRgb(x*37%256,y*43%256,(x*17+y*19)%256));document.addResource(QTextDocument::ImageResource,QUrl(format.name()),original);
    for(qreal ratio:{1.0,1.25,1.5,2.0}){
        QImage target(240,140,QImage::Format_ARGB32);target.setDevicePixelRatio(ratio);target.fill(Qt::white);
        {QPainter painter(&target);handler.drawObject(&painter,QRectF(13.2/ratio,13.2/ratio,160/ratio,80/ratio),&document,0,format);}
        for(int y=0;y<80;++y)for(int x=0;x<160;++x)QCOMPARE(target.pixel(x+13,y+13),original.pixel(x,y));
    }
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/image-quality-XXXXXX")));Storage::useWorkspace(dir.path());TestEditor editor;editor.libraryRoot=dir.path();editor.resize(800,500);editor.loadMarkdown({},dir.filePath(QStringLiteral("image.md")));editor.show();
    QVERIFY(dynamic_cast<SharpImageHandler*>(editor.document()->documentLayout()->handlerForObject(QTextFormat::ImageObject)));
    editor.insertLocalImage(original);auto insertedCursor=QTextCursor(editor.document());insertedCursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);const auto inserted=insertedCursor.charFormat().toImageFormat();QVERIFY(qAbs(inserted.width()*editor.viewport()->devicePixelRatioF()-160)<.01);
    const auto imagePath=QDir(dir.path()).filePath(QUrl(editor.document()->baseUrl()).resolved(QUrl(inserted.name())).toLocalFile());const auto snapshot=Storage::snapshot(imagePath);QImage stored(imagePath);QCOMPARE(stored.size(),original.size());for(int y=0;y<80;++y)for(int x=0;x<160;++x)QCOMPARE(stored.pixel(x,y),original.pixel(x,y));
    editor.setImageWidth(400);editor.setImagePixelActualSize();QVERIFY(editor.imageDisplayInfo().contains(QStringLiteral("100%")));QCOMPARE(Storage::snapshot(imagePath).hash,snapshot.hash);
    const auto markdown=editor.markdown();NoteEditor reopened;reopened.libraryRoot=dir.path();reopened.loadMarkdown(markdown,dir.filePath(QStringLiteral("image.md")),editor.layout());auto cursor=QTextCursor(reopened.document());cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);QCOMPARE(cursor.charFormat().toImageFormat().width(),inserted.width());
    // Clipboard PNG can contain more pixels than its fallback bitmap representation.
    QImage small(20,10,QImage::Format_RGB32);small.fill(Qt::red);QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);original.save(&buffer,"PNG");QMimeData mime;mime.setImageData(small);mime.setData(QStringLiteral("image/png"),png);editor.clear();editor.insertFromMimeData(&mime);QVERIFY(editor.imageDisplayInfo().startsWith(QStringLiteral("原图 160 × 80")));
    QTest::mouseDClick(editor.viewport(),Qt::LeftButton,Qt::NoModifier,editor.imageRectangle().center().toPoint());auto viewer=editor.findChild<QDialog*>(QStringLiteral("originalImageViewer"));QVERIFY(viewer);auto label=viewer->findChild<QLabel*>();QVERIFY(label);QCOMPARE(label->pixmap().devicePixelRatio(),editor.viewport()->devicePixelRatioF());viewer->close();
    editor.grab().save(QStringLiteral("test-results/image-quality.png"));
}
void NativeTests::performanceAndStability(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/perf-stability-XXXXXX")));
    Storage::useWorkspace(dir.path());
    // 1. Identical saves must not overwrite the previous backup with duplicate bytes.
    const auto backupTarget=dir.filePath(QStringLiteral("dedup.txt"));
    Storage::Snapshot expected;QString error;
    QVERIFY(Storage::save(backupTarget,QByteArray("v1"),expected,&error));
    QVERIFY(Storage::save(backupTarget,QByteArray("v2"),expected,&error));
    QVERIFY(Storage::save(backupTarget,QByteArray("v2"),expected,&error));
    QCOMPARE(Storage::read(Storage::backupPath(dir.path(),backupTarget)),QByteArray("v1"));

    // 2. Background auto-save conflict must pause silently without popping a modal QMessageBox.
    MainWindow window(dir.path(),true);window.show();
    window.newNote(true,false);auto note=window.current();QVERIFY(note&&note->plain);
    note->plain->insertPlainText(QStringLiteral("initial content"));QVERIFY(window.saveCurrent());
    const auto conflictPath=note->path;
    {QFile ext(conflictPath);QVERIFY(ext.open(QIODevice::WriteOnly));ext.write("external modification");ext.close();}
    note->plain->insertPlainText(QStringLiteral(" + local edit"));
    QTest::qWait(1100);
    QVERIFY2(!QApplication::activeModalWidget(),"Auto-save conflict must never pop up a blocking modal dialog");
    QVERIFY(note->autoSavePaused);
    QVERIFY(note->document()->isModified());
    QCOMPARE(Storage::read(conflictPath),QByteArray("external modification"));
    // Typing more while paused must still not trigger modal popups.
    note->plain->insertPlainText(QStringLiteral(" + more"));
    QTest::qWait(1050);
    QVERIFY(!QApplication::activeModalWidget());
    // Saving a copy / Save As clears the paused state cleanly.
    const auto resolvedPath=dir.filePath(QStringLiteral("resolved.txt"));
    QTimer::singleShot(40,[&]{if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())){dialog->findChild<QLineEdit*>()->setText(resolvedPath);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();}});
    for(auto action:window.findChildren<QAction*>())if(action->shortcut()==QKeySequence::SaveAs){action->trigger();break;}
    QCOMPARE(note->path,resolvedPath);
    QCOMPARE(Storage::read(conflictPath),QByteArray("external modification"));
    QVERIFY(Storage::read(resolvedPath).contains("local edit"));
    QVERIFY(!note->autoSavePaused);
    QVERIFY(!note->document()->isModified());

    // 3. Layout-only self-healing sync without rewriting markdown body.
    window.newNote(false,false);auto richNote=window.current();QVERIFY(richNote&&richNote->rich);
    richNote->rich->insertPlainText(QStringLiteral("图文布局自愈测试"));
    richNote->rich->insertTable(2,2);richNote->rich->selectTable();richNote->rich->setSelectedRowHeight(64);
    QVERIFY(window.saveCurrent());
    const auto mdPath=richNote->path;const auto lPath=Storage::layoutPath(mdPath);
    QVERIFY(QFile::remove(lPath));
    richNote->layoutDisk=Storage::Snapshot{};richNote->layoutDirty=true;
    QVERIFY(window.saveTab(richNote,false));
    QVERIFY(!richNote->layoutDirty);
    QVERIFY(QFileInfo::exists(lPath));
    QVERIFY(!Storage::readLayout(mdPath,Storage::read(mdPath)).isEmpty());

    // 4. Image selection position tracks upstream text insertions and deletions accurately.
    NoteEditor imgEditor;imgEditor.libraryRoot=dir.path();imgEditor.resize(800,500);imgEditor.show();
    imgEditor.loadMarkdown({},dir.filePath(QStringLiteral("anchor.md")));
    QImage pic(100,50,QImage::Format_ARGB32);pic.fill(Qt::cyan);
    imgEditor.insertLocalImage(pic);
    const int initialImgWidth=imgEditor.imageWidth();QVERIFY(initialImgWidth>0);
    {QTextCursor prefix(imgEditor.document());prefix.setPosition(0);prefix.insertText(QStringLiteral("前置插入文本12345"));}
    QCOMPARE(imgEditor.imageWidth(),initialImgWidth);
    imgEditor.setImageWidth(180);QCOMPARE(imgEditor.imageWidth(),180);
    {QTextCursor removePrefix(imgEditor.document());removePrefix.setPosition(0);removePrefix.setPosition(11,QTextCursor::KeepAnchor);removePrefix.removeSelectedText();}
    QCOMPARE(imgEditor.imageWidth(),180);

    // 5. Indented fence inside a code block must not prematurely close the outer fence.
    const auto indentedFenceMd=QStringLiteral("```python\ndef demo():\n    ```\n    return 1\n```\n\n尾部普通段落\n");
    NoteEditor fenceEditor;fenceEditor.libraryRoot=dir.path();fenceEditor.loadMarkdown(indentedFenceMd,dir.filePath(QStringLiteral("fence.md")));
    int codeFrames=0;for(auto f:fenceEditor.document()->rootFrame()->childFrames())if(f->frameFormat().stringProperty(NoteEditor::SpecialKind)==QStringLiteral("code"))++codeFrames;
    QCOMPARE(codeFrames,1);
    QVERIFY(fenceEditor.toPlainText().contains(QStringLiteral("return 1")));
    QVERIFY(fenceEditor.toPlainText().contains(QStringLiteral("尾部普通段落")));

    // 6. Streaming chunked workspace search across a 256 KiB UTF-8 multi-byte boundary & rapid cancellation.
    const auto boundaryFile=dir.filePath(QStringLiteral("boundary-log.txt"));
    {
        QByteArray chunkPayload(256*1024-5,'a');
        chunkPayload+=QStringLiteral("跨分块边界检索目标词").toUtf8();
        chunkPayload+=QByteArray(128*1024,'b');
        Storage::Snapshot s;QVERIFY(Storage::save(boundaryFile,chunkPayload,s,&error));
    }
    auto searchBox=window.findChild<QLineEdit*>(QStringLiteral("workspaceSearch"));QVERIFY(searchBox);
    searchBox->setText(QStringLiteral("先序取消词"));
    QTest::qWait(40);
    searchBox->setText(QStringLiteral("跨分块边界检索目标词"));
    auto resultsList=window.findChildren<QListWidget*>();
    QTRY_VERIFY_WITH_TIMEOUT([&]{for(auto w:resultsList)if(w->objectName().isEmpty()&&w->count()==1)return true;return false;}(),5000);
    searchBox->clear();
    window.close();
}
void NativeTests::visualClarity(){
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/clarity-XXXXXX")));
    Storage::useWorkspace(dir.path());

    // 1. Vector icon engine renders exact physical-pixel pixmaps across fractional DPI scales.
    const QIcon tableIcon=Theme::icon(QStringLiteral("表格"));
    QVERIFY(!tableIcon.isNull());
    for(qreal dpr:{1.0,1.25,1.5,2.0}){
        const QPixmap pm=tableIcon.pixmap(QSize(18,18),dpr);
        QCOMPARE(pm.size(),QSize(qRound(18*dpr),qRound(18*dpr)));
        QCOMPARE(pm.devicePixelRatio(),dpr);
    }

    // 2. Zero aspect-ratio drift across repeated extreme resizes + viewport auto-fit for oversized images.
    NoteEditor editor;editor.libraryRoot=dir.path();editor.resize(900,640);editor.show();
    editor.loadMarkdown({},dir.filePath(QStringLiteral("clarity.md")));
    QApplication::processEvents();
    QImage wideRatio(300,100,QImage::Format_ARGB32);wideRatio.fill(Qt::darkGreen);
    editor.insertLocalImage(wideRatio);
    editor.setImageWidth(16);
    editor.setImageWidth(600);
    {
        auto c=QTextCursor(editor.document());c.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);
        const auto fmt=c.charFormat().toImageFormat();
        QVERIFY2(qAbs(fmt.height()-200.0)<0.01,"Repeated image resizing must lock onto exact source aspect ratio");
    }
    editor.clear();
    QImage huge(2400,1200,QImage::Format_ARGB32);huge.fill(Qt::darkCyan);
    editor.insertLocalImage(huge);
    QVERIFY2(editor.imageWidth()<editor.viewport()->width(),"Oversized 4K image must fit inside visible viewport by default");
    editor.restoreImageSize();
    const qreal expectedOrig=2400.0/qMax(1.0,editor.viewport()->devicePixelRatioF());
    QCOMPARE(editor.imageWidth(),qRound(expectedOrig));

    // 3. Original image viewer supports interactive zoom controls while keeping 1:1 default.
    editor.setImageWidth(300);
    QTest::mouseDClick(editor.viewport(),Qt::LeftButton,Qt::NoModifier,editor.imageRectangle().center().toPoint());
    auto viewer=editor.findChild<QDialog*>(QStringLiteral("originalImageViewer"));
    QVERIFY(viewer);
    QCOMPARE(viewer->property("zoomScale").toDouble(),1.0);
    auto area=viewer->findChild<QScrollArea*>();QVERIFY(area);
    QWheelEvent wheel(QPointF(100,100),QPointF(100,100),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(area->viewport(),&wheel);QVERIFY(viewer->property("zoomScale").toDouble()>1.0);
    for(auto btn:viewer->findChildren<QPushButton*>())if(btn->text()==QStringLiteral("＋"))btn->click();
    QVERIFY(viewer->property("zoomScale").toDouble()>1.0);
    for(auto btn:viewer->findChildren<QPushButton*>())if(btn->text()==QStringLiteral("1:1 像素"))btn->click();
    QCOMPARE(viewer->property("zoomScale").toDouble(),1.0);
    viewer->close();

    // 4. Newly inserted table fits cleanly inside viewport without horizontal scrollbar overflow.
    editor.clear();
    editor.insertTable(4,5);
    QApplication::processEvents();
    QCOMPARE(editor.horizontalScrollBar()->maximum(),0);

    // 5. Alert block has no horizontal seam artifact between header title and body text.
    editor.loadMarkdown(QStringLiteral("> [!REMARK]\n> Clean body line\n"),dir.filePath(QStringLiteral("seam.md")));
    QTest::qWait(40);
    const QImage shot=editor.viewport()->grab().toImage();
    auto frame=editor.document()->rootFrame()->childFrames().first();
    const QRectF frameRect=editor.document()->documentLayout()->frameBoundingRect(frame);
    const QRectF firstBlockRect=editor.document()->documentLayout()->blockBoundingRect(frame->firstCursorPosition().block());
    const qreal dpr=shot.devicePixelRatio();
    const int seamY=qRound((firstBlockRect.top()-4)*dpr);
    const int scanLeft=qRound((frameRect.left()+24)*dpr),scanRight=qRound((frameRect.right()-24)*dpr);
    QVERIFY(seamY>0&&seamY<shot.height()&&scanRight>scanLeft);
    const QRgb expectedTint=QColor(QStringLiteral("#f0f3f5")).rgb();
    for(int x=scanLeft;x<scanRight;++x)QCOMPARE(shot.pixel(x,seamY),expectedTint);

    // 6. Card UI enhancements: hidden .nodepad folder in tree, distinct file icons, centered reading layout & live search highlights.
    const QString mdSample=dir.filePath(QStringLiteral("sample.md")),txtSample=dir.filePath(QStringLiteral("sample.txt"));
    {QFile f1(mdSample);QVERIFY(f1.open(QIODevice::WriteOnly));f1.write("# Title");f1.close();QFile f2(txtSample);QVERIFY(f2.open(QIODevice::WriteOnly));f2.write("plain");f2.close();}
    QVERIFY(Theme::fileIcons()->icon(QFileInfo(mdSample)).pixmap(20,20).toImage()!=Theme::fileIcons()->icon(QFileInfo(txtSample)).pixmap(20,20).toImage());

    MainWindow cardWin(dir.path(),true);cardWin.resize(1360,820);cardWin.show();
    cardWin.openFile(mdSample);
    auto fsModel=cardWin.findChild<QFileSystemModel*>();
    auto fileTree=cardWin.findChild<QTreeView*>(QStringLiteral("fileTree"));
    QVERIFY(fsModel&&fileTree);
    const auto metaIdx=fsModel->index(dir.filePath(QStringLiteral(".nodepad")));
    QTRY_VERIFY(metaIdx.isValid());
    QTRY_VERIFY(fileTree->isRowHidden(metaIdx.row(),fsModel->index(dir.path())));
    const auto mdIdx=fsModel->index(mdSample);
    QTRY_VERIFY(mdIdx.isValid());
    QVERIFY(!fileTree->isRowHidden(mdIdx.row(),fsModel->index(dir.path())));

    // Centered reading layout adds symmetric margins on wide windows and restores cleanly.
    auto rich=cardWin.current()->rich;QVERIFY(rich);
    QApplication::processEvents();
    const int baseLeft=rich->viewport()->geometry().left();
    const int baseWidth=rich->viewport()->width();
    QAction *centerAct=nullptr;
    for(auto a:cardWin.findChildren<QAction*>())if(a->shortcut()==QKeySequence(QStringLiteral("Ctrl+Shift+R"))){centerAct=a;break;}
    QVERIFY(centerAct);
    centerAct->trigger();
    QApplication::processEvents();
    QVERIFY(rich->viewport()->geometry().left()>baseLeft);
    QVERIFY(rich->viewport()->width()<baseWidth);
    centerAct->trigger();
    QApplication::processEvents();
    QCOMPARE(rich->viewport()->width(),baseWidth);

    // Overlay Find card highlights matches live and clears them when hidden.
    rich->setPlainText(QStringLiteral("card style test and card highlight"));
    FindDialog overlay(&cardWin);
    overlay.openPage(false);
    overlay.findChild<QComboBox*>(QStringLiteral("findText"))->setEditText(QStringLiteral("card"));
    QCOMPARE(rich->extraSelections().size(),2);
    overlay.hide();
    QCOMPARE(rich->extraSelections().size(),0);
    cardWin.close();
}
void NativeTests::themeSwitching(){
    const auto guardLight=qScopeGuard([]{Theme::apply(Theme::Mode::Light);});
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/theme-XXXXXX")));
    dir.setAutoRemove(false);
    Storage::useWorkspace(dir.path());Storage::configureSettings(dir.path());

    const QString showcaseMd=dir.filePath(QStringLiteral("项目架构笔记.md"));
    const QString draftTxt=dir.filePath(QStringLiteral("运行日志.txt"));
    {
        QFile f(draftTxt);QVERIFY(f.open(QIODevice::WriteOnly));f.write("2026-12-03 INFO Workspace ready\n2026-12-03 INFO Theme engine online\n");f.close();
        QFile m(showcaseMd);QVERIFY(m.open(QIODevice::WriteOnly));
        m.write(QStringLiteral(
            "### 双主题视觉与排版展示\n\n"
            "支持 **清朗亮系** 与 **曜石暗系** 一键无缝切换，文档存储与 Word 导出始终保持纯净。\n\n"
            "> [!TIP]\n"
            "> 切换主题仅作用于视图渲染层，不改动 Markdown 源码，也不清空撤销历史。\n\n"
            "> [!REMARK]\n"
            "> 工作区偏好保存在本地 `.nodepad/state.ini` 沙箱目录内。\n\n"
            "```cpp\n"
            "#include <iostream>\n"
            "int main() {\n"
            "    const int status = 200; // Obsidian Dark & Crisp Light\n"
            "    std::cout << \"Theme ready\" << std::endl;\n"
            "    return 0;\n"
            "}\n"
            "```\n"
        ).toUtf8());
        m.close();
    }

    {
        MainWindow win(dir.path(),false);
        win.resize(1360,860);
        win.show();
        QVERIFY(win.openFile(draftTxt));
        QVERIFY(win.openFile(showcaseMd));
        auto rich=win.current()->rich;
        QVERIFY(rich);

        // Append a crisp table at the bottom for showcase & verification, keeping undo stack populated.
        rich->moveCursor(QTextCursor::End);
        rich->insertTable(3,3);
        if(auto tbl=rich->activeTable()){
            tbl->cellAt(0,0).firstCursorPosition().insertText(QStringLiteral("模块"));
            tbl->cellAt(0,1).firstCursorPosition().insertText(QStringLiteral("亮系表现"));
            tbl->cellAt(0,2).firstCursorPosition().insertText(QStringLiteral("暗系表现"));
            tbl->cellAt(1,0).firstCursorPosition().insertText(QStringLiteral("主画布"));
            tbl->cellAt(1,1).firstCursorPosition().insertText(QStringLiteral("清朗白瓷卡片"));
            tbl->cellAt(1,2).firstCursorPosition().insertText(QStringLiteral("曜石内嵌画布"));
            tbl->cellAt(2,0).firstCursorPosition().insertText(QStringLiteral("Word 导出"));
            tbl->cellAt(2,1).firstCursorPosition().insertText(QStringLiteral("标准纸面配色"));
            tbl->cellAt(2,2).firstCursorPosition().insertText(QStringLiteral("自动纸面保护"));
        }
        QVERIFY(win.saveCurrent());
        QVERIFY(rich->document()->isUndoAvailable());
        QVERIFY(!rich->document()->isModified());

        auto themeBtn=win.findChild<QToolButton*>(QStringLiteral("themeToggleButton"));
        auto sideNewBtn=win.findChild<QToolButton*>(QStringLiteral("newTextButton"));
        QVERIFY(themeBtn&&sideNewBtn);
        QVERIFY(!Theme::isDark());

        QTest::qWait(80);
        QDir().mkpath(QStringLiteral("test-results"));
        win.grab().save(QStringLiteral("test-results/theme-light-showcase.png"));

        // Switch to Dark theme via toolbar toggle button.
        themeBtn->click();
        QApplication::processEvents();
        QTest::qWait(80);
        QVERIFY(Theme::isDark());
        QVERIFY(QApplication::palette().color(QPalette::Base).lightness()<30);
        // Switching theme must neither mark clean documents modified nor wipe undo history!
        QVERIFY(!rich->document()->isModified());
        QVERIFY(rich->document()->isUndoAvailable());

        // Verify dark syntax/alert colors are light-on-dark on screen...
        QTextFrame *remarkFrame=nullptr,*codeFrame=nullptr;
        for(auto f:rich->document()->rootFrame()->childFrames()){
            const auto k=f->frameFormat().stringProperty(NoteEditor::SpecialKind);
            if(k==QStringLiteral("REMARK"))remarkFrame=f;
            else if(k==QStringLiteral("code"))codeFrame=f;
        }
        QVERIFY(remarkFrame&&codeFrame);
        const auto darkRemarkFormats=remarkFrame->firstCursorPosition().block().layout()->formats();
        QVERIFY(!darkRemarkFormats.isEmpty());
        QVERIFY(darkRemarkFormats.first().format.foreground().color().lightness()>150);

        // ...while Word export in Dark mode still writes paper-friendly light colors and restores Dark highlights afterwards!
        QString exportErr;
        const QString darkDocx=dir.filePath(QStringLiteral("dark-mode-export.docx"));
        QVERIFY(WordExport::save(rich->document(),darkDocx,&exportErr));
        const QByteArray docxBytes=Storage::read(darkDocx);
        QVERIFY(docxBytes.contains("f0f3f5"));
        QVERIFY(docxBytes.contains("53626d"));
        QVERIFY(docxBytes.contains("9b2393"));
        const auto restoredFormats=remarkFrame->firstCursorPosition().block().layout()->formats();
        QVERIFY(!restoredFormats.isEmpty());
        QVERIFY(restoredFormats.first().format.foreground().color().lightness()>150);

        // Capture dark showcase with Find overlay open.
        for(auto a:win.findChildren<QAction*>())if(a->shortcut()==QKeySequence::Find){a->trigger();break;}
        if(auto fd=win.findChild<QDialog*>(QStringLiteral("findReplaceDialog"))){
            fd->findChild<QComboBox*>(QStringLiteral("findText"))->setEditText(QStringLiteral("曜石"));
        }
        QTest::qWait(80);
        win.grab().save(QStringLiteral("test-results/theme-dark-showcase.png"));
        if(auto fd=win.findChild<QDialog*>(QStringLiteral("findReplaceDialog")))fd->hide();

        // Verify Mermaid flowchart preview in Dark mode.
        win.newNote(false,false);
        for(auto a:win.findChildren<QAction*>())if(a->text()==QStringLiteral("流程图")){a->trigger();break;}
        auto dock=win.findChild<QDockWidget*>(QStringLiteral("flowDock"));
        QVERIFY(dock&&dock->isVisible());
        auto preview=dock->findChild<FlowPreview*>();
        QVERIFY(preview);
        QSignalSpy rendered(preview->webView(),&FlowWebView::rendered),captured(preview->webView(),&FlowWebView::captured);
        QTRY_VERIFY_WITH_TIMEOUT(!rendered.isEmpty(),15000);
        QVERIFY(rendered.last().first().toJsonObject().value(QStringLiteral("ok")).toBool());
        const QString darkFlowShot=dir.filePath(QStringLiteral("dark-flow.png"));
        preview->webView()->capture(darkFlowShot);
        QTRY_VERIFY_WITH_TIMEOUT(!captured.isEmpty(),5000);
        QVERIFY(captured.last().first().toBool());
        QVERIFY(QImage(darkFlowShot).save(QStringLiteral("test-results/theme-dark-flow.png")));
        QVERIFY(win.saveCurrent());
        win.close();
    }

    // Reset to Light globally, then reopen workspace to verify .nodepad/state.ini restores Dark mode automatically.
    Theme::apply(Theme::Mode::Light);
    QVERIFY(!Theme::isDark());
    {
        MainWindow restored(dir.path(),false);
        QVERIFY(Theme::isDark());
        restored.applyTheme(Theme::Mode::Light);
        QVERIFY(!Theme::isDark());
        restored.close();
    }
}
void NativeTests::richAndPlainLists(){
    const auto guardLight=qScopeGuard([]{Theme::apply(Theme::Mode::Light);});
    QTemporaryDir dir(QDir::current().filePath(QStringLiteral(".test-workspaces/lists-XXXXXX")));
    Storage::useWorkspace(dir.path());Storage::configureSettings(dir.path());

    // 1. Auto-list trigger on Space + single-step Ctrl+Z literal rollback + Enter / Tab / Backspace ergonomics.
    NoteEditor autoEd;autoEd.libraryRoot=dir.path();autoEd.resize(960,640);autoEd.show();
    autoEd.loadMarkdown({},dir.filePath(QStringLiteral("auto-list.md")));
    QTest::keyClicks(&autoEd,QStringLiteral("1."));
    QTest::keyClick(&autoEd,Qt::Key_Space);
    QCOMPARE(autoEd.currentListStyle(),NoteListStyle::Decimal);
    QCOMPARE(autoEd.textCursor().block().text(),QString());
    // Single Ctrl+Z reverts auto-conversion back to literal "1. "
    autoEd.undo();
    QCOMPARE(autoEd.currentListStyle(),NoteListStyle::None);
    QCOMPARE(autoEd.textCursor().block().text(),QStringLiteral("1. "));
    autoEd.redo();
    QCOMPARE(autoEd.currentListStyle(),NoteListStyle::Decimal);

    autoEd.insertPlainText(QStringLiteral("第一项功能需求"));
    QTest::keyClick(&autoEd,Qt::Key_Return);
    QCOMPARE(autoEd.currentListStyle(),NoteListStyle::Decimal);
    autoEd.insertPlainText(QStringLiteral("第二项子需求"));
    QTest::keyClick(&autoEd,Qt::Key_Tab);
    QCOMPARE(autoEd.textCursor().block().textList()->format().indent(),2);
    QTest::keyClick(&autoEd,Qt::Key_Tab,Qt::ShiftModifier);
    QCOMPARE(autoEd.textCursor().block().textList()->format().indent(),1);
    // Empty item + Enter exits list cleanly.
    QTest::keyClick(&autoEd,Qt::Key_Return);
    QVERIFY(autoEd.textCursor().block().textList()!=nullptr);
    QTest::keyClick(&autoEd,Qt::Key_Return);
    QCOMPARE(autoEd.currentListStyle(),NoteListStyle::None);

    // 2. Full 9-style rich showcase, interactive checkbox click, Markdown + sidecar round-trip, and Word export.
    MainWindow win(dir.path(),true);win.resize(1360,880);win.show();
    win.newNote(false,false);
    auto rich=win.current()->rich;QVERIFY(rich);
    auto bulletBtn=win.findChild<QToolButton*>(QStringLiteral("bulletListButton"));
    auto numBtn=win.findChild<QToolButton*>(QStringLiteral("numberListButton"));
    auto checkBtn=win.findChild<QToolButton*>(QStringLiteral("checkListButton"));
    QVERIFY(bulletBtn&&numBtn&&checkBtn);

    // Build rich multi-style document resembling real requirement notes with long wrapped lines.
    rich->insertPlainText(QStringLiteral("功能需求与重点事项清单"));
    {
        auto cur=rich->textCursor();
        auto bf=cur.blockFormat();bf.setHeadingLevel(3);cur.setBlockFormat(bf);
    }
    QTest::keyClick(rich,Qt::Key_Return);
    {
        auto cur=rich->textCursor();
        auto bf=cur.blockFormat();bf.setHeadingLevel(0);cur.setBlockFormat(bf);
    }

    // Bullet styles: Disc -> nested Circle -> nested Square
    bulletBtn->click();
    QVERIFY(bulletBtn->isChecked());
    QCOMPARE(rich->currentListStyle(),NoteListStyle::Disc);
    rich->insertPlainText(QStringLiteral("优先处理核心数据模块"));
    QTest::keyClick(rich,Qt::Key_Return);
    rich->insertPlainText(QStringLiteral("特别注意：这里有个森林分布大图需要流式分片处理，当单文件体积较大时自动启用悬挂缩进清晰折行展示，不会回折到圆点下方"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Tab);
    QCOMPARE(rich->currentListStyle(),NoteListStyle::Circle);
    rich->insertPlainText(QStringLiteral("二级空心圆点：省局与地方图斑先做去重校验，避免重复上图"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Tab);
    QCOMPARE(rich->currentListStyle(),NoteListStyle::Square);
    rich->insertPlainText(QStringLiteral("三级实心方块：未划定红线区域暂不纳入本批次统计"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Return); // -> indent 2
    QTest::keyClick(rich,Qt::Key_Return); // -> indent 1
    QTest::keyClick(rich,Qt::Key_Return); // -> exit list
    QCOMPARE(rich->currentListStyle(),NoteListStyle::None);

    // Ordered styles: Decimal (1. 2.) + LowerAlpha (a. b.) + UpperRoman (I. II.)
    numBtn->click();
    QVERIFY(numBtn->isChecked());
    QCOMPARE(rich->currentListStyle(),NoteListStyle::Decimal);
    rich->insertPlainText(QStringLiteral("第一阶段：完成前端亮系与暗系语义化双主题改造"));
    QTest::keyClick(rich,Qt::Key_Return);
    rich->insertPlainText(QStringLiteral("第二阶段：落地多样式项目符号、编号序列与待办复选清单"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Tab);
    rich->applyListStyle(NoteListStyle::LowerAlpha,false);
    QCOMPARE(rich->currentListStyle(),NoteListStyle::LowerAlpha);
    rich->insertPlainText(QStringLiteral("支持实心圆点、空心圆圈、实心方块三种无序点符号"));
    QTest::keyClick(rich,Qt::Key_Return);
    rich->insertPlainText(QStringLiteral("支持阿拉伯数字、大小写字母、大小写罗马数字五种序列"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Return);
    QCOMPARE(rich->currentListStyle(),NoteListStyle::None);

    rich->applyListStyle(NoteListStyle::UpperRoman,false);
    QCOMPARE(rich->currentListStyle(),NoteListStyle::UpperRoman);
    rich->insertPlainText(QStringLiteral("里程碑一：本地 Markdown 与边车布局无损持久化"));
    QTest::keyClick(rich,Qt::Key_Return);
    rich->insertPlainText(QStringLiteral("里程碑二：Word (.docx) 多样式列表原样导出"));
    QTest::keyClick(rich,Qt::Key_Return);
    QTest::keyClick(rich,Qt::Key_Return);

    // Interactive Checklist ([ ] / [x])
    checkBtn->click();
    QVERIFY(checkBtn->isChecked());
    QCOMPARE(rich->currentListStyle(),NoteListStyle::Checklist);
    const int firstCheckPos=rich->textCursor().block().position();
    rich->insertPlainText(QStringLiteral("已完成：工具栏分体式下拉列表选择器"));
    QTest::keyClick(rich,Qt::Key_Return);
    rich->insertPlainText(QStringLiteral("待验证：点击行首圆角复选框一键翻转完成状态"));

    QApplication::processEvents();
    // Click checkbox of the first checklist item to mark it Checked!
    {
        auto firstCheckBlock=rich->document()->findBlock(firstCheckPos);
        QCOMPARE(firstCheckBlock.blockFormat().marker(),QTextBlockFormat::MarkerType::Unchecked);
        const QRect cRect=rich->cursorRect(QTextCursor(firstCheckBlock));
        const QPoint boxClickPos(cRect.left()-13,cRect.center().y());
        QTest::mouseClick(rich->viewport(),Qt::LeftButton,Qt::NoModifier,boxClickPos);
        firstCheckBlock=rich->document()->findBlock(firstCheckPos);
        QCOMPARE(firstCheckBlock.blockFormat().marker(),QTextBlockFormat::MarkerType::Checked);
        // Completed checklist item gets display-only strikeout formatting.
        QVERIFY(!firstCheckBlock.layout()->formats().isEmpty());
        QVERIFY(firstCheckBlock.layout()->formats().first().format.fontStrikeOut());
    }

    QVERIFY(win.saveCurrent());
    const QString savedPath=win.current()->path;
    const QByteArray mdBytes=Storage::read(savedPath);
    QVERIFY(mdBytes.contains("- [x] "));
    QVERIFY(mdBytes.contains("- [ ] "));
    QVERIFY(mdBytes.contains("1. "));

    QTest::qWait(80);
    QDir().mkpath(QStringLiteral("test-results"));
    win.grab().save(QStringLiteral("test-results/list-styles-light.png"));
    win.applyTheme(Theme::Mode::Dark);
    QTest::qWait(80);
    win.grab().save(QStringLiteral("test-results/list-styles-dark.png"));
    win.applyTheme(Theme::Mode::Light);

    // Verify exact style & hierarchy round-trip from disk (.md + .layout.json).
    NoteEditor reopened;reopened.libraryRoot=dir.path();
    reopened.loadMarkdown(QString::fromUtf8(mdBytes),savedPath,Storage::readLayout(savedPath,mdBytes));
    QVector<NoteListStyle> expectedStyles{
        NoteListStyle::Disc,NoteListStyle::Disc,NoteListStyle::Circle,NoteListStyle::Square,
        NoteListStyle::Decimal,NoteListStyle::Decimal,NoteListStyle::LowerAlpha,NoteListStyle::LowerAlpha,
        NoteListStyle::UpperRoman,NoteListStyle::UpperRoman,
        NoteListStyle::Checklist,NoteListStyle::Checklist
    };
    QVector<NoteListStyle> actualStyles;
    int checkedCount=0;
    for(auto b=reopened.document()->begin();b.isValid();b=b.next()){
        if(!b.textList())continue;
        QTextCursor bc(b);reopened.setTextCursor(bc);
        actualStyles.append(reopened.currentListStyle());
        if(b.blockFormat().marker()==QTextBlockFormat::MarkerType::Checked)++checkedCount;
    }
    QCOMPARE(actualStyles,expectedStyles);
    QCOMPARE(checkedCount,1);

    // Verify Word export preserves distinct numbering formats & checklist symbols.
    QString exportErr;
    const QString listDocx=dir.filePath(QStringLiteral("lists.docx"));
    QVERIFY2(WordExport::save(reopened.document(),listDocx,&exportErr),qPrintable(exportErr));
    const QByteArray docxRaw=Storage::read(listDocx);
    QVERIFY(docxRaw.contains("lowerLetter"));
    QVERIFY(docxRaw.contains("upperRoman"));
    QVERIFY(docxRaw.contains(QStringLiteral("☑ ").toUtf8()));
    QVERIFY(docxRaw.contains(QStringLiteral("☐ ").toUtf8()));

    // 3. Selection floating bubble toolbar & quick multi-item list creation.
    win.newNote(false,false);
    auto bubbleNote=win.current()->rich;QVERIFY(bubbleNote);
    bubbleNote->insertPlainText(QStringLiteral("功能需求清单：\n用户权限分级控制\n跨分块高速全文检索\n暗系与亮系实时切换"));
    {
        QTextCursor sel(bubbleNote->document()->findBlockByNumber(1));
        sel.movePosition(QTextCursor::End,QTextCursor::KeepAnchor);
        bubbleNote->setTextCursor(sel);
    }
    QTest::qWait(90);
    auto bubbleBar=win.findChild<QFrame*>(QStringLiteral("selectionBubbleBar"));
    QVERIFY(bubbleBar&&bubbleBar->isVisible());
    win.grab().save(QStringLiteral("test-results/selection-bubble-list.png"));
    auto bubbleNumBtn=bubbleBar->findChild<QToolButton*>(QStringLiteral("bubbleNumberBtn"));
    QVERIFY(bubbleNumBtn);
    bubbleNumBtn->click();
    QCOMPARE(bubbleNote->document()->findBlockByNumber(1).textList()->format().style(),QTextListFormat::ListDecimal);
    QCOMPARE(bubbleNote->document()->findBlockByNumber(3).textList()->format().style(),QTextListFormat::ListDecimal);
    // Clear selection -> floating bubble hides automatically.
    bubbleNote->moveCursor(QTextCursor::End);
    QTest::qWait(80);
    QVERIFY(!bubbleBar->isVisible());

    // Direct 3-item skeleton insertion ("直接新增 3 条数字列表").
    const int blocksBefore=bubbleNote->document()->blockCount();
    bubbleNote->insertListItems(NoteListStyle::Decimal,3);
    QCOMPARE(bubbleNote->document()->blockCount(),blocksBefore+3);
    QCOMPARE(bubbleNote->currentListStyle(),NoteListStyle::Decimal);

    // 4. Plain-text TextEditor batch numbering, style switching, auto-continue & empty-item exit.
    win.newNote(true,false);
    auto plain=win.current()->plain;QVERIFY(plain);
    plain->setPlainText(QStringLiteral("登录鉴权\n权限校验\n审计日志"));
    plain->selectAll();
    numBtn->click();
    QCOMPARE(plain->toPlainText(),QStringLiteral("1. 登录鉴权\n2. 权限校验\n3. 审计日志"));
    plain->selectAll();
    plain->applyListStyle(NoteListStyle::LowerAlpha,false);
    QCOMPARE(plain->toPlainText(),QStringLiteral("a. 登录鉴权\nb. 权限校验\nc. 审计日志"));
    plain->moveCursor(QTextCursor::End);
    QTest::keyClick(plain,Qt::Key_Return);
    QVERIFY(plain->toPlainText().endsWith(QStringLiteral("\nd. ")));
    QTest::keyClick(plain,Qt::Key_Return);
    QCOMPARE(plain->toPlainText(),QStringLiteral("a. 登录鉴权\nb. 权限校验\nc. 审计日志\n"));

    // 5. Word wrap is checked by default and strictly wraps long unspaced paths even when an oversized wide screenshot is present!
    auto wrapAct=win.findChild<QAction*>(QStringLiteral("wordWrapAction"));
    QVERIFY(wrapAct&&wrapAct->isCheckable()&&wrapAct->isChecked());
    win.newNote(false,false);
    auto wrapRich=win.current()->rich;QVERIFY(wrapRich);
    wrapRich->insertPlainText(QStringLiteral(
        "session-counts.txt 第 1 行 D:/myWebSocket排查/20261126/ws-call-session-20261126T065033Z-HwUuLongUnbrokenTokenStringForWrapVerification/app-error-file.txt\n"
        "结论：北京时间 14:50:34-14:53:34，13 次采样每次都只有 1 条通话会话，两个工作线程排查记录均自动在窗口右边界内折行展示。\n\n"
    ));
    QImage wideShot(1800,320,QImage::Format_ARGB32);wideShot.fill(QColor(QStringLiteral("#e8eff7")));
    {
        QPainter p(&wideShot);p.setPen(QColor(QStringLiteral("#2c4c6e")));
        QFont f(QStringLiteral("Microsoft YaHei UI"),18,QFont::Bold);p.setFont(f);
        p.drawRect(2,2,1796,316);
        p.drawText(QRect(40,40,1700,240),Qt::AlignLeft|Qt::AlignVCenter,QStringLiteral("1800px 超宽截图预览（开启自动换行时自动收敛进编辑区宽度，不撑破上方文字折行）"));
    }
    wrapRich->insertLocalImage(wideShot);
    wrapRich->restoreImageSize(); // Simulate legacy saved image with 1800px width in layout metadata!
    QApplication::processEvents();
    QTest::qWait(60);
    QCOMPARE(wrapRich->horizontalScrollBar()->maximum(),0);

    // Capture View menu showing checked "自动换行" with green checkmark alongside wrapped text + wide image.
    QMenu *viewMenu=nullptr;
    auto menus=win.findChild<QMenuBar*>(QStringLiteral("mainMenu"));QVERIFY(menus);
    for(auto act:menus->actions())if(act->text().contains(QStringLiteral("视图"))){viewMenu=act->menu();break;}
    QVERIFY(viewMenu);
    viewMenu->popup(win.mapToGlobal(QPoint(125,32)));
    QTest::qWait(60);
    viewMenu->grab().save(QStringLiteral("test-results/word-wrap-menu-checked.png"));
    viewMenu->hide();
    win.grab().save(QStringLiteral("test-results/word-wrap-wide-image.png"));

    // Toggling off word wrap enables horizontal scrolling; toggling back on re-clamps immediately.
    wrapAct->trigger();
    QApplication::processEvents();
    QVERIFY(!wrapAct->isChecked());
    QVERIFY(wrapRich->horizontalScrollBar()->maximum()>0);
    wrapAct->trigger();
    QApplication::processEvents();
    QVERIFY(wrapAct->isChecked());
    QCOMPARE(wrapRich->horizontalScrollBar()->maximum(),0);

    win.close();
}
void NativeTests::dateSeparatorAndOutline() {
    QTemporaryDir work(QDir::current().filePath(QStringLiteral(".test-workspaces/outline-XXXXXX")));
    const auto logPath=work.filePath(QStringLiteral("daily-log.txt"));
    const QString sample=QStringLiteral(
        "# YAML 配置注释不应进入 TXT 目录\n"
        "2025-11-10 14:07:38.842 [http-nio-7032-exec-5] INFO app - 普通程序日志不应进入目录\n\n"
        "===== 前置备忘 =====\n"
        "前置正文\n\n"
        "====================== 2026-10-20 日志 ======================\n"
        "十月工作记录\n\n"
        "====================== 2026-11-18 ======================\n"
        "上午排查\n"
        "===== 数据库连接池排查 =====\n"
        "细节说明\n\n"
        "====================== 2026-11-18 ======================\n"
        "下午复盘\n\n"
        "====================== 2026-12-09 ======================\n"
        "十二月记录\n"
    );
    {
        QFile f(logPath);QVERIFY(f.open(QIODevice::WriteOnly));
        QCOMPARE(f.write(sample.toUtf8()),sample.toUtf8().size());
    }

    MainWindow win(work.path(),true);
    win.resize(1300,820);win.show();
    QVERIFY(win.openFile(logPath));
    auto plain=win.current()->plain;QVERIFY(plain);

    // 1. Outline sidebar is hidden by default; toggling it performs on-demand aggregation.
    auto outlineSidebar=win.findChild<QWidget*>(QStringLiteral("outlineSidebar"));
    auto outlineTree=win.findChild<QTreeWidget*>(QStringLiteral("outlineTree"));
    auto outlineCount=win.findChild<QLabel*>(QStringLiteral("outlineCount"));
    auto outlineSort=win.findChild<QToolButton*>(QStringLiteral("outlineSort"));
    auto outlineRefresh=win.findChild<QToolButton*>(QStringLiteral("outlineRefresh"));
    auto outlineFilter=win.findChild<QLineEdit*>(QStringLiteral("outlineFilter"));
    auto outlineAct=win.findChild<QAction*>(QStringLiteral("outlinePanelAction"));
    QVERIFY(outlineSidebar&&outlineTree&&outlineCount&&outlineSort&&outlineRefresh&&outlineFilter&&outlineAct);
    QVERIFY(!outlineSidebar->isVisible());

    outlineAct->trigger();
    QApplication::processEvents();
    QVERIFY(outlineSidebar->isVisible());
    // 4 dates + 2 section separators = 6 entries; # comment & Java log are ignored!
    QCOMPARE(outlineCount->text(),QStringLiteral("6 项"));
    // Reverse order (newest month first): 2026-12, 2026-11, 2026-10, 前置章节
    QCOMPARE(outlineTree->topLevelItemCount(),4);
    QVERIFY(outlineTree->topLevelItem(0)->text(0).startsWith(QStringLiteral("2026-12")));
    QVERIFY(outlineTree->topLevelItem(1)->text(0).startsWith(QStringLiteral("2026-11")));
    // Duplicate date 2026-11-18 keeps both entries; earlier one has child section "数据库连接池排查".
    QCOMPARE(outlineTree->topLevelItem(1)->childCount(),2);
    QCOMPARE(outlineTree->topLevelItem(1)->child(1)->childCount(),1);
    QCOMPARE(outlineTree->topLevelItem(1)->child(1)->child(0)->text(0),QStringLiteral("数据库连接池排查"));

    // 2. Click jump navigates to exact line.
    auto decItem=outlineTree->topLevelItem(0)->child(0);QVERIFY(decItem);
    emit outlineTree->itemClicked(decItem,0);
    QCOMPARE(plain->textCursor().block().text(),QStringLiteral("====================== 2026-12-09 ======================"));

    // 3. Filter works in-memory without dropping entries.
    outlineFilter->setText(QStringLiteral("数据库连接池"));
    QApplication::processEvents();
    QVERIFY(outlineTree->topLevelItem(0)->isHidden());
    QVERIFY(!outlineTree->topLevelItem(1)->isHidden());
    outlineFilter->clear();
    QApplication::processEvents();
    QVERIFY(!outlineTree->topLevelItem(0)->isHidden());

    // 4. Sort toggle switches to chronological document order.
    outlineSort->click();
    QApplication::processEvents();
    QVERIFY(outlineTree->topLevelItem(0)->text(0).startsWith(QStringLiteral("前置章节")));
    QVERIFY(outlineTree->topLevelItem(1)->text(0).startsWith(QStringLiteral("2026-10")));

    // 5. On-demand behavior: manual typing does NOT re-scan until Refresh or Save.
    plain->moveCursor(QTextCursor::End);
    plain->insertPlainText(QStringLiteral("\n====================== 2026-12-15 ======================\n手写条目\n"));
    QApplication::processEvents();
    QCOMPARE(outlineCount->text(),QStringLiteral("6 项"));
    outlineRefresh->click();
    QApplication::processEvents();
    QCOMPARE(outlineCount->text(),QStringLiteral("7 项"));

    // 6. Inserting date separator via helper/context action immediately updates outline & is single-step undoable.
    plain->moveCursor(QTextCursor::End);
    const QDate fixedDate(2026,12,16);
    plain->insertDateSeparator(fixedDate);
    QApplication::processEvents();
    QVERIFY(plain->toPlainText().contains(QStringLiteral("====================== 2026-12-16 ======================")));
    QCOMPARE(outlineCount->text(),QStringLiteral("8 项"));
    plain->undo();
    QVERIFY(!plain->toPlainText().contains(QStringLiteral("====================== 2026-12-16 ======================")));
    outlineRefresh->click();
    QCOMPARE(outlineCount->text(),QStringLiteral("7 项"));

    // 7. Section separator & timestamp insertion.
    plain->moveCursor(QTextCursor::End);
    plain->insertSectionSeparator();
    QVERIFY(plain->textCursor().block().text()==QStringLiteral("=====  ====="));
    plain->insertPlainText(QStringLiteral("晚间总结"));
    QCOMPARE(plain->textCursor().block().text(),QStringLiteral("===== 晚间总结 ====="));
    plain->moveCursor(QTextCursor::End);
    plain->insertPlainText(QStringLiteral("\n"));
    plain->insertTimestamp(QDateTime(QDate(2026,12,16),QTime(10,30,45)));
    QVERIFY(plain->toPlainText().endsWith(QStringLiteral("2026-12-16 10:30:45")));

    // 8. Saving refreshes the outline automatically when panel is open.
    QVERIFY(win.saveCurrent());
    QCOMPARE(outlineCount->text(),QStringLiteral("8 项"));

    // 9. Rich Markdown editor also supports date separator insertion & outline aggregation.
    win.newNote(false,false);
    auto rich=win.current()->rich;QVERIFY(rich);
    rich->insertDateSeparator(fixedDate);
    QApplication::processEvents();
    QVERIFY(rich->toPlainText().contains(QStringLiteral("====================== 2026-12-16 ======================")));
    QCOMPARE(outlineCount->text(),QStringLiteral("1 项"));

    win.close();
}

namespace {

class MockAiServer : public QObject {
public:
    QTcpServer server;
    QString lastPath;
    QMap<QString, QString> lastHeaders;
    QByteArray lastBody;

    bool start() {
        QObject::connect(&server, &QTcpServer::newConnection, this, [this] {
            while (auto *sock = server.nextPendingConnection()) {
                auto *buf = new QByteArray;
                auto *handled = new bool(false);
                QObject::connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf, handled] {
                    if (*handled) return;
                    buf->append(sock->readAll());
                    const qsizetype hdrEnd = buf->indexOf("\r\n\r\n");
                    if (hdrEnd < 0) return;

                    const QByteArray headerBlock = buf->left(hdrEnd);
                    const QList<QByteArray> lines = headerBlock.split('\n');
                    if (lines.isEmpty()) return;
                    const QList<QByteArray> reqLine = lines.first().trimmed().split(' ');
                    if (reqLine.size() < 2) return;

                    int contentLength = 0;
                    QMap<QString, QString> headers;
                    for (int i = 1; i < lines.size(); ++i) {
                        const QByteArray line = lines[i].trimmed();
                        const qsizetype colon = line.indexOf(':');
                        if (colon > 0) {
                            const QString k = QString::fromLatin1(line.left(colon).trimmed().toLower());
                            const QString v = QString::fromUtf8(line.mid(colon + 1).trimmed());
                            headers.insert(k, v);
                            if (k == QStringLiteral("content-length")) contentLength = v.toInt();
                        }
                    }

                    const QByteArray body = buf->mid(hdrEnd + 4);
                    if (body.size() < contentLength) return;

                    *handled = true;
                    lastPath = QString::fromLatin1(reqLine[1]);
                    lastHeaders = headers;
                    lastBody = body.left(contentLength);
                    respond(sock);
                });
                QObject::connect(sock, &QTcpSocket::disconnected, sock, [sock, buf, handled] {
                    delete buf;
                    delete handled;
                    sock->deleteLater();
                });
            }
        });
        return server.listen(QHostAddress::LocalHost, 0);
    }

    QString baseUrl() const {
        return QStringLiteral("http://127.0.0.1:%1/v1").arg(server.serverPort());
    }

private:
    void writeSimpleJson(QTcpSocket *sock, const QByteArray &statusLine, const QByteArray &json) {
        QByteArray resp = "HTTP/1.1 " + statusLine + "\r\n"
            + "Content-Type: application/json\r\n"
            + "Content-Length: " + QByteArray::number(json.size()) + "\r\n"
            + "Connection: close\r\n\r\n" + json;
        sock->write(resp);
        sock->flush();
        sock->disconnectFromHost();
    }

    void writeSseChunks(QTcpSocket *sock, const QList<QByteArray> &chunks) {
        QByteArray header = "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream; charset=utf-8\r\n"
            "Cache-Control: no-cache\r\n"
            "Connection: close\r\n\r\n";
        sock->write(header);
        sock->flush();
        for (int i = 0; i < chunks.size(); ++i) {
            const QByteArray chunk = chunks[i];
            const bool isLast = (i + 1 == chunks.size());
            QPointer<QTcpSocket> weak(sock);
            QTimer::singleShot(10 * (i + 1), sock, [weak, chunk, isLast] {
                if (!weak) return;
                weak->write(chunk);
                weak->flush();
                if (isLast) weak->disconnectFromHost();
            });
        }
    }

    void respond(QTcpSocket *sock) {
        if (lastPath == QStringLiteral("/v1/models")) {
            writeSimpleJson(sock,
                            QByteArrayLiteral("200 OK"),
                            QByteArrayLiteral(R"({"object":"list","data":[{"id":"mock-reasoner"},{"id":"mock-fast"}]})"));
            return;
        }

        if (lastPath == QStringLiteral("/v1/chat/completions")) {
            if (lastHeaders.value(QStringLiteral("authorization")).contains(QStringLiteral("bad-key"))) {
                writeSimpleJson(sock,
                                QByteArrayLiteral("401 Unauthorized"),
                                QByteArrayLiteral(R"({"error":{"message":"Invalid API key"}})"));
                return;
            }
            const QJsonObject reqObj = QJsonDocument::fromJson(lastBody).object();
            if (!reqObj.value(QStringLiteral("stream")).toBool(true)) {
                writeSimpleJson(sock,
                                QByteArrayLiteral("200 OK"),
                                QByteArrayLiteral(R"({"choices":[{"message":{"content":"OK"}}],"usage":{"prompt_tokens":5,"completion_tokens":2,"total_tokens":7}})"));
                return;
            }
            QString allUserText;
            bool hasToolResult = false;
            QString toolOutput;
            for (const auto &mv : reqObj.value(QStringLiteral("messages")).toArray()) {
                const QJsonObject mo = mv.toObject();
                const QString role = mo.value(QStringLiteral("role")).toString();
                if (role == QStringLiteral("user")) allUserText += mo.value(QStringLiteral("content")).toString() + u'\n';
                if (role == QStringLiteral("tool")) {
                    hasToolResult = true;
                    toolOutput = mo.value(QStringLiteral("content")).toString();
                }
            }
            // Multi-turn tool-calling mock: if user message asks about docker and tools are present, invoke search_workspace!
            if (allUserText.contains(QStringLiteral("docker")) && reqObj.contains(QStringLiteral("tools"))) {
                if (!hasToolResult) {
                    writeSseChunks(sock, {
                        QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"id\":\"call_ws_1\",\"type\":\"function\",\"function\":{\"name\":\"search_workspace\",\"arguments\":\"{\\\"query\\\":\"}}]}}]}\n\n"),
                        QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,\"function\":{\"arguments\":\"\\\"docker\\\"}\"}}]}}],\"usage\":{\"prompt_tokens\":20,\"completion_tokens\":10,\"total_tokens\":30}}\n\n"),
                        QByteArrayLiteral("data: [DONE]\n\n")
                    });
                    return;
                }
                const QString reply = toolOutput.contains(QStringLiteral("docker compose up -d"))
                    ? QStringLiteral("已在工作区找到常用命令：`docker compose up -d`。")
                    : QStringLiteral("未找到相关命令。");
                const QByteArray payload = QJsonDocument(QJsonObject{
                    {QStringLiteral("choices"), QJsonArray{QJsonObject{
                        {QStringLiteral("delta"), QJsonObject{{QStringLiteral("content"), reply}}}
                    }}},
                    {QStringLiteral("usage"), QJsonObject{
                        {QStringLiteral("prompt_tokens"), 25},
                        {QStringLiteral("completion_tokens"), 12},
                        {QStringLiteral("total_tokens"), 37}
                    }}
                }).toJson(QJsonDocument::Compact);
                writeSseChunks(sock, {
                    QByteArrayLiteral("data: ") + payload + QByteArrayLiteral("\n\n"),
                    QByteArrayLiteral("data: [DONE]\n\n")
                });
                return;
            }
            const QString bodyText = QString::fromUtf8(lastBody);
            if (bodyText.contains(QStringLiteral("Mermaid")) || bodyText.contains(QStringLiteral("flowchart"))) {
                writeSseChunks(sock, {
                    QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"content\":\"```mermaid\\nflowchart TD\\n\"}}]}\n\n"),
                    QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"content\":\"    A[开始] --> B[完成]\\n```\"}}],\"usage\":{\"prompt_tokens\":12,\"completion_tokens\":14,\"total_tokens\":26}}\n\n"),
                    QByteArrayLiteral("data: [DONE]\n\n")
                });
                return;
            }
            writeSseChunks(sock, {
                QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"分析需求\"}}]}\n\n"),
                QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"content\":\"你好，\"}}]}\n\n"),
                QByteArrayLiteral("data: {\"choices\":[{\"delta\":{\"content\":\"这是 AI 回复。\"}}],\"usage\":{\"prompt_tokens\":10,\"completion_tokens\":8,\"total_tokens\":18}}\n\n"),
                QByteArrayLiteral("data: [DONE]\n\n")
            });
            return;
        }

        if (lastPath == QStringLiteral("/v1/messages")) {
            if (lastHeaders.value(QStringLiteral("x-api-key")) != QStringLiteral("sk-ant-valid")) {
                writeSimpleJson(sock,
                                QByteArrayLiteral("401 Unauthorized"),
                                QByteArrayLiteral(R"({"type":"error","error":{"message":"Invalid x-api-key"}})"));
                return;
            }
            writeSseChunks(sock, {
                QByteArrayLiteral("event: message_start\ndata: {\"type\":\"message_start\",\"message\":{\"usage\":{\"input_tokens\":15}}}\n\n"),
                QByteArrayLiteral("event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"thinking_delta\",\"thinking\":\"先核对参数\"}}\n\n"),
                QByteArrayLiteral("event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"Claude 流式\"}}\n\n"),
                QByteArrayLiteral("event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"响应成功\"}}\n\n"),
                QByteArrayLiteral("event: message_delta\ndata: {\"type\":\"message_delta\",\"usage\":{\"output_tokens\":9}}\n\n"),
                QByteArrayLiteral("event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n")
            });
            return;
        }

        writeSimpleJson(sock, QByteArrayLiteral("404 Not Found"), QByteArrayLiteral(R"({"error":{"message":"Not found"}})"));
    }
};

} // namespace

void NativeTests::aiConfigAndDpapi() {
    QTemporaryDir cfgDir(QDir::current().filePath(QStringLiteral(".test-workspaces/aicfg-XXXXXX")));
    QVERIFY(cfgDir.isValid());

    // 1. Default presets and built-in prompt templates are populated.
    QVERIFY(Ai::builtInPresets().size() >= 10);
    QVERIFY(Ai::builtInPromptTemplates().size() >= 8);

    AiConfig cfg = AiConfigStore::defaultConfig();
    QVERIFY(!cfg.profiles.isEmpty());
    cfg.profiles[0].apiKey = QStringLiteral("sk-secret-unit-test-1234567890");
    cfg.proxy.mode = AiProxyMode::Custom;
    cfg.proxy.host = QStringLiteral("127.0.0.1");
    cfg.proxy.port = 7890;
    cfg.proxy.password = QStringLiteral("proxy-secret-xyz");

    AiPromptTemplate custom;
    custom.id = QStringLiteral("tpl_custom_review");
    custom.name = QStringLiteral("代码评审");
    custom.category = QStringLiteral("selection");
    custom.systemPrompt = QStringLiteral("Review code concisely");
    custom.userPromptTemplate = QStringLiteral("请评审：\n{{selection}}");
    custom.builtin = false;
    cfg.prompts.append(custom);

    QString saveErr;
    QVERIFY2(AiConfigStore::save(cfgDir.path(), cfg, &saveErr), qPrintable(saveErr));

    // 2. Verify raw file on disk never stores plaintext API key or proxy password.
    QFile rawFile(AiConfigStore::configFilePath(cfgDir.path()));
    QVERIFY(rawFile.open(QIODevice::ReadOnly));
    const QByteArray rawBytes = rawFile.readAll();
    QVERIFY(!rawBytes.contains("sk-secret-unit-test-1234567890"));
    QVERIFY(!rawBytes.contains("proxy-secret-xyz"));
#ifdef Q_OS_WIN
    QVERIFY(rawBytes.contains("dpapi:"));
#endif

    // 3. Reloading restores exact decrypted secrets and custom templates.
    QString warn;
    const AiConfig loaded = AiConfigStore::load(cfgDir.path(), &warn);
    QVERIFY(warn.isEmpty());
    QCOMPARE(loaded.profiles.first().apiKey, QStringLiteral("sk-secret-unit-test-1234567890"));
    QCOMPARE(loaded.proxy.password, QStringLiteral("proxy-secret-xyz"));
    bool foundCustom = false;
    for (const auto &tpl : loaded.prompts) {
        if (tpl.id == QStringLiteral("tpl_custom_review") && tpl.name == QStringLiteral("代码评审")) {
            foundCustom = true;
            break;
        }
    }
    QVERIFY(foundCustom);
}

void NativeTests::aiClientProtocolsMock() {
    MockAiServer server;
    QVERIFY(server.start());

    AiProxyConfig noProxy;
    noProxy.mode = AiProxyMode::None;

    // 1. OpenAI Compatible SSE streaming (reasoning_content + content + usage).
    {
        AiClient client;
        AiProfile prof;
        prof.protocol = AiProtocol::OpenAiCompatible;
        prof.baseUrl = server.baseUrl();
        prof.apiKey = QStringLiteral("sk-openai-mock");
        prof.model = QStringLiteral("mock-reasoner");

        AiRequest req;
        req.profile = prof;
        req.systemPrompt = QStringLiteral("你是助手");
        req.messages.append(AiMessage{QStringLiteral("user"), QStringLiteral("测试问题"), {}, {}, {}, {}});
        req.stream = true;

        QString streamedText, streamedReason, finalText, finalReason;
        AiUsage finalUsage;
        QSignalSpy doneSpy(&client, &AiClient::chatFinished);
        QSignalSpy failSpy(&client, &AiClient::chatFailed);
        connect(&client, &AiClient::chunkReceived, &client, [&](const QString &c, const QString &r) {
            streamedText += c;
            streamedReason += r;
        });
        connect(&client, &AiClient::chatFinished, &client, [&](const QString &c, const QString &r, const AiUsage &u) {
            finalText = c;
            finalReason = r;
            finalUsage = u;
        });

        client.sendChat(req, noProxy);
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 5000);
        QCOMPARE(failSpy.count(), 0);
        QCOMPARE(server.lastHeaders.value(QStringLiteral("authorization")), QStringLiteral("Bearer sk-openai-mock"));
        QCOMPARE(streamedReason, QStringLiteral("分析需求"));
        QCOMPARE(streamedText, QStringLiteral("你好，这是 AI 回复。"));
        QCOMPARE(finalText, streamedText);
        QCOMPARE(finalReason, streamedReason);
        QCOMPARE(finalUsage.totalTokens, 18);
    }

    // 2. OpenAI /models fetch & testConnection.
    {
        AiClient client;
        AiProfile prof;
        prof.protocol = AiProtocol::OpenAiCompatible;
        prof.baseUrl = server.baseUrl();
        prof.apiKey = QStringLiteral("sk-openai-mock");
        prof.model = QStringLiteral("mock-fast");

        QStringList fetched;
        QSignalSpy modelSpy(&client, &AiClient::modelsFetched);
        connect(&client, &AiClient::modelsFetched, &client, [&](const QStringList &m) { fetched = m; });
        client.fetchModels(prof, noProxy);
        QTRY_COMPARE_WITH_TIMEOUT(modelSpy.count(), 1, 5000);
        QVERIFY(fetched.contains(QStringLiteral("mock-fast")));
        QVERIFY(fetched.contains(QStringLiteral("mock-reasoner")));

        bool testOk = false;
        QSignalSpy connSpy(&client, &AiClient::connectionTested);
        connect(&client, &AiClient::connectionTested, &client, [&](bool ok, const QString &) { testOk = ok; });
        client.testConnection(prof, noProxy);
        QTRY_COMPARE_WITH_TIMEOUT(connSpy.count(), 1, 5000);
        QVERIFY(testOk);
    }

    // 3. Anthropic Messages SSE streaming (thinking_delta + text_delta + headers).
    {
        AiClient client;
        AiProfile prof;
        prof.protocol = AiProtocol::Anthropic;
        prof.baseUrl = server.baseUrl();
        prof.apiKey = QStringLiteral("sk-ant-valid");
        prof.model = QStringLiteral("claude-sonnet-4-20250514");

        AiRequest req;
        req.profile = prof;
        req.systemPrompt = QStringLiteral("Anthropic system");
        req.messages.append(AiMessage{QStringLiteral("user"), QStringLiteral("你好"), {}, {}, {}, {}});
        req.stream = true;

        QString finalText, finalReason;
        AiUsage usage;
        QSignalSpy doneSpy(&client, &AiClient::chatFinished);
        connect(&client, &AiClient::chatFinished, &client, [&](const QString &c, const QString &r, const AiUsage &u) {
            finalText = c;
            finalReason = r;
            usage = u;
        });
        client.sendChat(req, noProxy);
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 5000);
        QCOMPARE(server.lastHeaders.value(QStringLiteral("x-api-key")), QStringLiteral("sk-ant-valid"));
        QCOMPARE(server.lastHeaders.value(QStringLiteral("anthropic-version")), QStringLiteral("2023-06-01"));
        QCOMPARE(finalReason, QStringLiteral("先核对参数"));
        QCOMPARE(finalText, QStringLiteral("Claude 流式响应成功"));
        QCOMPARE(usage.promptTokens, 15);
        QCOMPARE(usage.completionTokens, 9);
        QCOMPARE(usage.totalTokens, 24);
    }

    // 4. HTTP 401 error reporting.
    {
        AiClient client;
        AiProfile prof;
        prof.protocol = AiProtocol::OpenAiCompatible;
        prof.baseUrl = server.baseUrl();
        prof.apiKey = QStringLiteral("bad-key");
        prof.model = QStringLiteral("mock-fast");

        AiRequest req;
        req.profile = prof;
        req.messages.append(AiMessage{QStringLiteral("user"), QStringLiteral("hi"), {}, {}, {}, {}});

        QString errMsg;
        QSignalSpy failSpy(&client, &AiClient::chatFailed);
        connect(&client, &AiClient::chatFailed, &client, [&](const QString &e) { errMsg = e; });
        client.sendChat(req, noProxy);
        QTRY_COMPARE_WITH_TIMEOUT(failSpy.count(), 1, 5000);
        QVERIFY(errMsg.contains(QStringLiteral("401")));
        QVERIFY(errMsg.contains(QStringLiteral("Invalid API key")));
    }

    // 5. Mermaid code extraction helper.
    QCOMPARE(Ai::extractMermaidCode(QStringLiteral("说明：\n```mermaid\nflowchart TD\nA-->B\n```\n结束")),
             QStringLiteral("flowchart TD\nA-->B"));
    QCOMPARE(Ai::extractMermaidCode(QStringLiteral("flowchart LR\nX[一] --> Y[二]")),
             QStringLiteral("flowchart LR\nX[一] --> Y[二]"));
}

void NativeTests::aiPanelSelectionAndMermaid() {
    MockAiServer server;
    QVERIFY(server.start());

    QTemporaryDir work(QDir::current().filePath(QStringLiteral(".test-workspaces/ai-ui-XXXXXX")));
    QTemporaryDir cfgDir(QDir::current().filePath(QStringLiteral(".test-workspaces/ai-cfg-XXXXXX")));
    QVERIFY(work.isValid() && cfgDir.isValid());

    AiConfig cfg = AiConfigStore::defaultConfig();
    cfg.profiles[0].name = QStringLiteral("本地 Mock");
    cfg.profiles[0].protocol = AiProtocol::OpenAiCompatible;
    cfg.profiles[0].baseUrl = server.baseUrl();
    cfg.profiles[0].apiKey = QStringLiteral("sk-mock");
    cfg.profiles[0].model = QStringLiteral("mock-reasoner");
    cfg.proxy.mode = AiProxyMode::None;
    QVERIFY(AiConfigStore::save(cfgDir.path(), cfg));

    MainWindow win(work.path(), true);
    win.setAiConfigDirectory(cfgDir.path());
    win.resize(1300, 820);
    win.show();
    win.newNote(true, false);
    auto *plain = win.current()->plain;
    QVERIFY(plain);
    plain->setPlainText(QStringLiteral("第一段原文\n待优化段落\n结尾段"));

    // 1. Toggle right-side AI panel, stream a reply, insert into cursor (single-step undoable), and create temp note.
    auto *aiAct = win.findChild<QAction *>(QStringLiteral("aiPanelAction"));
    QVERIFY(aiAct);
    QVERIFY(!win.aiPanel()->isVisible());
    aiAct->trigger();
    QApplication::processEvents();
    QVERIFY(win.aiPanel()->isVisible());

    QSignalSpy replySpy(win.aiPanel(), &AiPanel::replyCompleted);
    win.aiPanel()->sendUserMessage(QStringLiteral("请帮我总结"));
    QTRY_COMPARE_WITH_TIMEOUT(replySpy.count(), 1, 5000);
    QCOMPARE(win.aiPanel()->lastAssistantReply(), QStringLiteral("你好，这是 AI 回复。"));
    QCOMPARE(win.aiPanel()->lastAssistantReasoning(), QStringLiteral("分析需求"));

    plain->moveCursor(QTextCursor::End);
    auto *insertBtn = win.aiPanel()->findChild<QPushButton *>(QStringLiteral("aiInsertBtn"));
    QVERIFY(insertBtn && insertBtn->isEnabled());
    insertBtn->click();
    QVERIFY(plain->toPlainText().endsWith(QStringLiteral("你好，这是 AI 回复。")));
    plain->undo();
    QCOMPARE(plain->toPlainText(), QStringLiteral("第一段原文\n待优化段落\n结尾段"));

    const int tabsBefore = win.tabWidget()->count();
    auto *newNoteBtn = win.aiPanel()->findChild<QPushButton *>(QStringLiteral("aiNewNoteBtn"));
    QVERIFY(newNoteBtn && newNoteBtn->isEnabled());
    newNoteBtn->click();
    QCOMPARE(win.tabWidget()->count(), tabsBefore + 1);
    QVERIFY(win.current()->draft);
    QVERIFY(win.current()->rich && win.current()->rich->toPlainText().contains(QStringLiteral("这是 AI 回复")));

    // Switch back to the TXT tab for Phase 2 selection replacement test.
    win.tabWidget()->setCurrentIndex(0);
    QApplication::processEvents();
    plain = win.current()->plain;
    QVERIFY(plain);

    // 2. Phase 2: Selection quick action dialog with streaming preview & single-step Ctrl+Z undo.
    QTextCursor selCur = plain->textCursor();
    const int selStart = plain->toPlainText().indexOf(QStringLiteral("待优化段落"));
    QVERIFY(selStart >= 0);
    selCur.setPosition(selStart);
    selCur.setPosition(selStart + 5, QTextCursor::KeepAnchor);
    plain->setTextCursor(selCur);

    QTimer::singleShot(120, [&] {
        auto *dlg = qobject_cast<AiSelectionDialog *>(QApplication::activeModalWidget());
        if (!dlg) return;
        auto *replaceBtn = dlg->findChild<QPushButton *>(QStringLiteral("aiSelectionReplace"));
        QElapsedTimer waitTimer;
        waitTimer.start();
        while (replaceBtn && !replaceBtn->isEnabled() && waitTimer.elapsed() < 4000) {
            QApplication::processEvents();
            QTest::qWait(20);
        }
        if (replaceBtn && replaceBtn->isEnabled()) replaceBtn->click();
    });
    win.runAiOnSelection(cfg.prompts.first());
    QCOMPARE(plain->toPlainText(), QStringLiteral("第一段原文\n你好，这是 AI 回复。\n结尾段"));
    plain->undo();
    QCOMPARE(plain->toPlainText(), QStringLiteral("第一段原文\n待优化段落\n结尾段"));

    // 3. Phase 2: Mermaid AI generation & syntax-error auto-fix (both single-step undoable).
    plain->moveCursor(QTextCursor::End);
    win.aiGenerateFlowchart(QStringLiteral("从开始流转到完成"));
    QTRY_VERIFY_WITH_TIMEOUT(plain->toPlainText().contains(QStringLiteral("A[开始] --> B[完成]")), 5000);
    plain->undo();
    QCOMPARE(plain->toPlainText(), QStringLiteral("第一段原文\n待优化段落\n结尾段"));

    // Broken Mermaid block -> aiFixFlowchart replaces it cleanly.
    const QString brokenDoc = QStringLiteral("```mermaid\nflowchart TD\n    A[开始] --->> B\n```\n");
    plain->setPlainText(brokenDoc);
    const QString brokenSource = QStringLiteral("flowchart TD\n    A[开始] --->> B");
    win.aiFixFlowchart(0, brokenSource, QStringLiteral("Syntax error in text"), win.current()->path);
    QTRY_VERIFY_WITH_TIMEOUT(plain->toPlainText().contains(QStringLiteral("A[开始] --> B[完成]")), 5000);
    plain->undo();
    QCOMPARE(plain->toPlainText(), brokenDoc);

    win.close();
}

void NativeTests::aiSmartContextAndWorkspaceTools() {
    // 1. Smart date-section parser & extractor on a large 60k-char daily log using both --- and === separators.
    QString bigLog;
    bigLog += QStringLiteral("2025-01-01 10:12:33.120 [INFO] app - 普通程序日志行不应作为日期分段\n");
    bigLog += QStringLiteral("====================== 2025-05-01 ======================\n");
    bigLog += QStringLiteral("很早之前的历史记录内容\n").repeated(2500);
    bigLog += QStringLiteral("---------------------------------------- 2026-11-18 ----------------------------------------\n");
    bigLog += QStringLiteral("十一月完成数据库连接池优化\n");
    bigLog += QStringLiteral("---------------------------------------- 2026-12-03 ----------------------------------------\n");
    bigLog += QStringLiteral("十二月第一周完成地图大类互斥逻辑\n");
    bigLog += QStringLiteral("---------------------------------------- 2026-12-16 ----------------------------------------\n");
    bigLog += QStringLiteral("代办：1、一张图初始化展示逻辑；2、基础数据图例放到右上角\n");

    const QDate fixedToday(2026, 12, 16);
    const auto sections = Ai::parseDateSections(bigLog);
    QCOMPARE(sections.size(), 4);
    QCOMPARE(sections.last().date, QDate(2026, 12, 16));

    // Monthly report query ("这个月月报") extracts ONLY 2026-12 entries, NOT 2025 history!
    const auto decCtx = Ai::extractSmartDocumentContext(
        bigLog, QStringLiteral("每日工作记录.txt"), QStringLiteral("根据当前txt给我做下这个月月报"), 2505, 8000, fixedToday);
    QVERIFY(decCtx.content.contains(QStringLiteral("地图大类互斥逻辑")));
    QVERIFY(decCtx.content.contains(QStringLiteral("基础数据图例放到右上角")));
    QVERIFY(!decCtx.content.contains(QStringLiteral("很早之前的历史记录内容")));
    QVERIFY(!decCtx.content.contains(QStringLiteral("数据库连接池优化")));
    QVERIFY(decCtx.summary.contains(QStringLiteral("2026-12")));

    // Previous month query ("上个月") extracts 2026-11 entry!
    const auto novCtx = Ai::extractSmartDocumentContext(
        bigLog, QStringLiteral("每日工作记录.txt"), QStringLiteral("上个月做了什么优化"), 2505, 8000, fixedToday);
    QVERIFY(novCtx.content.contains(QStringLiteral("数据库连接池优化")));
    QVERIFY(!novCtx.content.contains(QStringLiteral("基础数据图例放到右上角")));

    // General query without date extracts latest tail + date index (never stale line 1!).
    const auto tailCtx = Ai::extractSmartDocumentContext(
        bigLog, QStringLiteral("每日工作记录.txt"), QStringLiteral("帮我看看最近的待办"), 2505, 8000, fixedToday);
    QVERIFY(tailCtx.content.contains(QStringLiteral("基础数据图例放到右上角")));
    QVERIFY(tailCtx.content.contains(QStringLiteral("文档日期索引")));

    // 2. Markdown renderer converts headings, bold, tables, and GitHub alerts into styled HTML.
    const QString renderedHtml = AiPanel::renderMarkdownToHtml(
        QStringLiteral("### 本月汇总\n**核心结论**：`OK`\n\n> [!WARNING]\n> 风险提醒\n\n| 模块 | 进度 |\n| --- | --- |\n| 一张图 | 100% |\n"),
        false);
    QVERIFY(renderedHtml.contains(QStringLiteral("<b>核心结论</b>")));
    QVERIFY(renderedHtml.contains(QStringLiteral("⚠ 警告")));
    QVERIFY(renderedHtml.contains(QStringLiteral("<th")));
    QVERIFY(!renderedHtml.contains(QStringLiteral("**核心结论**")));

    // 3. End-to-end multi-turn workspace tool calling (search_workspace -> final answer) via MockAiServer.
    MockAiServer server;
    QVERIFY(server.start());
    QTemporaryDir work(QDir::current().filePath(QStringLiteral(".test-workspaces/aitools-XXXXXX")));
    QTemporaryDir cfgDir(QDir::current().filePath(QStringLiteral(".test-workspaces/aitools-cfg-XXXXXX")));
    QVERIFY(work.isValid() && cfgDir.isValid());
    QVERIFY(QDir(work.path()).mkpath(QStringLiteral("1-资料")));
    {
        QFile f(work.filePath(QStringLiteral("1-资料/docker命令.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("常用部署命令：\ndocker compose up -d\n");
    }

    AiConfig cfg = AiConfigStore::defaultConfig();
    cfg.profiles[0].baseUrl = server.baseUrl();
    cfg.profiles[0].apiKey = QStringLiteral("sk-mock");
    cfg.profiles[0].model = QStringLiteral("mock-tool");
    cfg.proxy.mode = AiProxyMode::None;
    QVERIFY(AiConfigStore::save(cfgDir.path(), cfg));

    MainWindow win(work.path(), true);
    win.setAiConfigDirectory(cfgDir.path());
    win.resize(1300, 820);
    win.show();
    win.newNote(true, false);

    // Document context & workspace tools are enabled by default!
    auto *docCheck = win.aiPanel()->findChild<QCheckBox *>(QStringLiteral("aiIncludeDocument"));
    auto *toolCheck = win.aiPanel()->findChild<QCheckBox *>(QStringLiteral("aiEnableTools"));
    QVERIFY(docCheck && docCheck->isChecked());
    QVERIFY(toolCheck && toolCheck->isChecked());

    QSignalSpy replySpy(win.aiPanel(), &AiPanel::replyCompleted);
    win.aiPanel()->sendUserMessage(QStringLiteral("帮我查一下工作区里的 docker 部署命令"));
    QTRY_COMPARE_WITH_TIMEOUT(replySpy.count(), 1, 5000);
    QVERIFY(win.aiPanel()->lastAssistantReply().contains(QStringLiteral("docker compose up -d")));

    win.close();
}
QTEST_MAIN(NativeTests)
#include "tests.moc"
