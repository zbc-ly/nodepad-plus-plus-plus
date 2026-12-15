#include "imagehandler.h"
#include "editor.h"
#include <cmath>
namespace {
QImage resource(QTextDocument *document,const QTextImageFormat &format){
    const auto data=document->resource(QTextDocument::ImageResource,QUrl(format.name()));
    if(data.metaType()==QMetaType::fromType<QPixmap>())return data.value<QPixmap>().toImage();
    if(data.metaType()==QMetaType::fromType<QByteArray>())return QImage::fromData(data.toByteArray());
    return data.value<QImage>();
}
QSizeF clampToDocumentWidth(QTextDocument *document,QSizeF desired){
    auto local=static_cast<LocalDocument*>(document);
    // Only clamp on LocalDocument instances owned by NoteEditor when word-wrap is active.
    if(!document||!dynamic_cast<NoteEditor*>(document->parent()))return desired;
    if(!local->clampImagesToWidth)return desired;
    const qreal pageW=document->textWidth();
    const qreal maxAvail=pageW-document->documentMargin()*2.0-4.0;
    if(pageW>0&&maxAvail>=120.0&&desired.width()>maxAvail&&desired.width()>0){
        const qreal scale=maxAvail/desired.width();
        desired.setWidth(maxAvail);
        desired.setHeight(qMax(1.0,desired.height()*scale));
    }
    return desired;
}
}
QSizeF SharpImageHandler::intrinsicSize(QTextDocument *document,int,const QTextFormat &format){
    const auto imageFormat=format.toImageFormat();const auto image=resource(document,imageFormat);
    auto size=image.isNull()?QSizeF(24,24):image.deviceIndependentSize();
    const bool width=imageFormat.hasProperty(QTextFormat::ImageWidth),height=imageFormat.hasProperty(QTextFormat::ImageHeight);
    if(width&&height)return clampToDocumentWidth(document,{imageFormat.width(),imageFormat.height()});
    if(width)return clampToDocumentWidth(document,{imageFormat.width(),size.height()*imageFormat.width()/qMax(1.0,size.width())});
    if(height)return clampToDocumentWidth(document,{size.width()*imageFormat.height()/qMax(1.0,size.height()),imageFormat.height()});
    if(imageFormat.hasProperty(QTextFormat::ImageMaxWidth)){
        const auto maximum=imageFormat.maximumWidth();const auto available=maximum.type()==QTextLength::PercentageLength?(document->pageSize().width()-2*document->documentMargin())*maximum.rawValue()/100:maximum.rawValue();
        if(available>0&&size.width()>available)size*=available/size.width();
    }
    return clampToDocumentWidth(document,size);
}
void SharpImageHandler::drawObject(QPainter *painter,const QRectF &rect,QTextDocument *document,int,const QTextFormat &format){
    const auto image=resource(document,format.toImageFormat());if(image.isNull())return;
    painter->save();painter->setRenderHint(QPainter::SmoothPixmapTransform,true);
    const auto transform=painter->deviceTransform();
    if(std::abs(transform.m12())<0.0001&&std::abs(transform.m21())<0.0001&&transform.m11()>0&&transform.m22()>0){
        const auto physical=transform.mapRect(rect);const QSize pixels(qMax(1,qRound(physical.width())),qMax(1,qRound(physical.height())));
        // A pixel-aligned destination avoids a second interpolation at 125/150% DPI.
        bool invertible=false;const auto inverse=transform.inverted(&invertible);
        const auto target=invertible?inverse.mapRect(QRectF(QPointF(qRound(physical.left()),qRound(physical.top())),pixels)):rect;
        if(pixels==image.size()){
            painter->setRenderHint(QPainter::SmoothPixmapTransform,false);painter->drawImage(target,image,image.rect());painter->restore();return;
        }
        if(qint64(pixels.width())*pixels.height()<=64000000){
            static QCache<QString,QImage> cache(65536); // Shared 64 MiB cap across all open notes.
            const auto key=QStringLiteral("%1/%2/%3").arg(image.cacheKey()).arg(pixels.width()).arg(pixels.height());
            auto scaled=cache.object(key);
            if(!scaled){
                QImage step=image;
                while(step.width()>pixels.width()*2&&step.height()>pixels.height()*2){
                    step=step.scaled(qMax(pixels.width(),(step.width()+1)/2),qMax(pixels.height(),(step.height()+1)/2),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
                }
                auto result=step.size()==pixels?step:step.scaled(pixels,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
                result.setDevicePixelRatio(1);
                auto value=new QImage(result);
                if(cache.insert(key,value,qMax(1,int((result.sizeInBytes()+1023)/1024))))scaled=cache.object(key);
                else {painter->drawImage(target,result,result.rect());painter->restore();return;}
            }
            painter->drawImage(target,*scaled,scaled->rect());painter->restore();return;
        }
    }
    painter->drawImage(rect,image,image.rect());painter->restore();
}
