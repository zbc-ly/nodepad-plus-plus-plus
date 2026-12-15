#pragma once
#include <QtWidgets>
class DocumentTabBar : public QTabBar {
public:
    explicit DocumentTabBar(QWidget *parent=nullptr):QTabBar(parent) {
        setObjectName(QStringLiteral("documentTabBar"));setUsesScrollButtons(true);setExpanding(false);
        configureScrollButtons();
    }
private:
    void configureScrollButtons() {
        for(auto button:findChildren<QToolButton*>()) {
            if(button->objectName()==QStringLiteral("ScrollLeftButton")||button->arrowType()==Qt::LeftArrow){button->setObjectName(QStringLiteral("scrollTabsLeft"));button->setToolTip(QStringLiteral("向左滚动标签"));}
            else if(button->objectName()==QStringLiteral("ScrollRightButton")||button->arrowType()==Qt::RightArrow){button->setObjectName(QStringLiteral("scrollTabsRight"));button->setToolTip(QStringLiteral("向右滚动标签"));}
        }
    }
protected:
    void resizeEvent(QResizeEvent *event) override {QTabBar::resizeEvent(event);configureScrollButtons();}
    QSize tabSizeHint(int index) const override {auto size=QTabBar::tabSizeHint(index);size.setWidth(qBound(98,size.width(),208));return size;}
    QSize minimumTabSizeHint(int index) const override {return tabSizeHint(index);}
    void wheelEvent(QWheelEvent *event) override {
        const auto delta=event->angleDelta().isNull()?event->pixelDelta():event->angleDelta();const int distance=delta.x()?delta.x():delta.y();
        if(!distance){event->ignore();return;}
        for(auto button:findChildren<QToolButton*>())if(button->isVisible()&&button->isEnabled()&&button->objectName()==(distance>0?QStringLiteral("scrollTabsLeft"):QStringLiteral("scrollTabsRight"))){button->click();event->accept();return;}
        event->ignore();
    }
};
class NotebookTabs : public QTabWidget {
public:
    explicit NotebookTabs(QWidget *parent=nullptr):QTabWidget(parent){setTabBar(new DocumentTabBar(this));}
};
