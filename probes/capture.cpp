// Probe: keep a copy of the next completed pen stroke (a Line) and dump its bytes, to learn the Line layout.
//   arg "hook": watch strokeCompleted(Line) on every pen input handler
//   arg "dump": print the last captured Line
#include <cstring>
#include <functional>

#include <QtCore/QMetaMethod>
#include <QtCore/QMetaType>
#include <QtGui/QGuiApplication>
#include <QtGui/QWindow>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>

namespace {
QVariant g_last;
int g_count = 0;

class Catcher : public QObject {
public:
    using QObject::QObject;
    int qt_metacall(QMetaObject::Call c, int id, void **a) override {
        id = QObject::qt_metacall(c, id, a);
        if (id < 0 || c != QMetaObject::InvokeMetaMethod) return id;
        if (id == 0) {
            QMetaType mt = QMetaType::fromName("Line");
            g_last = QVariant(mt, a[1]);
            ++g_count;
            qWarning("[probe] stroke captured #%d", g_count);
        }
        return id - 1;
    }
};

void walk(QQuickItem *it, const std::function<void(QQuickItem *)> &f, int d = 0) {
    if (!it || d > 250) return;
    f(it);
    for (QQuickItem *k : it->childItems()) walk(k, f, d + 1);
}

void dump() {
    if (!g_last.isValid()) { qWarning("[probe] nothing captured"); return; }
    const unsigned char *p = static_cast<const unsigned char *>(g_last.constData());
    const QMetaObject *mo = g_last.metaType().metaObject();
    int n = 0;
    for (int i = 0; i < mo->propertyCount(); ++i) {
        QVariant v = mo->property(i).readOnGadget(p);
        if (qstrcmp(mo->property(i).name(), "pointCount") == 0) n = v.toInt();
        qWarning("[probe] %s = %s", mo->property(i).name(), qPrintable(v.toString().isEmpty() ? QString::fromLatin1(v.typeName()) : v.toString()));
    }
    QRectF br = mo->property(mo->indexOfProperty("boundingRect")).readOnGadget(p).toRectF();
    qWarning("[probe] bounds %.1f %.1f %.1f %.1f", br.x(), br.y(), br.width(), br.height());
    for (int off = 0; off < 88; off += 8) {
        quint64 w; std::memcpy(&w, p + off, 8);
        float f0, f1; std::memcpy(&f0, p + off, 4); std::memcpy(&f1, p + off + 4, 4);
        qWarning("[probe] +%02d %016llx  i32 %d %d  f %.3f %.3f", off, (unsigned long long)w, int(w & 0xffffffff), int(w >> 32), f0, f1);
    }
    // vectors: (begin, end) pairs whose span divides by the point count
    for (int off = 0; off + 16 <= 88; off += 8) {
        quint64 b, e; std::memcpy(&b, p + off, 8); std::memcpy(&e, p + off + 8, 8);
        if (!b || e <= b || n <= 0 || (e - b) % n || (e - b) / n > 64) continue;
        const int sz = int((e - b) / n);
        qWarning("[probe] vector at +%d: element size %d", off, sz);
        for (int k = 0; k < qMin(n, 3); ++k) {
            const float *f = reinterpret_cast<const float *>(b + quint64(k) * sz);
            QByteArray s;
            for (int j = 0; j < sz / 4; ++j) s += QByteArray::number(f[j], 'f', 3) + " ";
            qWarning("[probe]   pt%d: %s", k, s.constData());
        }
        const unsigned char *q = reinterpret_cast<const unsigned char *>(b);
        qWarning("[probe]   pt0 hex %s", QByteArray(reinterpret_cast<const char *>(q), sz).toHex(' ').constData());
    }
}
} // namespace

extern "C" void rmpp_format_probe(QQuickItem *, const char *arg) {
    if (qstrcmp(arg, "dump") == 0) { dump(); return; }
    static Catcher *c = new Catcher(qApp);
    int hooked = 0;
    for (QWindow *w : QGuiApplication::allWindows())
        if (auto *qw = qobject_cast<QQuickWindow *>(w))
            walk(qw->contentItem(), [&](QQuickItem *it) {
                int si = it->metaObject()->indexOfSignal("strokeCompleted(Line)");
                if (si < 0 || it->property("_rmppCap").toBool()) return;
                it->setProperty("_rmppCap", true);
                QMetaObject::connect(it, si, c, c->metaObject()->methodCount());
                qWarning("[probe] hooked %s", it->metaObject()->className());
                ++hooked;
            });
    qWarning("[probe] hooked %d", hooked);
}
