// AirPlayMath, GPL-3.0-or-later. All dimensions below are Qt logical pixels.
#pragma once
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainterPath>
#include <QWindow>
#include <cmath>

namespace ui {
inline QFont type(int pixels, QFont::Weight weight=QFont::Normal) {
#ifdef __APPLE__
    QFont font=QApplication::font();
#else
    QFont font("Segoe UI");
#endif
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

inline void mark(QPainter &p, QRectF area) {
    p.save();
    p.translate(area.topLeft());
    p.scale(area.width()/32,area.height()/32);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient bg(0,0,29,32);
    bg.setColorAt(0,QColor("#9da9ff"));
    bg.setColorAt(1,QColor("#6262e7"));
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(QRectF(0,0,32,32),9,9);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white,2.4,Qt::SolidLine,Qt::RoundCap));
    QPainterPath curve(QPointF(6,23));
    curve.cubicTo(12,21,10,10,16,10);
    curve.cubicTo(22,10,20,21,26,23);
    p.drawPath(curve);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#83ffda"));
    p.drawEllipse(QPointF(16,10),3.1,3.1);
    p.restore();
}

inline QIcon icon() {
    QIcon result;
    for (int size:{16,24,32,48,64,128,256}) {
        QPixmap pix(size,size);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        mark(p,QRectF(0,0,size,size));
        p.end();
        result.addPixmap(pix);
    }
    return result;
}

// The waiting artwork is static, without any connection details or controls.
// During a lesson the board's normal video path never calls this function.
inline void waiting(QPainter &p, QSize size) {
    const auto mid=QPointF(size.width()/2.,size.height()/2.);
    qreal s=qBound(.68,qMin(size.width()/540.,size.height()/370.),1.25);
    QRadialGradient glow(mid-QPointF(0,48*s),480*s);
    glow.setColorAt(0,QColor("#202952"));
    glow.setColorAt(.62,QColor("#131b32"));
    glow.setColorAt(1,QColor("#0d1323"));
    p.fillRect(QRect(QPoint(),size),glow);
    p.save();
    p.translate(mid);
    for(int y=-(size.height()/48)*24;y<=size.height()/2;y+=24) {
        for(int x=-(size.width()/48)*24;x<=size.width()/2;x+=24) {
            double radius=std::hypot(x/(s*192.),(y+s*6)/(s*159.));
            int alpha=int(42*std::clamp((radius-.68)/.65,0.,1.));
            if (!alpha) continue;
            p.setPen(QPen(QColor(160,177,243,alpha),1.6,Qt::SolidLine,Qt::RoundCap));
            p.drawPoint(x,y);
        }
    }
    p.scale(s,s);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(0,-62);
    p.setPen(QPen(QColor("#7084b8"),1.3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawLine(-112,27,112,27);
    p.drawLine(0,55,0,-66);
    p.drawPolyline(QPolygonF{{106,23},{112,27},{106,31}});
    p.drawPolyline(QPolygonF{{-4,-60},{0,-66},{4,-60}});
    for(int x=-80;x<=80;x+=20) if(x) p.drawLine(x,24,x,30);
    p.setPen(QPen(QColor("#798ac0"),1,Qt::DashLine));
    p.drawLine(48,-6,48,27);
    p.drawLine(0,-6,48,-6);
    // y = x²/64 - 42, its tangent at x=48, and the point of contact.
    QPainterPath curve(QPointF(-76,48.25));
    curve.quadTo(0,-132.25,76,48.25);
    p.setPen(QPen(QColor("#a3afff"),3.6,Qt::SolidLine,Qt::RoundCap));
    p.drawPath(curve);
    p.setPen(QPen(QColor("#63e2c2"),2.2,Qt::SolidLine,Qt::RoundCap));
    p.drawLine(14,-57,84,48);
    p.setPen(QPen(QColor("#192348"),2));
    p.setBrush(QColor("#75f3d1"));
    p.drawEllipse(QPointF(48,-6),5.5,5.5);
    p.translate(0,62);
    p.setPen(QColor("#f5f7ff"));
    p.setFont(type(32,QFont::DemiBold));
    p.drawText(QRectF(-165,18,330,48),Qt::AlignCenter,"AirPlayMath");
    p.setFont(type(16));
    p.setPen(QColor("#a9b8d8"));
    p.drawText(QRectF(-170,71,340,26),Qt::AlignCenter,"Интерактивная доска");
    p.restore();
}

enum Glyph { Pause, Play, Compact, Expand, Minimize, Close, Full, Restore, Pin, Unpin };

inline void glyph(QPainter &p, Glyph id, QPointF at, QColor color, double scale=1.) {
    p.save();
    p.translate(at);
    p.scale(scale,scale);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    switch(id) {
    case Pause:
        p.setPen(Qt::NoPen); p.setBrush(color);
        for(int x:{-6,2}) p.drawRoundedRect(QRectF(x,-7,4,14),1.2,1.2);
        break;
    case Play:
        p.setBrush(color);
        p.drawPolygon(QPolygonF{{-4.5,-6.5},{6,0},{-4.5,6.5}});
        break;
    case Compact: case Expand:
        p.drawRoundedRect(QRectF(-8,-6,16,12),2,2);
        if(id==Compact) p.fillRect(QRectF(-1,0,7,4),color);
        else p.drawLine(-7,-2,7,-2);
        break;
    case Minimize: p.drawLine(-5,1,5,1); break;
    case Close: p.drawLine(-5,-5,5,5); p.drawLine(-5,5,5,-5); break;
    case Full: case Restore:
        for(int i=0;i<4;i++) {
            if(id==Full) p.drawPolyline(QPolygonF{{-7,-3},{-7,-7},{-3,-7}});
            else p.drawPolyline(QPolygonF{{-7,-3},{-3,-3},{-3,-7}});
            p.rotate(90);
        }
        break;
    case Pin: case Unpin:
        p.rotate(35);
        if(id==Pin) p.setBrush(color);
        p.drawPolygon(QPolygonF{{-4,-7},{4,-7},{3,-5},{3,-2},{6,1.5},{-6,1.5},{-3,-2},{-3,-5}});
        p.drawLine(0,2,0,8);
        break;
    }
    p.restore();
}

class Control final : public QPushButton {
public:
    Glyph symbol;
    bool primary=false, shortcut=false;
    Control(QWidget *parent,Glyph id,QString title,QString label={})
        :QPushButton(label,parent),symbol(id) {
        setAccessibleName(title);
        setToolTip(title);
        setCursor(Qt::PointingHandCursor);
        setAutoRepeat(false);
        setFocusPolicy(Qt::StrongFocus);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF box=QRectF(rect()).adjusted(1,1,-1,-1);
        auto fg=QColor(isChecked()?"#aebaff":"#c3cce0");
        auto bg=QColor(Qt::transparent);
        const bool hover=underMouse() && isEnabled();
        if (primary) {
            bool play=symbol==Play;
            fg=QColor(isEnabled()?"#0d1531":"#9eaac4");
            bg=QColor(play?"#69e7c2":"#a8b6ff");
            if (!isEnabled()) bg=QColor("#2b354a");
            else if(isDown()) bg=bg.darker(116);
            else if(hover) bg=bg.lighter(109);
        } else if (hover || isDown()) {
            bg=QColor(symbol==Close?"#a23750":isDown()?"#343f5a":"#29344d");
            fg=Qt::white;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(box,primary?11:7,primary?11:7);
        if(hasFocus() && window()->isActiveWindow()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(primary?QColor("#31407f"):QColor("#a8b6ff"),1.35));
            p.drawRoundedRect(box.adjusted(3,3,-3,-3),7,7);
        }
        const int cy=height()/2;
        if (primary) {
            const bool small=height()<48;
            int x=small?18:26;
            if (small && !shortcut) x=width()/2;
            glyph(p,symbol,QPointF(x,cy),fg,small?.86:1.);
            if(!small) {
                p.setPen(fg);
                p.setFont(type(16,QFont::DemiBold));
                p.drawText(QRect(46,0,width()-104,height()),Qt::AlignVCenter|Qt::AlignLeft,text());
            }
            if(shortcut && isEnabled()) {
                QRect key(width()-(small?39:51),cy-11,small?30:36,22);
                p.setPen(QPen(QColor(16,30,65,58),1));
                p.setBrush(QColor(255,255,255,55));
                p.drawRoundedRect(key,5,5);
                p.setPen(fg);
                p.setFont(type(12,QFont::DemiBold));
                p.drawText(key,Qt::AlignCenter,"F8");
            }
        } else if(text().isEmpty()) {
            glyph(p,symbol,box.center(),fg);
        } else {
            p.setFont(type(13,QFont::Medium));
            int x=(width()-p.fontMetrics().horizontalAdvance(text())-24)/2;
            glyph(p,symbol,QPointF(x+8,cy),fg,.9);
            p.setPen(fg);
            p.drawText(QRect(x+24,0,width()-x-24,height()),Qt::AlignVCenter|Qt::AlignLeft,text());
        }
    }
    void enterEvent(QEnterEvent *e) override { QPushButton::enterEvent(e); update(); }
    void leaveEvent(QEvent *e) override { QPushButton::leaveEvent(e); update(); }
};
}
