#pragma once
#include "theme.h"
#include <QtWidgets>
// Keep QFileSystemModel read-only: only our validated move callback mutates files.
class FileTree : public QTreeView {
public:
    using QTreeView::QTreeView;
    std::function<bool(const QString &,const QString &)> moveFile;
protected:
    bool viewportEvent(QEvent *event) override {
        if(event->type()==QEvent::ToolTip) {
            const auto help=static_cast<QHelpEvent*>(event);const auto index=indexAt(help->pos());
            const auto fs=qobject_cast<QFileSystemModel*>(model());
            if(fs&&index.isValid()) {
                const auto path=fs->filePath(index);
                const bool dark=Theme::isDark();
                const QString titleCol=dark?QStringLiteral("#eceff4"):QStringLiteral("#1f2d26");
                const QString subCol=dark?QStringLiteral("#8b94a3"):QStringLiteral("#6b7c73");
                const auto text=QStringLiteral("<div style=\"line-height:1.45\"><b style=\"color:%1\">%2</b><br/><span style=\"color:%3;font-size:11px\">%4</span></div>")
                    .arg(titleCol,QFileInfo(path).fileName().toHtmlEscaped(),subCol,QDir::toNativeSeparators(path).toHtmlEscaped());
                QToolTip::showText(help->globalPos(),text,viewport(),visualRect(index),15000);
            } else QToolTip::hideText();
            event->accept();return true;
        }
        return QTreeView::viewportEvent(event);
    }
    void drawBranches(QPainter *painter,const QRect &rect,const QModelIndex &index) const override {
        if(!painter||rect.isEmpty()||!index.isValid())return;
        const auto fs=qobject_cast<const QFileSystemModel*>(model());
        const bool dark=Theme::isDark();
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing,true);
        const int step=indentation()>0?indentation():18;
        const QColor guideColor=dark?QColor(QStringLiteral("#232730")):QColor(QStringLiteral("#dfe7e2"));
        for(int x=rect.right()-step*3/2;x>=10;x-=step){
            painter->setPen(QPen(guideColor,1));
            painter->drawLine(x,rect.top(),x,rect.bottom());
        }
        if(fs&&fs->isDir(index)){
            const QRectF arrowBox(rect.right()-16,rect.top(),14,rect.height());
            const QPointF c=arrowBox.center();
            const QColor chevronColor=dark?QColor(QStringLiteral("#8c95a4")):QColor(QStringLiteral("#56695f"));
            painter->setPen(QPen(chevronColor,1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            QPainterPath chevron;
            if(isExpanded(index)){
                chevron.moveTo(c.x()-3.1,c.y()-1.4);chevron.lineTo(c.x(),c.y()+2.0);chevron.lineTo(c.x()+3.1,c.y()-1.4);
            } else {
                chevron.moveTo(c.x()-1.4,c.y()-3.1);chevron.lineTo(c.x()+2.0,c.y());chevron.lineTo(c.x()-1.4,c.y()+3.1);
            }
            painter->drawPath(chevron);
        }
        painter->restore();
    }
    QPoint pressed;
    void mousePressEvent(QMouseEvent *event) override {pressed=event->pos();QTreeView::mousePressEvent(event);}
    void mouseMoveEvent(QMouseEvent *event) override {
        if((event->buttons()&Qt::LeftButton)&&(event->pos()-pressed).manhattanLength()>=QApplication::startDragDistance()) {
            const auto fs=qobject_cast<QFileSystemModel*>(model());const auto index=indexAt(pressed);
            if(fs&&index.isValid()&&!fs->isDir(index)) {
                auto mime=new QMimeData;mime->setUrls({QUrl::fromLocalFile(fs->filePath(index))});
                QDrag drag(this);drag.setMimeData(mime);drag.exec(Qt::MoveAction);return;
            }
        }
        QTreeView::mouseMoveEvent(event);
    }
    void dragEnterEvent(QDragEnterEvent *event) override {if(event->source()==this&&event->mimeData()->hasUrls())event->acceptProposedAction();}
    void dragMoveEvent(QDragMoveEvent *event) override {
        if(event->source()!=this)return;
        const auto fs=qobject_cast<QFileSystemModel*>(model());auto index=indexAt(event->position().toPoint());
        if(!index.isValid())index=rootIndex();else if(!fs->isDir(index))index=index.parent();
        setCurrentIndex(index);event->setDropAction(Qt::MoveAction);event->accept();
    }
    void dropEvent(QDropEvent *event) override {
        if(event->source()!=this||!moveFile||event->mimeData()->urls().size()!=1)return;
        const auto fs=qobject_cast<QFileSystemModel*>(model());auto index=indexAt(event->position().toPoint());
        if(!index.isValid())index=rootIndex();else if(!fs->isDir(index))index=index.parent();
        if(moveFile(event->mimeData()->urls().first().toLocalFile(),fs->filePath(index))){event->setDropAction(Qt::MoveAction);event->accept();}
    }
};
