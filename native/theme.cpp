#include "theme.h"
#include <QProxyStyle>
#include <cmath>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Theme {
namespace {
Mode activeMode = Mode::Light;
bool paperExportMode = false;
bool styleInstalled = false;

void syncNativeTitleBar(QWidget *widget) {
#ifdef Q_OS_WIN
    if (!widget || !widget->isWindow()) return;
    const WId wid = widget->internalWinId();
    if (!wid) return;
    using DwmSetWindowAttributeFn = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        QLibrary dwm(QStringLiteral("dwmapi"));
        return reinterpret_cast<DwmSetWindowAttributeFn>(dwm.resolve("DwmSetWindowAttribute"));
    }();
    if (!setAttr) return;
    HWND hwnd = reinterpret_cast<HWND>(wid);
    const BOOL dark = activeMode == Mode::Dark ? TRUE : FALSE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 20H1+ / Win11), fallback 19 for older Win10
    if (FAILED(setAttr(hwnd, 20, &dark, sizeof(dark)))) setAttr(hwnd, 19, &dark, sizeof(dark));
    // 35 = DWMWA_CAPTION_COLOR (Win11 22000+): blend native caption seamlessly into shell
    const COLORREF caption = activeMode == Mode::Dark ? RGB(0x11, 0x12, 0x15) : RGB(0xee, 0xf2, 0xf0);
    setAttr(hwnd, 35, &caption, sizeof(caption));
#else
    Q_UNUSED(widget);
#endif
}

class WindowFrameWatcher final : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (event->type() == QEvent::Show || event->type() == QEvent::WinIdChange) {
            if (auto w = qobject_cast<QWidget *>(watched); w && w->isWindow()) syncNativeTitleBar(w);
        }
        return QObject::eventFilter(watched, event);
    }
};

void drawVectorIcon(QPainter &p, const QString &kind, const QColor &strokeColor, QIcon::Mode mode, bool dark) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const bool disabled = mode == QIcon::Disabled;
    p.setPen(QPen(strokeColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const QColor paperFill = dark ? QColor(QStringLiteral("#1d2129")) : QColor(Qt::white);
    if (kind == QStringLiteral("folder")) {
        QPainterPath path;
        path.moveTo(2.5, 6); path.lineTo(2.5, 4.6); path.quadTo(2.5, 3.5, 3.7, 3.5);
        path.lineTo(7.8, 3.5); path.lineTo(9.8, 5.8); path.lineTo(16.3, 5.8);
        path.quadTo(17.5, 5.8, 17.5, 7); path.lineTo(17.5, 15.2);
        path.quadTo(17.5, 16.4, 16.3, 16.4); path.lineTo(3.7, 16.4);
        path.quadTo(2.5, 16.4, 2.5, 15.2); path.closeSubpath();
        const QColor fill = disabled ? (dark ? QColor(QStringLiteral("#232730")) : QColor(QStringLiteral("#edf0ee")))
                                     : (dark ? QColor(QStringLiteral("#1f342b")) : QColor(QStringLiteral("#dfece5")));
        const QColor edge = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#64b892")) : QColor(QStringLiteral("#3d6652")));
        p.fillPath(path, fill);
        p.setPen(QPen(edge, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
        p.drawLine(QPointF(2.8, 8.2), QPointF(17.2, 8.2));
    } else if (kind == QStringLiteral("file-md")) {
        p.setBrush(paperFill);
        const QColor edge = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#64b892")) : QColor(QStringLiteral("#3b6e55")));
        p.setPen(QPen(edge, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(4.2, 2.4, 11.6, 15.2), 2.2, 2.2);
        if (!disabled) p.fillRect(QRectF(6.5, 5.2, 7.0, 2.2), dark ? QColor(QStringLiteral("#264538")) : QColor(QStringLiteral("#cfe5d9")));
        p.drawLine(QPointF(6.8, 9.8), QPointF(13.2, 9.8));
        p.drawLine(QPointF(6.8, 12.6), QPointF(11.6, 12.6));
    } else if (kind == QStringLiteral("file-txt")) {
        p.setBrush(paperFill);
        const QColor edge = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#8fa0b3")) : QColor(QStringLiteral("#60707c")));
        p.setPen(QPen(edge, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(4.2, 2.4, 11.6, 15.2), 2.2, 2.2);
        p.drawLine(QPointF(6.8, 6.8), QPointF(13.2, 6.8));
        p.drawLine(QPointF(6.8, 10.0), QPointF(13.2, 10.0));
        p.drawLine(QPointF(6.8, 13.2), QPointF(10.8, 13.2));
    } else if (kind == QStringLiteral("file-html")) {
        p.setBrush(paperFill);
        const QColor edge = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#62a8d8")) : QColor(QStringLiteral("#356d8c")));
        p.setPen(QPen(edge, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(4.2, 2.4, 11.6, 15.2), 2.2, 2.2);
        p.drawLine(QPointF(8.6, 8.0), QPointF(6.6, 10.2)); p.drawLine(QPointF(6.6, 10.2), QPointF(8.6, 12.4));
        p.drawLine(QPointF(11.4, 8.0), QPointF(13.4, 10.2)); p.drawLine(QPointF(13.4, 10.2), QPointF(11.4, 12.4));
    } else if (kind == QStringLiteral("new")) {
        p.setPen(QPen(disabled ? strokeColor : QColor(QStringLiteral("#ffffff")), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(10, 4.5), QPointF(10, 15.5));
        p.drawLine(QPointF(4.5, 10), QPointF(15.5, 10));
    } else if (kind == QStringLiteral("plus")) {
        p.setPen(QPen(strokeColor, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(10, 4.8), QPointF(10, 15.2));
        p.drawLine(QPointF(4.8, 10), QPointF(15.2, 10));
    } else if (kind == QStringLiteral("theme-light")) {
        const QColor sunColor = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#f2c46d")) : strokeColor);
        p.setPen(QPen(sunColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(10, 10), 3.6, 3.6);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * 0.7853981633974483;
            const qreal c = std::cos(a), s = std::sin(a);
            p.drawLine(QPointF(10 + c * 5.6, 10 + s * 5.6), QPointF(10 + c * 7.6, 10 + s * 7.6));
        }
    } else if (kind == QStringLiteral("theme-dark")) {
        const QColor moonColor = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#9ec2ff")) : QColor(QStringLiteral("#3c4d45")));
        p.setPen(QPen(moonColor, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath moon;
        moon.addEllipse(QPointF(10.0, 10.2), 6.2, 6.2);
        QPainterPath cut;
        cut.addEllipse(QPointF(13.0, 7.6), 5.3, 5.3);
        const QPainterPath crescent = moon.subtracted(cut);
        p.fillPath(crescent, dark ? QColor(158, 194, 255, 45) : QColor(60, 77, 69, 24));
        p.drawPath(crescent);
    } else if (kind == QStringLiteral("close")) {
        p.drawLine(QPointF(6.2, 6.2), QPointF(13.8, 13.8));
        p.drawLine(QPointF(6.2, 13.8), QPointF(13.8, 6.2));
    } else if (kind == QStringLiteral("check")) {
        const QColor tickCol = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#6fe3a8")) : QColor(QStringLiteral("#24754d")));
        p.setPen(QPen(tickCol, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath tick;
        tick.moveTo(4.2, 10.4);
        tick.lineTo(8.3, 14.5);
        tick.lineTo(16.0, 5.8);
        p.drawPath(tick);
    } else if (kind == QStringLiteral("chevron-up")) {
        p.drawLine(QPointF(5.5, 12.2), QPointF(10, 7.5));
        p.drawLine(QPointF(10, 7.5), QPointF(14.5, 12.2));
    } else if (kind == QStringLiteral("chevron-down")) {
        p.drawLine(QPointF(5.5, 7.8), QPointF(10, 12.5));
        p.drawLine(QPointF(10, 12.5), QPointF(14.5, 7.8));
    } else if (kind == QStringLiteral("align-left")) {
        p.drawLine(QPointF(3.5, 5.5), QPointF(16.5, 5.5));
        p.drawLine(QPointF(3.5, 9.8), QPointF(12.5, 9.8));
        p.drawLine(QPointF(3.5, 14.2), QPointF(15.0, 14.2));
    } else if (kind == QStringLiteral("align-center")) {
        p.drawLine(QPointF(3.5, 5.5), QPointF(16.5, 5.5));
        p.drawLine(QPointF(5.8, 9.8), QPointF(14.2, 9.8));
        p.drawLine(QPointF(4.5, 14.2), QPointF(15.5, 14.2));
    } else if (kind == QStringLiteral("align-right")) {
        p.drawLine(QPointF(3.5, 5.5), QPointF(16.5, 5.5));
        p.drawLine(QPointF(7.5, 9.8), QPointF(16.5, 9.8));
        p.drawLine(QPointF(5.0, 14.2), QPointF(16.5, 14.2));
    } else if (kind == QStringLiteral("list-bullet")) {
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(strokeColor);
        for (qreal cy : {5.2, 10.0, 14.8}) p.drawEllipse(QPointF(4.4, cy), 1.45, 1.45);
        p.restore();
        for (qreal cy : {5.2, 10.0, 14.8}) p.drawLine(QPointF(8.2, cy), QPointF(16.8, cy));
    } else if (kind == QStringLiteral("list-circle")) {
        p.setBrush(Qt::NoBrush);
        for (qreal cy : {5.2, 10.0, 14.8}) {
            p.drawEllipse(QPointF(4.4, cy), 1.35, 1.35);
            p.drawLine(QPointF(8.2, cy), QPointF(16.8, cy));
        }
    } else if (kind == QStringLiteral("list-square")) {
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(strokeColor);
        for (qreal cy : {5.2, 10.0, 14.8}) p.drawRoundedRect(QRectF(3.0, cy - 1.4, 2.8, 2.8), 0.6, 0.6);
        p.restore();
        for (qreal cy : {5.2, 10.0, 14.8}) p.drawLine(QPointF(8.2, cy), QPointF(16.8, cy));
    } else if (kind == QStringLiteral("list-number")) {
        QFont f(QStringLiteral("Consolas"));
        f.setPixelSize(7);
        f.setBold(true);
        f.setStyleStrategy(QFont::PreferAntialias);
        p.setFont(f);
        const QStringList nums{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3")};
        const qreal ys[3] = {5.2, 10.0, 14.8};
        for (int i = 0; i < 3; ++i) {
            p.drawText(QRectF(1.6, ys[i] - 3.8, 5.2, 7.6), Qt::AlignCenter, nums[i]);
            p.drawLine(QPointF(8.2, ys[i]), QPointF(16.8, ys[i]));
        }
    } else if (kind == QStringLiteral("list-check")) {
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(2.8, 3.6, 4.2, 4.2), 1.0, 1.0);
        QPainterPath tick;
        tick.moveTo(3.7, 5.7); tick.lineTo(4.7, 6.8); tick.lineTo(6.6, 4.4);
        p.drawPath(tick);
        p.drawLine(QPointF(9.0, 5.7), QPointF(16.8, 5.7));
        p.drawRoundedRect(QRectF(2.8, 11.6, 4.2, 4.2), 1.0, 1.0);
        p.drawLine(QPointF(9.0, 13.7), QPointF(16.8, 13.7));
    } else if (kind == QStringLiteral("indent-more") || kind == QStringLiteral("indent-less")) {
        p.drawLine(QPointF(3.2, 4.8), QPointF(16.8, 4.8));
        p.drawLine(QPointF(9.5, 8.6), QPointF(16.8, 8.6));
        p.drawLine(QPointF(9.5, 12.2), QPointF(16.8, 12.2));
        p.drawLine(QPointF(3.2, 15.8), QPointF(16.8, 15.8));
        QPainterPath arrow;
        if (kind == QStringLiteral("indent-more")) {
            p.drawLine(QPointF(3.0, 10.4), QPointF(7.2, 10.4));
            arrow.moveTo(5.2, 8.4); arrow.lineTo(7.4, 10.4); arrow.lineTo(5.2, 12.4);
        } else {
            p.drawLine(QPointF(3.4, 10.4), QPointF(7.6, 10.4));
            arrow.moveTo(5.4, 8.4); arrow.lineTo(3.2, 10.4); arrow.lineTo(5.4, 12.4);
        }
        p.drawPath(arrow);
    } else if (kind == QStringLiteral("focus")) {
        for(int i=0;i<4;++i){
            p.drawLine(QPointF(3,8),QPointF(3,3));
            p.drawLine(QPointF(3,3),QPointF(8,3));
            p.translate(20,0);p.rotate(90);
        }
    } else if (kind == QStringLiteral("page-card")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2.2, 2.2);
        p.drawRect(QRectF(6.5, 3, 7, 14));
    } else if (kind == QStringLiteral("save")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2.2, 2.2);
        p.drawRect(QRectF(6, 3, 7, 5));
        p.drawRect(QRectF(6, 11, 8, 6));
    } else if (kind == QStringLiteral("undo") || kind == QStringLiteral("redo")) {
        if (kind == QStringLiteral("redo")) { p.translate(20, 0); p.scale(-1, 1); }
        QPainterPath path; path.moveTo(4, 8); path.lineTo(11, 8); path.cubicTo(18, 8, 18, 16, 11, 16);
        p.drawPath(path); p.drawLine(QPointF(4, 8), QPointF(8, 4)); p.drawLine(QPointF(4, 8), QPointF(8, 12));
    } else if (kind == QStringLiteral("search")) {
        p.drawEllipse(QRectF(3.2, 3.2, 9.6, 9.6));
        p.drawLine(QPointF(11.6, 11.6), QPointF(16.8, 16.8));
    } else if (kind == QStringLiteral("image")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2.2, 2.2);
        p.drawEllipse(QRectF(6, 6, 2.2, 2.2));
        QPolygonF points; points << QPointF(3.8, 15) << QPointF(9, 10) << QPointF(12, 13) << QPointF(14.2, 11) << QPointF(16.8, 14);
        p.drawPolyline(points);
    } else if (kind == QStringLiteral("table")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2, 2);
        p.drawLine(QPointF(3, 8), QPointF(17, 8)); p.drawLine(QPointF(3, 12.5), QPointF(17, 12.5));
        p.drawLine(QPointF(8, 3), QPointF(8, 17)); p.drawLine(QPointF(12.5, 3), QPointF(12.5, 17));
    } else if (kind == QStringLiteral("flow")) {
        p.drawRoundedRect(QRectF(6, 2.25, 8, 4.75), 1.2, 1.2);
        p.drawRoundedRect(QRectF(1.5, 13, 7, 4.75), 1.2, 1.2);
        p.drawRoundedRect(QRectF(11.5, 13, 7, 4.75), 1.2, 1.2);
        p.drawLine(QPointF(10, 7), QPointF(10, 10)); p.drawLine(QPointF(5, 10), QPointF(15, 10));
        p.drawLine(QPointF(5, 10), QPointF(5, 13)); p.drawLine(QPointF(15, 10), QPointF(15, 13));
    } else if (kind == QStringLiteral("code")) {
        p.drawLine(QPointF(6.2, 5.2), QPointF(2.2, 10)); p.drawLine(QPointF(2.2, 10), QPointF(6.2, 14.8));
        p.drawLine(QPointF(13.8, 5.2), QPointF(17.8, 10)); p.drawLine(QPointF(17.8, 10), QPointF(13.8, 14.8));
        p.drawLine(QPointF(11.6, 3.5), QPointF(8.4, 16.5));
    } else if (kind == QStringLiteral("alert")) {
        QPolygonF shape; shape << QPointF(10, 3) << QPointF(18, 16.8) << QPointF(2, 16.8) << QPointF(10, 3);
        p.drawPolyline(shape); p.drawLine(QPointF(10, 8), QPointF(10, 12)); p.drawEllipse(QPointF(10, 14.5), 0.45, 0.45);
    } else if (kind == QStringLiteral("trash")) {
        p.drawLine(QPointF(3.5, 5), QPointF(16.5, 5)); p.drawLine(QPointF(8, 3), QPointF(12, 3));
        p.drawLine(QPointF(5, 5), QPointF(6, 17)); p.drawLine(QPointF(6, 17), QPointF(14, 17));
        p.drawLine(QPointF(14, 17), QPointF(15, 5)); p.drawLine(QPointF(8.25, 8), QPointF(8.25, 14));
        p.drawLine(QPointF(11.75, 8), QPointF(11.75, 14));
    } else if (kind == QStringLiteral("sidebar")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2.2, 2.2);
        p.drawLine(QPointF(8, 3), QPointF(8, 17));
    } else if (kind == QStringLiteral("outline")) {
        p.drawRoundedRect(QRectF(3, 3, 14, 14), 2.2, 2.2);
        p.drawLine(QPointF(12, 3), QPointF(12, 17));
        p.drawLine(QPointF(5.5, 6.8), QPointF(9.8, 6.8));
        p.drawLine(QPointF(5.5, 10.0), QPointF(9.8, 10.0));
        p.drawLine(QPointF(5.5, 13.2), QPointF(8.6, 13.2));
    } else if (kind == QStringLiteral("calendar")) {
        p.drawRoundedRect(QRectF(3, 4.5, 14, 12.5), 2.0, 2.0);
        p.drawLine(QPointF(3, 8.6), QPointF(17, 8.6));
        p.drawLine(QPointF(6.8, 2.6), QPointF(6.8, 5.4));
        p.drawLine(QPointF(13.2, 2.6), QPointF(13.2, 5.4));
        p.drawLine(QPointF(6.5, 12.2), QPointF(13.5, 12.2));
    } else if (kind == QStringLiteral("refresh")) {
        p.drawArc(QRectF(4, 4, 12, 12), 45 * 16, 285 * 16);
        p.drawLine(QPointF(14.6, 3.6), QPointF(14.8, 7.6));
        p.drawLine(QPointF(14.8, 7.6), QPointF(10.8, 7.2));
    } else if (kind == QStringLiteral("sort")) {
        p.drawLine(QPointF(6.8, 4.0), QPointF(6.8, 16.0));
        p.drawLine(QPointF(4.2, 6.8), QPointF(6.8, 4.0));
        p.drawLine(QPointF(9.4, 6.8), QPointF(6.8, 4.0));
        p.drawLine(QPointF(13.2, 4.0), QPointF(13.2, 16.0));
        p.drawLine(QPointF(10.6, 13.2), QPointF(13.2, 16.0));
        p.drawLine(QPointF(15.8, 13.2), QPointF(13.2, 16.0));
    } else if (kind == QStringLiteral("edit")) {
        p.drawLine(QPointF(5, 15), QPointF(15, 5)); p.drawLine(QPointF(5, 15), QPointF(4, 18));
        p.drawLine(QPointF(4, 18), QPointF(7, 17)); p.drawLine(QPointF(13, 5), QPointF(15, 7));
    } else if (kind == QStringLiteral("ai")) {
        const QColor sparkCol = disabled ? strokeColor : (dark ? QColor(QStringLiteral("#84e0b5")) : QColor(QStringLiteral("#276a4a")));
        p.setPen(QPen(sparkCol, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath star;
        star.moveTo(9.0, 2.8);
        star.quadTo(9.0, 9.0, 15.2, 9.0);
        star.quadTo(9.0, 9.0, 9.0, 15.2);
        star.quadTo(9.0, 9.0, 2.8, 9.0);
        star.quadTo(9.0, 9.0, 9.0, 2.8);
        p.fillPath(star, dark ? QColor(132, 224, 181, 42) : QColor(39, 106, 74, 28));
        p.drawPath(star);
        p.drawLine(QPointF(15.2, 13.0), QPointF(15.2, 17.2));
        p.drawLine(QPointF(13.1, 15.1), QPointF(17.3, 15.1));
    } else if (kind == QStringLiteral("settings")) {
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(10, 10), 2.8, 2.8);
        p.drawEllipse(QPointF(10, 10), 5.6, 5.6);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * 0.7853981633974483;
            const qreal c = std::cos(a), s = std::sin(a);
            p.drawLine(QPointF(10 + c * 5.6, 10 + s * 5.6), QPointF(10 + c * 7.6, 10 + s * 7.6));
        }
    } else if (kind == QStringLiteral("bold") || kind == QStringLiteral("italic")) {
        QFont font(QStringLiteral("Segoe UI")); font.setPixelSize(14);
        font.setWeight(kind == QStringLiteral("bold") ? QFont::Bold : QFont::DemiBold);
        font.setItalic(kind == QStringLiteral("italic"));
        font.setStyleStrategy(QFont::PreferAntialias);
        p.setFont(font);
        p.drawText(QRectF(0, 0, 20, 20), Qt::AlignCenter, kind == QStringLiteral("bold") ? QStringLiteral("B") : QStringLiteral("I"));
    } else {
        p.drawRoundedRect(QRectF(4.5, 2.5, 11, 15), 2, 2);
        if (kind == QStringLiteral("word")) {
            QFont font(QStringLiteral("Segoe UI")); font.setPixelSize(9); font.setBold(true);
            font.setStyleStrategy(QFont::PreferAntialias); p.setFont(font);
            p.drawText(QRectF(4.5, 3.5, 11, 14), Qt::AlignCenter, QStringLiteral("W"));
        } else {
            p.drawLine(QPointF(7.5, 7), QPointF(12.5, 7));
            p.drawLine(QPointF(7.5, 10), QPointF(12.5, 10));
            p.drawLine(QPointF(7.5, 13), QPointF(10.8, 13));
        }
    }
}

class CrispIconEngine final : public QIconEngine {
    QString kind;
public:
    explicit CrispIconEngine(QString iconKind) : kind(std::move(iconKind)) {}
    QIconEngine *clone() const override { return new CrispIconEngine(kind); }
    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override {
        if (rect.isEmpty()) return;
        painter->save();
        const bool dark = isDark();
        const QColor color = mode == QIcon::Disabled
            ? (dark ? QColor(QStringLiteral("#555c68")) : QColor(QStringLiteral("#a5b0ac")))
            : (dark ? QColor(QStringLiteral("#c6cdd8")) : QColor(QStringLiteral("#425049")));
        painter->translate(rect.left(), rect.top());
        painter->scale(rect.width() / 20.0, rect.height() / 20.0);
        drawVectorIcon(*painter, kind, color, mode, dark);
        painter->restore();
    }
    QPixmap renderPhysical(const QSize &physSize, qreal dpr, QIcon::Mode mode, QIcon::State state) {
        const QSize phys(qMax(1, physSize.width()), qMax(1, physSize.height()));
        static QHash<QString, QPixmap> pixCache;
        const QString key = QStringLiteral("%1/%2/%3x%4/%5/%6")
            .arg(isDark() ? QStringLiteral("D") : QStringLiteral("L"), kind)
            .arg(phys.width()).arg(phys.height()).arg(int(mode)).arg(qRound(dpr * 100));
        auto it = pixCache.constFind(key);
        if (it != pixCache.cend()) return it.value();
        QPixmap pm(phys);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            paint(&p, QRect(QPoint(0, 0), phys), mode, state);
        }
        pm.setDevicePixelRatio(dpr);
        if (pixCache.size() > 768) pixCache.clear();
        pixCache.insert(key, pm);
        return pm;
    }
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        const qreal dpr = qMax(1.0, scale);
        return renderPhysical(QSize(qMax(1, qRound(size.width() * dpr)), qMax(1, qRound(size.height() * dpr))), dpr, mode, state);
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override {
        return renderPhysical(size, 1.0, mode, state);
    }
};

class Icons final : public QFileIconProvider {
    const QIcon folderIcon = Theme::icon(QStringLiteral("folder"));
    const QIcon mdIcon = Theme::icon(QStringLiteral("file-md"));
    const QIcon txtIcon = Theme::icon(QStringLiteral("file-txt"));
    const QIcon htmlIcon = Theme::icon(QStringLiteral("file-html"));
public:
    QIcon icon(IconType type) const override { return type == Folder || type == Drive ? folderIcon : mdIcon; }
    QIcon icon(const QFileInfo &info) const override {
        if (info.isDir()) return folderIcon;
        const auto ext = info.suffix().toLower();
        if (ext == QStringLiteral("txt")) return txtIcon;
        if (ext == QStringLiteral("html") || ext == QStringLiteral("htm")) return htmlIcon;
        return mdIcon;
    }
};

class CardProxyStyle final : public QProxyStyle {
public:
    CardProxyStyle() : QProxyStyle(QStringLiteral("Fusion")) {}
    int pixelMetric(PixelMetric metric,const QStyleOption *option,const QWidget *widget) const override {
        if(metric==PM_ToolBarExtensionExtent)return 24;
        return QProxyStyle::pixelMetric(metric,option,widget);
    }
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override {
        if (element == PE_IndicatorArrowDown || element == PE_IndicatorArrowUp || element == PE_IndicatorArrowLeft || element == PE_IndicatorArrowRight) {
            if (!option || option->rect.isEmpty()) return;
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            const bool enabled = option->state & State_Enabled;
            const bool dark = isDark();
            const QColor color = enabled
                ? (dark ? QColor(QStringLiteral("#a3acb9")) : QColor(QStringLiteral("#4a5b52")))
                : (dark ? QColor(QStringLiteral("#505763")) : QColor(QStringLiteral("#a7b2ac")));
            painter->setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QRectF r = option->rect;
            const QPointF c = r.center();
            const qreal s = qBound(2.2, qMin(r.width(), r.height()) * 0.22, 3.6);
            QPainterPath path;
            if (element == PE_IndicatorArrowDown) { path.moveTo(c.x() - s, c.y() - s * 0.5); path.lineTo(c.x(), c.y() + s * 0.6); path.lineTo(c.x() + s, c.y() - s * 0.5); }
            else if (element == PE_IndicatorArrowUp) { path.moveTo(c.x() - s, c.y() + s * 0.5); path.lineTo(c.x(), c.y() - s * 0.6); path.lineTo(c.x() + s, c.y() + s * 0.5); }
            else if (element == PE_IndicatorArrowLeft) { path.moveTo(c.x() + s * 0.5, c.y() - s); path.lineTo(c.x() - s * 0.6, c.y()); path.lineTo(c.x() + s * 0.5, c.y() + s); }
            else { path.moveTo(c.x() - s * 0.5, c.y() - s); path.lineTo(c.x() + s * 0.6, c.y()); path.lineTo(c.x() - s * 0.5, c.y() + s); }
            painter->drawPath(path);
            painter->restore();
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }
};

QString lightStyleSheet() {
    return QString::fromUtf8(R"QSS(
QMainWindow, QDialog { background:#eef2f0; }
QWidget#commandHeader { background:#f8faf9; border-bottom:1px solid #d7e2db; }
QFrame#headerDivider { background:#d1dcd5; }
QMenuBar { background:transparent; color:#4b5952; padding:0; border:0; }
QMenuBar::item { padding:4px 7px; border-radius:6px; background:transparent; }
QMenuBar::item:selected { background:#dfe8e3; color:#18261f; }
QMenu { background:#ffffff; border:1px solid #d5e0da; border-radius:10px; padding:6px; }
QMenu::item { padding:7px 22px 7px 28px; border-radius:6px; color:#25312b; }
QMenu::item:checked { background:#edf5f0; color:#18452f; font-weight:600; }
QMenu::item:selected { background:#e2efe8; color:#143324; }
QMenu::item:disabled { color:#a4b0aa; }
QMenu::separator { height:1px; background:#e7edea; margin:5px 8px; }

QToolBar { background:transparent; border:0; padding:0 3px; spacing:2px; }
QToolBar#mainTools { margin:0; }
QToolBar#contextCardBar { background:#f7faf8; border-top:1px solid #e1e8e4; border-bottom:1px solid #dde6e1; padding:2px 6px; spacing:2px; }
QToolBar#contextCardBar QToolButton { padding:2px 6px; font-size:12px; }
QToolBar::separator { width:1px; background:#d8e1dc; margin:5px 4px; }
QToolButton { background:transparent; border:1px solid transparent; border-radius:5px; padding:3px 5px; color:#36443d; }
QToolButton[popupMode="1"] { padding-right:15px; }
QToolButton#qt_toolbar_ext_button { padding:0; border:0; margin:0; }
QToolButton#qt_toolbar_ext_button::menu-indicator { image:none; }
QToolButton#newTextButton { padding:2px 4px; }
QToolButton::menu-button { border:0; border-left:1px solid transparent; width:13px; border-top-right-radius:5px; border-bottom-right-radius:5px; }
QToolButton::menu-button:hover { border-left-color:#c8d8cf; }
QToolButton:hover { background:#e3ece7; border-color:#d2dfd8; }
QToolButton:pressed, QToolButton:checked { background:#d6e5dd; border-color:#b5cdc0; color:#1b3c2c; font-weight:600; }
QToolButton#newNoteButton { background:#2c684b; color:#ffffff; border:1px solid #255940; border-radius:6px; padding:3px 8px; font-weight:600; }
QToolButton#newNoteButton:hover { background:#24583f; border-color:#1e4b35; }
QToolButton#newNoteButton:pressed { background:#1d4833; }
QToolButton#themeToggleButton { background:#f8fbf9; color:#2d3d35; border:1px solid #d5e0da; border-radius:6px; padding:2px; }
QToolButton#themeToggleButton:hover { background:#e6f0ea; border-color:#bdd0c5; }

QLabel#contextBadge, QLabel#imageDisplayInfo { background:#e3efe8; color:#23513a; border:1px solid #c8ddd1; border-radius:6px; padding:3px 8px; font-weight:600; font-size:11px; }

QWidget#workspaceSidebar, QWidget#editorWorkspace, QWidget#outlineSidebar, QWidget#aiSidebar { background:#eef2f0; }
QFrame#sidebarCard, QFrame#outlineCard, QFrame#aiCard { background:#f8faf9; border:1px solid #dce4df; border-radius:12px; }
QLabel#workspaceName, QLabel#outlineTitle, QLabel#aiTitle { color:#202e27; font-weight:600; font-size:13px; padding:0; }
QLabel#aiContextHint, QLabel#aiStatusLabel, QLabel#aiSettingsHint { color:#5d7066; font-size:11px; }
QLabel#aiTestStatus { color:#235e41; font-size:11.5px; }
QLabel#aiTestStatus[error="true"] { color:#b83a3a; }
QTextBrowser#aiChatView { background:#ffffff; border:1px solid #dce5df; border-radius:8px; padding:4px; }
QPlainTextEdit#aiInput { background:#ffffff; color:#1f2d26; border:1px solid #d5dfd9; border-radius:8px; padding:6px 8px; }
QPlainTextEdit#aiInput:focus { border-color:#569073; }
QPushButton#aiPrimaryBtn { background:#2c684b; color:#ffffff; border:1px solid #24583f; font-weight:600; padding:4px 12px; }
QPushButton#aiPrimaryBtn:hover { background:#24583f; }
QPushButton#aiStopBtn { background:#fbeaea; color:#a13333; border:1px solid #e3b4b4; font-weight:600; padding:4px 10px; }
QPushButton#aiStopBtn:hover { background:#f6d9d9; }
QPushButton#aiGenFlowBtn { background:#edf5f0; color:#1f5239; border:1px solid #c3d9cd; font-weight:600; padding:4px 9px; font-size:11px; }
QPushButton#aiGenFlowBtn:hover { background:#dfeee6; }
QPushButton#aiFixFlowBtn { background:#fff3e6; color:#9c4d10; border:1px solid #ebc9a4; font-weight:600; padding:4px 9px; font-size:11px; }
QPushButton#aiFixFlowBtn:hover { background:#fde7cf; }
QToolButton#bubbleAiBtn { color:#1c563a; font-weight:600; }
QTabWidget#aiSettingsTabs::pane { border:1px solid #d6e0da; border-radius:10px; background:#f8faf9; top:-1px; }
QLabel#outlineCount { color:#5d7066; background:#e6efe9; border:1px solid #d2dfd8; border-radius:9px; padding:1px 7px; font-size:11px; font-weight:600; }
QLabel#outlineEmpty { color:#6c7d74; font-size:12px; padding:18px 12px; }

QLineEdit { background:#ffffff; color:#202b25; border:1px solid #d5dfd9; border-radius:8px; padding:6px 10px; selection-background-color:#d4e6dc; selection-color:#193527; }
QLineEdit:focus { border-color:#569073; background:#ffffff; }
QLineEdit#workspaceSearch, QLineEdit#outlineFilter { background:#ffffff; border:1px solid #d8e2dc; border-radius:6px; padding:4px 6px; }
QLineEdit#workspaceSearch:focus, QLineEdit#outlineFilter:focus { border-color:#569073; }

QTreeView, QListWidget { border:0; background:transparent; outline:0; color:#28352e; }
QTreeView::item { height:25px; border:0; border-radius:5px; padding:0 3px; margin:1px 0; }
QTreeView::item:hover, QListWidget::item:hover { background:#e6efea; }
QTreeView::item:selected, QListWidget::item:selected { background:#d9e8e0; color:#183728; font-weight:600; }
QTreeView::branch { background:transparent; }
QListWidget::item { padding:7px 8px; border-radius:8px; margin:1px 2px; }

QSplitter::handle { background:transparent; width:5px; }
QSplitter::handle:hover { background:#65a184; }

QTabWidget#noteTabs::pane { border:1px solid #dbe3de; border-radius:12px; background:#ffffff; top:-1px; }
QTabWidget#noteTabs::tab-bar { left:0; }
QTabBar { background:transparent; border:0; qproperty-drawBase:0; }
QTabBar::tab { background:#e3ebe6; color:#52625a; padding:3px 8px; margin:0 3px 2px 0; border:1px solid transparent; border-radius:5px; min-width:46px; }
QTabBar::tab:selected { background:#ffffff; color:#185039; font-weight:600; border:1px solid #c8dbcf; border-bottom:2px solid #327857; padding-bottom:2px; }
QTabBar::tab:hover:!selected { background:#ebf1ee; color:#27352e; }
QTabBar#documentTabBar::scroller { width:26px; }
QTabBar#documentTabBar QToolButton { background:#f4f7f5; border:1px solid #dbe4df; border-radius:6px; padding:0; margin:0 1px 2px; }
QTabBar#documentTabBar QToolButton:hover { background:#e3ede7; }
QToolButton#moreTabsButton { background:#f7faf8; border:1px solid #dbe4df; border-radius:8px; padding:0; font-size:17px; margin:0 1px 2px; color:#485850; }
QToolButton#moreTabsButton:hover { background:#e5efe9; border-color:#c6d6ce; }
QTabBar#documentTabBar QToolButton#closeNoteTab { margin:0; padding:0; border:0; background:transparent; border-radius:4px; }
QTabBar#documentTabBar QToolButton#closeNoteTab:hover { background:#dde6e1; }

QFrame#tabListPopup { background:#ffffff; border:1px solid #d2dfd8; border-radius:12px; }
QLabel#openTabsCount { color:#68786f; padding:2px 4px; font-size:11px; font-weight:600; }
QWidget#openTabRow { background:transparent; border-radius:8px; }
QWidget#openTabRow[active="true"] { background:#e3efe8; }
QWidget#openTabRow QToolButton { padding:5px 6px; border:0; background:transparent; text-align:left; border-radius:6px; color:#26342d; }
QWidget#openTabRow QToolButton[draft="true"] { color:#b56812; font-weight:600; }
QWidget#openTabRow QToolButton:hover { background:#eaf2ed; }

QFrame#findReplaceDialog, QDialog#findReplaceDialog { background:#ffffff; border:1px solid #c6d8ce; border-radius:12px; }
QFrame#selectionBubbleBar { background:#ffffff; border:1px solid #c4d7cd; border-radius:10px; }
QFrame#selectionBubbleBar QToolButton { padding:4px 7px; border-radius:6px; font-size:12px; color:#283730; }
QFrame#selectionBubbleBar QToolButton:hover { background:#e6f0eb; border-color:#c4d8cd; }
QFrame#selectionBubbleBar QFrame#bubbleSep { background:#dce6e0; max-width:1px; min-width:1px; margin:4px 2px; }
QPushButton#findNext { padding:0; background:#ddf0e5; border:1px solid #68a586; }
QPushButton#findNext:hover { background:#cee8d9; }
QLabel#findStatus { color:#5d7066; font-size:11px; padding:2px 2px 0 31px; }
QLabel#findStatus[error="true"] { color:#b83a3a; }
QCheckBox[pill="true"] { spacing:0px; padding:4px 9px; border:1px solid #d5e0da; border-radius:6px; background:#f5f8f6; color:#485950; font-size:11px; }
QCheckBox[pill="true"]:hover { background:#e9f1ec; border-color:#bdd0c5; }
QCheckBox[pill="true"]:checked { background:#d8efe2; border-color:#5b9c7b; color:#18432d; font-weight:600; }
QCheckBox[pill="true"]::indicator { width:0px; height:0px; border:0; background:transparent; image:none; }

QDockWidget { color:#2c3a33; font-weight:600; }
QDockWidget::title { background:#f4f8f6; border:1px solid #dde6e1; border-top-left-radius:10px; border-top-right-radius:10px; padding:7px 12px; text-align:left; }
QWidget#flowPreview { background:#ffffff; border:1px solid #dde6e1; border-top:0; border-bottom-left-radius:10px; border-bottom-right-radius:10px; }
QPushButton#exportFlowSvg { background:#e6f1eb; color:#1f4d36; border:1px solid #bfd6c9; font-weight:600; padding:4px 10px; font-size:11px; }
QPushButton#exportFlowSvg:hover { background:#d8eae0; }
QLabel#flowStatus { background:#f4f8f6; border:1px solid #dfe8e3; border-radius:7px; padding:5px 10px; color:#4f6158; font-size:11px; }

QTextEdit, QPlainTextEdit { background:#ffffff; color:#1b231f; border:0; border-radius:11px; selection-background-color:#d2e6db; selection-color:#152e21; }
QTextEdit[centered="true"], QPlainTextEdit[centered="true"] { background:#f3f7f5; }
QTextEdit[centered="true"] QWidget#qt_scrollarea_viewport, QPlainTextEdit[centered="true"] QWidget#qt_scrollarea_viewport { background:#ffffff; }
QStatusBar { background:#eef2f0; color:#55635c; border:0; padding:0 6px; font-size:11px; }
QStatusBar::item { border:0; }
QStatusBar QLabel { font-size:11px; padding:0 4px; color:#55635c; }

QScrollBar:vertical { background:transparent; width:9px; margin:3px 2px; }
QScrollBar::handle:vertical { background:#cad4ce; border-radius:4px; min-height:28px; }
QScrollBar::handle:vertical:hover { background:#a6b7ae; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:transparent; }
QScrollBar:horizontal { background:transparent; height:9px; margin:2px 3px; }
QScrollBar::handle:horizontal { background:#cad4ce; border-radius:4px; min-width:28px; }
QScrollBar::handle:horizontal:hover { background:#a6b7ae; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }

QPushButton { background:#ffffff; color:#2f3d36; border:1px solid #d4dfd9; border-radius:7px; padding:5px 12px; }
QPushButton:hover { background:#ecf3ef; border-color:#b8cbc0; }
QPushButton:pressed { background:#dce9e1; }
QPushButton:default { background:#2c684b; color:#ffffff; border-color:#24583f; font-weight:600; }
QPushButton:default:hover { background:#24583f; }

QComboBox, QSpinBox { background:#ffffff; color:#2b3831; border:1px solid #d4dfd9; border-radius:7px; padding:3px 8px; min-height:22px; }
QComboBox:hover, QSpinBox:hover { border-color:#b6c9be; }
QComboBox:focus, QSpinBox:focus { border-color:#5d9478; }
QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:22px; border:0; background:transparent; }
QSpinBox { min-width:64px; padding-right:4px; }
QSpinBox::up-button, QSpinBox::down-button { width:18px; border:0; background:transparent; }
QSpinBox::up-button:hover, QSpinBox::down-button:hover { background:#e7f0eb; border-radius:3px; }
QComboBox QAbstractItemView { background:#ffffff; border:1px solid #d4dfd9; border-radius:8px; padding:4px; selection-background-color:#e2efe8; selection-color:#1b3b2b; outline:0; }
QToolTip { background:#ffffff; color:#27352e; border:1px solid #d2ded7; border-radius:8px; padding:7px 10px; font-size:12px; }
QToolButton#viewerInfoBadge { border:0; background:transparent; color:#526058; padding:2px 4px; }
QLabel#dialogErrorLabel { color:#b83a3a; }
)QSS");
}

QString darkStyleSheet() {
    // Obsidian Carbon Card Theme — inspired by clean recessed dark workspace aesthetics
    return QString::fromUtf8(R"QSS(
QMainWindow, QDialog { background:#111215; color:#e3e7ed; }
QWidget#commandHeader { background:#17191e; border-bottom:1px solid #292d35; }
QFrame#headerDivider { background:#303640; }
QMenuBar { background:transparent; color:#9ba3b0; padding:0; border:0; }
QMenuBar::item { padding:4px 7px; border-radius:6px; background:transparent; }
QMenuBar::item:selected { background:#20232a; color:#f0f3f8; }
QMenu { background:#181a20; border:1px solid #2a2e37; border-radius:10px; padding:6px; color:#e1e5ec; }
QMenu::item { padding:7px 22px 7px 28px; border-radius:6px; color:#dcdfe6; }
QMenu::item:checked { background:#1c2e26; color:#8ce2b6; font-weight:600; }
QMenu::item:selected { background:#252a34; color:#ffffff; }
QMenu::item:disabled { color:#575e6b; }
QMenu::separator { height:1px; background:#252932; margin:5px 8px; }

QToolBar { background:transparent; border:0; padding:0 3px; spacing:2px; }
QToolBar#mainTools { margin:0; }
QToolBar#contextCardBar { background:#16181d; border-top:1px solid #22262f; border-bottom:1px solid #22262f; padding:2px 6px; spacing:2px; }
QToolBar#contextCardBar QToolButton { padding:2px 6px; font-size:12px; }
QToolBar::separator { width:1px; background:#242830; margin:5px 4px; }
QToolButton { background:transparent; border:1px solid transparent; border-radius:5px; padding:3px 5px; color:#c5ccd6; }
QToolButton[popupMode="1"] { padding-right:15px; }
QToolButton#qt_toolbar_ext_button { padding:0; border:0; margin:0; }
QToolButton#qt_toolbar_ext_button::menu-indicator { image:none; }
QToolButton#newTextButton { padding:2px 4px; }
QToolButton::menu-button { border:0; border-left:1px solid transparent; width:13px; border-top-right-radius:5px; border-bottom-right-radius:5px; }
QToolButton::menu-button:hover { border-left-color:#323845; }
QToolButton:hover { background:#1f2229; border-color:#2c313b; color:#f0f3f7; }
QToolButton:pressed, QToolButton:checked { background:#232c28; border-color:#3b6b54; color:#8ce0b5; font-weight:600; }
QToolButton#newNoteButton { background:#256347; color:#f5faf7; border:1px solid #327d5b; border-radius:6px; padding:3px 8px; font-weight:600; }
QToolButton#newNoteButton:hover { background:#2c7353; border-color:#3e946d; }
QToolButton#newNoteButton:pressed { background:#1e523a; }
QToolButton#themeToggleButton { background:#1a1d23; color:#e2e6ed; border:1px solid #2b303a; border-radius:6px; padding:2px; }
QToolButton#themeToggleButton:hover { background:#232730; border-color:#3b4250; }

QLabel#contextBadge, QLabel#imageDisplayInfo { background:#192b23; color:#84d9ae; border:1px solid #2b4d3d; border-radius:6px; padding:3px 8px; font-weight:600; font-size:11px; }

QWidget#workspaceSidebar, QWidget#editorWorkspace, QWidget#outlineSidebar, QWidget#aiSidebar { background:#111215; }
QFrame#sidebarCard, QFrame#outlineCard, QFrame#aiCard { background:#15171c; border:1px solid #22262e; border-radius:12px; }
QLabel#workspaceName, QLabel#outlineTitle, QLabel#aiTitle { color:#eceff4; font-weight:600; font-size:13px; padding:0; }
QLabel#aiContextHint, QLabel#aiStatusLabel, QLabel#aiSettingsHint { color:#8892a2; font-size:11px; }
QLabel#aiTestStatus { color:#7ce0ad; font-size:11.5px; }
QLabel#aiTestStatus[error="true"] { color:#f47c7c; }
QTextBrowser#aiChatView { background:#0d0f13; border:1px solid #242933; border-radius:8px; padding:4px; }
QPlainTextEdit#aiInput { background:#101217; color:#e4e8ef; border:1px solid #282c35; border-radius:8px; padding:6px 8px; }
QPlainTextEdit#aiInput:focus { border-color:#4b8f6e; }
QPushButton#aiPrimaryBtn { background:#256347; color:#ffffff; border:1px solid #327d5b; font-weight:600; padding:4px 12px; }
QPushButton#aiPrimaryBtn:hover { background:#2c7353; }
QPushButton#aiStopBtn { background:#331c1e; color:#f49191; border:1px solid #633337; font-weight:600; padding:4px 10px; }
QPushButton#aiStopBtn:hover { background:#422326; }
QPushButton#aiGenFlowBtn { background:#182b22; color:#84ddb0; border:1px solid #2c523f; font-weight:600; padding:4px 9px; font-size:11px; }
QPushButton#aiGenFlowBtn:hover { background:#20392d; }
QPushButton#aiFixFlowBtn { background:#332414; color:#f2b66d; border:1px solid #634521; font-weight:600; padding:4px 9px; font-size:11px; }
QPushButton#aiFixFlowBtn:hover { background:#422f1a; }
QToolButton#bubbleAiBtn { color:#88e2b5; font-weight:600; }
QTabWidget#aiSettingsTabs::pane { border:1px solid #252a34; border-radius:10px; background:#15171c; top:-1px; }
QLabel#outlineCount { color:#8fdab4; background:#192821; border:1px solid #284738; border-radius:9px; padding:1px 7px; font-size:11px; font-weight:600; }
QLabel#outlineEmpty { color:#7f8896; font-size:12px; padding:18px 12px; }

QLineEdit { background:#111317; color:#e4e8ef; border:1px solid #282c35; border-radius:8px; padding:6px 10px; selection-background-color:#264c3b; selection-color:#f2f7f4; }
QLineEdit:focus { border-color:#4b8f6e; background:#0e1014; }
QLineEdit#workspaceSearch, QLineEdit#outlineFilter { background:#111318; border:1px solid #262a33; border-radius:6px; padding:4px 6px; }
QLineEdit#workspaceSearch:focus, QLineEdit#outlineFilter:focus { border-color:#4b8f6e; }

QTreeView, QListWidget { border:0; background:transparent; outline:0; color:#cfd5df; }
QTreeView::item { height:25px; border:0; border-radius:5px; padding:0 3px; margin:1px 0; }
QTreeView::item:hover, QListWidget::item:hover { background:#1e2128; color:#eef1f6; }
QTreeView::item:selected, QListWidget::item:selected { background:#232832; color:#ffffff; font-weight:600; }
QTreeView::branch { background:transparent; }
QListWidget::item { padding:7px 8px; border-radius:8px; margin:1px 2px; }

QSplitter::handle { background:transparent; width:5px; }
QSplitter::handle:hover { background:#65a184; }

QTabWidget#noteTabs::pane { border:1px solid #22262e; border-radius:12px; background:#0b0d10; top:-1px; }
QTabWidget#noteTabs::tab-bar { left:0; }
QTabBar { background:transparent; border:0; qproperty-drawBase:0; }
QTabBar::tab { background:#17191f; color:#868e9b; padding:3px 8px; margin:0 3px 2px 0; border:1px solid transparent; border-radius:5px; min-width:46px; }
QTabBar::tab:selected { background:#21252d; color:#b3eed1; font-weight:600; border:1px solid #36483f; border-bottom:2px solid #70c999; padding-bottom:2px; }
QTabBar::tab:hover:!selected { background:#1c1f26; color:#cfd5df; }
QTabBar#documentTabBar::scroller { width:26px; }
QTabBar#documentTabBar QToolButton { background:#181b21; border:1px solid #282c36; border-radius:6px; padding:0; margin:0 1px 2px; }
QTabBar#documentTabBar QToolButton:hover { background:#232730; }
QToolButton#moreTabsButton { background:#181b21; border:1px solid #282c36; border-radius:8px; padding:0; font-size:17px; margin:0 1px 2px; color:#abb3c0; }
QToolButton#moreTabsButton:hover { background:#232832; border-color:#383f4d; }
QTabBar#documentTabBar QToolButton#closeNoteTab { margin:0; padding:0; border:0; background:transparent; border-radius:4px; }
QTabBar#documentTabBar QToolButton#closeNoteTab:hover { background:#2e3440; }

QFrame#tabListPopup { background:#181a20; border:1px solid #2c313c; border-radius:12px; }
QLabel#openTabsCount { color:#8891a0; padding:2px 4px; font-size:11px; font-weight:600; }
QWidget#openTabRow { background:transparent; border-radius:8px; }
QWidget#openTabRow[active="true"] { background:#232934; }
QWidget#openTabRow QToolButton { padding:5px 6px; border:0; background:transparent; text-align:left; border-radius:6px; color:#dce1ea; }
QWidget#openTabRow QToolButton[draft="true"] { color:#f0ab54; font-weight:600; }
QWidget#openTabRow QToolButton:hover { background:#282e3a; }

QFrame#findReplaceDialog, QDialog#findReplaceDialog { background:#191d24; border:1px solid #353c4a; border-radius:12px; }
QFrame#selectionBubbleBar { background:#1b1f28; border:1px solid #363e4f; border-radius:10px; }
QFrame#selectionBubbleBar QToolButton { padding:4px 7px; border-radius:6px; font-size:12px; color:#e2e7f0; }
QFrame#selectionBubbleBar QToolButton:hover { background:#272d3a; border-color:#434d61; }
QFrame#selectionBubbleBar QFrame#bubbleSep { background:#2e3442; max-width:1px; min-width:1px; margin:4px 2px; }
QPushButton#findNext { padding:0; background:#1e3a2d; border:1px solid #3d7a5e; }
QPushButton#findNext:hover { background:#254737; }
QLabel#findStatus { color:#8a93a2; font-size:11px; padding:2px 2px 0 31px; }
QLabel#findStatus[error="true"] { color:#f47c7c; }
QCheckBox[pill="true"] { spacing:0px; padding:4px 9px; border:1px solid #2c313c; border-radius:6px; background:#13161b; color:#9da6b5; font-size:11px; }
QCheckBox[pill="true"]:hover { background:#1e222a; border-color:#3c4352; color:#dce1ea; }
QCheckBox[pill="true"]:checked { background:#1b362a; border-color:#458869; color:#8ce2b6; font-weight:600; }
QCheckBox[pill="true"]::indicator { width:0px; height:0px; border:0; background:transparent; image:none; }

QDockWidget { color:#d8dde6; font-weight:600; }
QDockWidget::title { background:#16191f; border:1px solid #242933; border-top-left-radius:10px; border-top-right-radius:10px; padding:7px 12px; text-align:left; }
QWidget#flowPreview { background:#0d0f13; border:1px solid #242933; border-top:0; border-bottom-left-radius:10px; border-bottom-right-radius:10px; }
QPushButton#exportFlowSvg { background:#1b3529; color:#8ae0b4; border:1px solid #2f5c47; font-weight:600; padding:4px 10px; font-size:11px; }
QPushButton#exportFlowSvg:hover { background:#234435; }
QLabel#flowStatus { background:#15181e; border:1px solid #252a34; border-radius:7px; padding:5px 10px; color:#96a0af; font-size:11px; }

QTextEdit, QPlainTextEdit { background:#0b0d10; color:#e3e7ed; border:0; border-radius:11px; selection-background-color:#234838; selection-color:#f4f8f6; }
QTextEdit[centered="true"], QPlainTextEdit[centered="true"] { background:#101217; }
QTextEdit[centered="true"] QWidget#qt_scrollarea_viewport, QPlainTextEdit[centered="true"] QWidget#qt_scrollarea_viewport { background:#0b0d10; }
QStatusBar { background:#111215; color:#7e8796; border:0; padding:0 6px; font-size:11px; }
QStatusBar::item { border:0; }
QStatusBar QLabel { font-size:11px; padding:0 4px; color:#7e8796; }

QScrollBar:vertical { background:transparent; width:9px; margin:3px 2px; }
QScrollBar::handle:vertical { background:#2c313c; border-radius:4px; min-height:28px; }
QScrollBar::handle:vertical:hover { background:#404857; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:transparent; }
QScrollBar:horizontal { background:transparent; height:9px; margin:2px 3px; }
QScrollBar::handle:horizontal { background:#2c313c; border-radius:4px; min-width:28px; }
QScrollBar::handle:horizontal:hover { background:#404857; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }

QPushButton { background:#1d2027; color:#dce1ea; border:1px solid #2d323e; border-radius:7px; padding:5px 12px; }
QPushButton:hover { background:#262a33; border-color:#3d4454; }
QPushButton:pressed { background:#191c22; }
QPushButton:default { background:#256347; color:#ffffff; border-color:#327d5b; font-weight:600; }
QPushButton:default:hover { background:#2c7353; }

QComboBox, QSpinBox { background:#15181e; color:#dfe4ed; border:1px solid #2a2f3a; border-radius:7px; padding:3px 8px; min-height:22px; }
QComboBox:hover, QSpinBox:hover { border-color:#3b4252; }
QComboBox:focus, QSpinBox:focus { border-color:#4b8f6e; }
QComboBox::drop-down { subcontrol-origin:padding; subcontrol-position:top right; width:22px; border:0; background:transparent; }
QSpinBox { min-width:64px; padding-right:4px; }
QSpinBox::up-button, QSpinBox::down-button { width:18px; border:0; background:transparent; }
QSpinBox::up-button:hover, QSpinBox::down-button:hover { background:#252a34; border-radius:3px; }
QComboBox QAbstractItemView { background:#181b22; color:#dfe4ed; border:1px solid #2d3340; border-radius:8px; padding:4px; selection-background-color:#24382f; selection-color:#94e6bc; outline:0; }
QToolTip { background:#1b1e26; color:#e6eaf0; border:1px solid #303644; border-radius:8px; padding:7px 10px; font-size:12px; }
QToolButton#viewerInfoBadge { border:0; background:transparent; color:#939dac; padding:2px 4px; }
QLabel#dialogErrorLabel { color:#f27777; }
)QSS");
}
} // namespace

PaperExportScope::PaperExportScope() : previous(paperExportMode) { paperExportMode = true; }
PaperExportScope::~PaperExportScope() { paperExportMode = previous; }

Mode currentMode() { return activeMode; }
bool isDark() { return activeMode == Mode::Dark && !paperExportMode; }
bool isPaperExport() { return paperExportMode; }

void applyWindowFrame(QWidget *window) { syncNativeTitleBar(window); }

QIcon icon(const QString &name) {
    QString kind;
    if (name == QStringLiteral("file-md") || name == QStringLiteral("file-txt") || name == QStringLiteral("file-html")
        || name == QStringLiteral("align-left") || name == QStringLiteral("align-center") || name == QStringLiteral("align-right")
        || name == QStringLiteral("list-bullet") || name == QStringLiteral("list-circle") || name == QStringLiteral("list-square")
        || name == QStringLiteral("list-number") || name == QStringLiteral("list-check")
        || name == QStringLiteral("indent-more") || name == QStringLiteral("indent-less")
        || name == QStringLiteral("bold") || name == QStringLiteral("italic") || name == QStringLiteral("code")
        || name == QStringLiteral("check")
        || name == QStringLiteral("focus") || name == QStringLiteral("page-card") || name == QStringLiteral("chevron-up") || name == QStringLiteral("chevron-down")
        || name == QStringLiteral("ai") || name == QStringLiteral("settings") || name == QStringLiteral("trash") || name == QStringLiteral("edit") || name == QStringLiteral("flow")
        || name == QStringLiteral("theme-light") || name == QStringLiteral("theme-dark") || name == QStringLiteral("plus")) kind = name;
    else if (name.contains(QStringLiteral("关闭"))) kind = QStringLiteral("close");
    else if (name.contains(QStringLiteral("新建笔记"))) kind = QStringLiteral("new");
    else if (name.contains(QStringLiteral("新建"))) kind = QStringLiteral("file-md");
    else if (name.contains(QStringLiteral("Word"))) kind = QStringLiteral("word");
    else if (name.contains(QStringLiteral("保存"))) kind = QStringLiteral("save");
    else if (name.contains(QStringLiteral("撤销"))) kind = QStringLiteral("undo");
    else if (name.contains(QStringLiteral("重做"))) kind = QStringLiteral("redo");
    else if (name.contains(QStringLiteral("加粗"))) kind = QStringLiteral("bold");
    else if (name.contains(QStringLiteral("斜体"))) kind = QStringLiteral("italic");
    else if (name.contains(QStringLiteral("图片"))) kind = QStringLiteral("image");
    else if (name.contains(QStringLiteral("流程图"))) kind = QStringLiteral("flow");
    else if (name.contains(QStringLiteral("代码块"))) kind = QStringLiteral("code");
    else if (name.contains(QStringLiteral("警告框"))) kind = QStringLiteral("alert");
    else if (name.contains(QStringLiteral("表格"))) kind = QStringLiteral("table");
    else if (name.contains(QStringLiteral("居中版心"))) kind = QStringLiteral("page-card");
    else if (name.contains(QStringLiteral("查找")) || name.contains(QStringLiteral("搜索"))) kind = QStringLiteral("search");
    else if (name.contains(QStringLiteral("回收站")) || name.contains(QStringLiteral("删除"))) kind = QStringLiteral("trash");
    else if (name.contains(QStringLiteral("重命名"))) kind = QStringLiteral("edit");
    else if (name.contains(QStringLiteral("文件树"))) kind = QStringLiteral("sidebar");
    else if (name == QStringLiteral("outline") || name.contains(QStringLiteral("文档目录")) || name.contains(QStringLiteral("大纲"))) kind = QStringLiteral("outline");
    else if (name == QStringLiteral("calendar") || name.contains(QStringLiteral("日期")) || name.contains(QStringLiteral("时间"))) kind = QStringLiteral("calendar");
    else if (name == QStringLiteral("refresh") || name.contains(QStringLiteral("刷新"))) kind = QStringLiteral("refresh");
    else if (name == QStringLiteral("sort") || name.contains(QStringLiteral("排序"))) kind = QStringLiteral("sort");
    else if (name.contains(QStringLiteral("目录")) || name.contains(QStringLiteral("工作区")) || name == QStringLiteral("folder")) kind = QStringLiteral("folder");
    else if (name.contains(QStringLiteral("打开文件")) || name == QStringLiteral("file")) kind = QStringLiteral("file-md");
    if (kind.isEmpty()) return {};
    static QHash<QString, QIcon> cache;
    if (cache.contains(kind)) return cache.value(kind);
    QIcon result(new CrispIconEngine(kind));
    cache.insert(kind, result);
    return result;
}

QFileIconProvider *fileIcons() {
    static Icons provider;
    return &provider;
}

void ensureInitialized() {
    if (!styleInstalled) apply(activeMode);
}

void apply(Mode mode) {
    auto app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (!app) return;
    if (!styleInstalled) {
        styleInstalled = true;
        app->setStyle(new CardProxyStyle);
        QFont uiFont(QStringLiteral("Microsoft YaHei UI"), 9);
        uiFont.setStyleStrategy(QFont::PreferAntialias);
        uiFont.setHintingPreference(QFont::PreferFullHinting);
        app->setFont(uiFont);
        app->installEventFilter(new WindowFrameWatcher(app));
    } else if (activeMode == mode && !app->styleSheet().isEmpty()) {
        return;
    }
    activeMode = mode;

    QPalette palette;
    if (mode == Mode::Dark) {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#111215")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#e3e7ed")));
        palette.setColor(QPalette::Base, QColor(QStringLiteral("#0b0d10")));
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#15181e")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#e3e7ed")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#1c1f26")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#dce1ea")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#234838")));
        palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#f4f8f6")));
        palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#646d7b")));
        palette.setColor(QPalette::Link, QColor(QStringLiteral("#6cb6ff")));
        palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#565e6b")));
        palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(QStringLiteral("#565e6b")));
        palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#1b1e26")));
        palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#e6eaf0")));
        app->setPalette(palette);
        app->setStyleSheet(darkStyleSheet());
    } else {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#eef2f0")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#232d28")));
        palette.setColor(QPalette::Base, Qt::white);
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f5f8f6")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#1f2824")));
        palette.setColor(QPalette::Button, Qt::white);
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#2c3832")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#d8e8df")));
        palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#1c382b")));
        palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#8b9991")));
        palette.setColor(QPalette::Link, QColor(QStringLiteral("#20699e")));
        palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#a3aea8")));
        palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(QStringLiteral("#a3aea8")));
        palette.setColor(QPalette::ToolTipBase, Qt::white);
        palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#27352e")));
        app->setPalette(palette);
        app->setStyleSheet(lightStyleSheet());
    }

    for (auto widget : QApplication::topLevelWidgets()) {
        syncNativeTitleBar(widget);
        widget->update();
    }
}

void toggle() {
    apply(activeMode == Mode::Light ? Mode::Dark : Mode::Light);
}
} // namespace Theme
