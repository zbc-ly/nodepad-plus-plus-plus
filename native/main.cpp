#include "window.h"
#include "theme.h"
#include "flowpreview.h"
int main(int argc,char **argv) {
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc,argv);
    app.setOrganizationName(QStringLiteral("nodepad+++"));app.setApplicationName(QStringLiteral("nodepad+++"));
    app.setApplicationDisplayName(QStringLiteral("nodepad+++"));app.setApplicationVersion(QStringLiteral("0.19.2"));
    Theme::apply();
    QCommandLineParser parser;parser.addHelpOption();parser.addVersionOption();
    parser.addOption({QStringLiteral("root"),QStringLiteral("Explicit workspace directory"),QStringLiteral("path")});
    parser.addOption({QStringLiteral("isolated"),QStringLiteral("Skip workspace session restore (diagnostics)")});
    parser.addOption({QStringLiteral("organize-workspace"),QStringLiteral("Consolidate auxiliary directories in an unlocked explicit workspace and exit")});
    parser.addOption({QStringLiteral("verify-startup"),QStringLiteral("Write a diagnostic report inside the workspace and exit"),QStringLiteral("report")});
    parser.addOption({QStringLiteral("verify-flow"),QStringLiteral("Render a local Mermaid diagnostic and exit"),QStringLiteral("report")});
    parser.addPositionalArgument(QStringLiteral("file"),QStringLiteral("Workspace file to open"));parser.process(app);
    if(parser.isSet(QStringLiteral("organize-workspace"))) {
        if(!parser.isSet(QStringLiteral("root")))return 2;
        const auto folder=QFileInfo(parser.value(QStringLiteral("root"))).canonicalFilePath();if(folder.isEmpty()||!QFileInfo(folder).isDir())return 2;
        const auto meta=QDir(folder).filePath(QStringLiteral(".nodepad"));const auto lockPath=QDir(meta).filePath(QStringLiteral("workspace.lock"));
        if(!Storage::withinWorkspace(folder,meta)||!Storage::withinWorkspace(folder,lockPath)||!QDir().mkpath(meta))return 3;
        QLockFile lock(lockPath);if(!lock.tryLock(0))return 4;
        Storage::useWorkspace(folder);QString error;if(!Storage::organizeWorkspace(folder,&error)){qWarning().noquote()<<error;return 1;}return 0;
    }
    if((parser.isSet(QStringLiteral("verify-startup"))||parser.isSet(QStringLiteral("verify-flow")))&&(!parser.isSet(QStringLiteral("isolated"))||!parser.isSet(QStringLiteral("root"))))return 2;
    const auto applicationDirectory=QCoreApplication::applicationDirPath();
    QString selected=parser.isSet(QStringLiteral("root"))?parser.value(QStringLiteral("root")):Storage::lastWorkspace(applicationDirectory);
    if(selected.isEmpty())selected=Storage::chooseWorkspace();
    if(selected.isEmpty())return 0;
    const QString root=QFileInfo(selected).canonicalFilePath();if(root.isEmpty()||!QFileInfo(root).isDir())return 2;
    Storage::useWorkspace(root);Storage::configureSettings(root);
    for(const auto &path:parser.positionalArguments())if(!Storage::withinWorkspace(root,path))return 3;
    const auto reportPath=parser.value(QStringLiteral("verify-startup"));
    if(!reportPath.isEmpty()&&!Storage::withinWorkspace(root,reportPath))return 3;
    const auto flowReport=parser.value(QStringLiteral("verify-flow"));
    if(!flowReport.isEmpty()&&!Storage::withinWorkspace(root,flowReport))return 3;
    if(parser.isSet(QStringLiteral("verify-flow"))){
        FlowWebView web(root);web.resize(1000,760);
        auto finish=[&](QJsonObject result){QSaveFile file(flowReport);const auto bytes=QJsonDocument(result).toJson();const bool written=Storage::writablePath(flowReport)&&file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();app.exit(written&&result.value(QStringLiteral("ok")).toBool()?0:1);};
        QObject::connect(&web,&FlowWebView::rendered,&app,finish);QObject::connect(&web,&FlowWebView::failed,&app,[&](const QString &error){finish({{QStringLiteral("ok"),false},{QStringLiteral("error"),error}});});
        QTimer::singleShot(20000,&app,[&]{finish({{QStringLiteral("ok"),false},{QStringLiteral("error"),QStringLiteral("Preview timed out")}});});
        web.show();web.renderSource(QStringLiteral("flowchart TD\n A[开始] --> B{是否通过？}\n B -- 是 --> C[完成]\n B -- 否 --> A"));return app.exec();
    }
    QElapsedTimer startupTimer;startupTimer.start();
    MainWindow window(root,parser.isSet(QStringLiteral("isolated")));if(!window.workspaceReady())return 2;
    if(!parser.isSet(QStringLiteral("isolated"))) {
        auto remember=[&window,applicationDirectory](const QString &folder){
            if(!Storage::rememberWorkspace(applicationDirectory,folder))QMessageBox::warning(&window,QStringLiteral("nodepad+++"),QStringLiteral("无法记录工作区路径，请确认程序目录可写。当前工作区仍可使用，但下次启动可能需要重新选择。"));
        };
        remember(root);QObject::connect(&window,&MainWindow::workspaceChanged,&window,remember);
    }
    for(auto path:parser.positionalArguments())window.openFile(path);
    window.show();
    if(parser.isSet(QStringLiteral("verify-startup")))QTimer::singleShot(200,&window,[&]{
        auto note=window.current();const bool passed=note&&note->document()->characterCount()>1;
        QJsonObject result{{QStringLiteral("passed"),passed},{QStringLiteral("startupMs"),startupTimer.elapsed()},{QStringLiteral("sourceMode"),note&&note->markdownSource},{QStringLiteral("qtVersion"),QString::fromLatin1(qVersion())},{QStringLiteral("displayName"),QApplication::applicationDisplayName()},{QStringLiteral("windowTitle"),window.windowTitle()},{QStringLiteral("tabs"),window.tabWidget()->count()},{QStringLiteral("characters"),note?note->document()->characterCount()-1:0},{QStringLiteral("applicationDir"),QCoreApplication::applicationDirPath()},{QStringLiteral("workspace"),root}};
        QSaveFile report(reportPath);const auto bytes=QJsonDocument(result).toJson();const bool written=Storage::writablePath(reportPath)&&report.open(QIODevice::WriteOnly)&&report.write(bytes)==bytes.size()&&report.commit();app.exit(passed&&written?0:1);
    });
    return app.exec();
}
