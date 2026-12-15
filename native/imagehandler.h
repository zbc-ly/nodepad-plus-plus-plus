#pragma once
#include <QtWidgets>

// Render from the full-resolution resource; resizing never rewrites image files.
class SharpImageHandler : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)
public:
    explicit SharpImageHandler(QObject *parent=nullptr):QObject(parent){}
    QSizeF intrinsicSize(QTextDocument *document,int position,const QTextFormat &format) override;
    void drawObject(QPainter *painter,const QRectF &rect,QTextDocument *document,int position,const QTextFormat &format) override;
};
