// Probe: highlight typed characters [start, end) with a synthetic highlighter Line.
//   arg "START END [COLOR] [WIDTH]"   COLOR = Line::Color (3 yellow, 4 green, 5 pink, 14 blue, 15 orange, 16 gray)
// Line layout (OS 3.29, 88 bytes): +0 tool, +4 color, +8 argb, +16 QList<Point> (d, ptr, size), +40 double 1.0,
// +56 cached bounds. Point = 14 bytes: float x, y; u16 speed, width; u8 direction, pressure.
#include <cstring>

#include <QtCore/QMetaMethod>
#include <QtCore/QMetaType>
#include <QtCore/QPointer>
#include <QtCore/QRectF>
#include <QtCore/QTimer>
#include <QtQuick/QQuickItem>

#pragma pack(push, 1)
struct Pt { float x, y; quint16 speed, width; quint8 direction, pressure; };
#pragma pack(pop)
static_assert(sizeof(Pt) == 14, "point size");

static bool call(QObject *o, const char *sig, void **a) {
    const int i = o->metaObject()->indexOfMethod(sig);
    if (i < 0) { qWarning("[probe] no method %s", sig); return false; }
    o->qt_metacall(QMetaObject::InvokeMetaMethod, i, a);
    return true;
}

extern "C" void rmpp_format_probe(QQuickItem *bar, const char *arg) {
    QObject *sc = bar ? bar->property("sceneController").value<QObject *>() : nullptr;
    if (!sc) { qWarning("[probe] no sceneController"); return; }
    const QList<QByteArray> a = QByteArray(arg).split(' ');
    int s = a.value(0).toInt(), e = a.value(1).toInt();
    const int color = a.size() > 2 ? a[2].toInt() : 3;
    const int width = a.size() > 3 ? a[3].toInt() : 0;
    void *sa[] = {nullptr, &s, &e};
    call(sc, "selectTextRange(int,int)", sa);
    QPointer<QObject> scp(sc);
    const int restore = sc->property("textCursorIndex").toInt();
    QTimer::singleShot(400, sc, [scp, color, width, restore] {
        if (!scp) return;
        const QRectF r = scp->property("textSelectionBounds").toRectF().normalized();
        const QPointF pa = scp->property("textCursorAnchorPosition").toPointF();
        const QPointF pc = scp->property("textCursorPosition").toPointF();
        const int lh = scp->property("textLineHeight").toInt();
        qWarning("[probe] anchor %.1f %.1f cursor %.1f %.1f lineHeight %d", pa.x(), pa.y(), pc.x(), pc.y(), lh);
        qWarning("[probe] selection bounds %.1f %.1f %.1f %.1f", r.x(), r.y(), r.width(), r.height());
        void *na[] = {nullptr};
        call(scp, "clearSelectedText()", na);
        if (r.isEmpty()) return;
        // one stroke per visual line: first line anchor -> column right, last line column left -> cursor
        QRectF col;
        { int i = scp->metaObject()->indexOfProperty("rootDocumentBoundingRect"); if (i >= 0) col = scp->metaObject()->property(i).read(scp).toRectF().normalized(); }
        qWarning("[probe] column %.1f %.1f %.1f %.1f", col.x(), col.y(), col.width(), col.height());
        QList<QPair<QPointF, QPointF>> segs;
        const double ya = pa.y() - lh / 2.0, yc = pc.y() - lh / 2.0;
        if (qAbs(pc.y() - pa.y()) < lh / 2.0) segs.append({QPointF(pa.x(), ya), QPointF(pc.x(), yc)});
        else {
            segs.append({QPointF(pa.x(), ya), QPointF(col.right(), ya)});
            segs.append({QPointF(col.left(), yc), QPointF(pc.x(), yc)});
        }
        QMetaType mt = QMetaType::fromName("Line");
        if (!mt.isValid()) return;
        for (const auto &sg : segs) {
            QVariant v(mt);
            auto *p = static_cast<unsigned char *>(v.data());
            qint32 tool = 18;
            std::memcpy(p + 0, &tool, 4);
            std::memcpy(p + 4, &color, 4);
            QList<Pt> pts;
            const int n = 12;
            const quint16 w = quint16((width > 0 ? width : lh) * 4);
            for (int k = 0; k < n; ++k) {
                const double t = double(k) / (n - 1);
                pts.append(Pt{float(sg.first.x() + (sg.second.x() - sg.first.x()) * t), float(sg.first.y()), 0, w, 0, 255});
            }
            new (p + 16) QList<Pt>(std::move(pts));
            int snap = 1;
            void *ha[] = {nullptr, p, &snap};
            call(scp, "highlightWithLine(Line,SceneController::LineSnapMode)", ha);
            qWarning("[probe] segment %.1f,%.1f -> %.1f,%.1f", sg.first.x(), sg.first.y(), sg.second.x(), sg.second.y());
        }
        int c = restore;
        void *ra[] = {nullptr, &c, &c};
        call(scp, "selectTextRange(int,int)", ra);
    });
}
