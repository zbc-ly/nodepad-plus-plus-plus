#include "storage.h"
#include <QtWidgets>

namespace Storage {
QString lastWorkspace(const QString &applicationDirectory) {
    QFile file(QDir(applicationDirectory).filePath(QStringLiteral("nodepad-workspace.json")));
    if(!file.open(QIODevice::ReadOnly)||file.size()>65536)return {};
    const auto path=QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("workspace")).toString();
    const QFileInfo folder(path);
    return !path.isEmpty()&&folder.isDir()?folder.canonicalFilePath():QString();
}
bool rememberWorkspace(const QString &applicationDirectory,const QString &root) {
    const QFileInfo folder(root);if(root.isEmpty()||!folder.isDir())return false;
    const auto path=QDir(applicationDirectory).filePath(QStringLiteral("nodepad-workspace.json"));
    // Never follow a redirected locator outside the application directory.
    if(!withinWorkspace(applicationDirectory,path))return false;
    QSaveFile file(path);const auto bytes=QJsonDocument(QJsonObject{{QStringLiteral("workspace"),folder.canonicalFilePath()}}).toJson();
    return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit();
}
QString chooseWorkspace(QWidget *parent,const QString &initial) {
    // QFileDialog can remember locations through platform settings. The initial
    // workspace chooser deliberately uses only read-only filesystem widgets.
    QDialog dialog(parent);dialog.setWindowTitle(QStringLiteral("nodepad+++ — 选择工作区"));dialog.resize(720,520);
    auto layout=new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QStringLiteral("必须选择一个工作区。笔记、图片、备份和应用设置都保存在该目录内。")));
    auto path=new QLineEdit(initial);path->setPlaceholderText(QStringLiteral("输入目录路径，或在下方选择文件夹"));layout->addWidget(path);
    auto model=new QFileSystemModel(&dialog);model->setReadOnly(true);model->setFilter(QDir::AllDirs|QDir::NoDotAndDotDot);model->setRootPath(QString());
    auto tree=new QTreeView;tree->setModel(model);tree->setHeaderHidden(true);for(int c=1;c<model->columnCount();++c)tree->hideColumn(c);layout->addWidget(tree,1);
    if(!initial.isEmpty()){tree->setCurrentIndex(model->index(initial));tree->scrollTo(model->index(initial));}
    QObject::connect(tree,&QTreeView::clicked,&dialog,[=](const QModelIndex &index){path->setText(model->filePath(index));});
    auto message=new QLabel;message->setObjectName(QStringLiteral("dialogErrorLabel"));layout->addWidget(message);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("使用此工作区"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[=,&dialog]{
        const QFileInfo folder(path->text().trimmed());
        if(!folder.exists()||!folder.isDir()){message->setText(QStringLiteral("请选择已存在的文件夹。"));return;}
        path->setText(folder.canonicalFilePath());dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted?path->text():QString();
}
void configureSettings(const QString &root) {
    const QString settings=QDir(root).filePath(QStringLiteral(".nodepad/settings"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings);
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,settings);
}
QString chooseFile(QWidget *parent,const QString &title,const QString &initial,const QStringList &filters,const QString &saveRoot) {
    const bool saving=!saveRoot.isEmpty();
    QDialog dialog(parent);dialog.setWindowTitle(title);dialog.resize(760,520);auto layout=new QVBoxLayout(&dialog);
    auto path=new QLineEdit(initial);path->setPlaceholderText(QStringLiteral("文件的完整路径"));
    auto model=new QFileSystemModel(&dialog);model->setReadOnly(true);model->setFilter(QDir::AllDirs|QDir::Files|QDir::NoDotAndDotDot);model->setNameFilters(filters);model->setNameFilterDisables(false);
    auto tree=new QTreeView;tree->setModel(model);tree->setColumnWidth(0,420);
    QString folder=QFileInfo(initial).absolutePath();
    if(saving){
        auto row=new QHBoxLayout;row->addWidget(path,1);
        auto up=new QPushButton(QStringLiteral("上一级"));up->setAutoDefault(false);row->addWidget(up);
        auto home=new QPushButton(QStringLiteral("工作区根目录"));home->setAutoDefault(false);
        home->setToolTip(QDir::toNativeSeparators(saveRoot));row->addWidget(home);layout->addLayout(row);
        tree->setRootIsDecorated(false);tree->setItemsExpandable(false);
        QObject::connect(model,&QFileSystemModel::rowsInserted,tree,[=](const QModelIndex &parent,int first,int last){
            for(int row=first;row<=last;++row)
                if(model->fileName(model->index(row,0,parent)).startsWith(u'.'))tree->setRowHidden(row,parent,true);
        });
        // Resolve the containing directory even when the new file does not exist yet.
        auto showFolder=[=,&folder](const QString &dir){
            if(!QFileInfo(dir).isDir()||!withinWorkspace(saveRoot,dir))return;
            const auto index=model->setRootPath(dir);
            if(!index.isValid())return;
            folder=model->filePath(index);
            tree->setRootIndex(index);tree->setCurrentIndex({});tree->scrollToTop();
            up->setEnabled(QDir(folder)!=QDir(saveRoot));
        };
        auto selectFolder=[=,&folder](const QString &dir){
            const auto name=QFileInfo(path->text().trimmed()).fileName();
            showFolder(dir);
            path->setText(QDir(folder).filePath(name.isEmpty()?QFileInfo(initial).fileName():name));
        };
        QObject::connect(home,&QPushButton::clicked,&dialog,[=]{selectFolder(saveRoot);});
        QObject::connect(up,&QPushButton::clicked,&dialog,[=,&folder]{selectFolder(QFileInfo(folder).absolutePath());});
        QObject::connect(tree,&QTreeView::clicked,&dialog,[=](const QModelIndex &index){
            const auto selected=model->filePath(index);
            if(model->isDir(index))selectFolder(selected);
            else path->setText(selected);
        });
        QObject::connect(path,&QLineEdit::textEdited,&dialog,[=,&folder](const QString &text){
            const QFileInfo file(text.trimmed());
            if(file.isAbsolute()&&file.absolutePath()!=folder)showFolder(file.absolutePath());
        });
        const QFileInfo file(initial);
        showFolder(file.dir().exists()&&withinWorkspace(saveRoot,folder)?folder:saveRoot);
        path->setSelection(initial.size()-file.fileName().size(),file.completeBaseName().size());
        path->setFocus();
    }else{
        layout->addWidget(path);model->setRootPath(QString());
        QObject::connect(tree,&QTreeView::clicked,&dialog,[=](const QModelIndex &index){path->setText(model->filePath(index));});
    }
    layout->addWidget(tree,1);
    if(!initial.isEmpty()&&QFileInfo::exists(initial)){
        const auto index=model->index(initial);tree->setCurrentIndex(index);tree->scrollTo(index);
    }
    auto error=new QLabel;error->setObjectName(QStringLiteral("dialogErrorLabel"));layout->addWidget(error);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);buttons->button(QDialogButtonBox::Ok)->setText(saving?QStringLiteral("保存"):QStringLiteral("打开"));buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    auto accept=[=,&dialog,&folder]{
        const auto input=path->text().trimmed();
        const QFileInfo selected(saving?QDir(folder).absoluteFilePath(input):input);
        if((!saving&&!selected.isFile())||(saving&&(!selected.dir().exists()||selected.isDir()))){
            error->setText(QStringLiteral("请选择有效的文件路径。"));return;
        }
        if(saving&&selected.exists()&&QMessageBox::question(&dialog,QStringLiteral("覆盖文件"),QStringLiteral("目标文件已存在，是否覆盖？"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        path->setText(selected.absoluteFilePath());dialog.accept();
    };
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,accept);
    QObject::connect(tree,&QTreeView::doubleClicked,&dialog,[=](const QModelIndex &index){if(!model->isDir(index))accept();});
    return dialog.exec()==QDialog::Accepted?path->text():QString();
}
}
