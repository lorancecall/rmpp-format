// Probe: learn the in-memory layout of xochitl's Line (88 bytes) without a real stroke. Works on a raw copy of a
// default-constructed Line that is never destroyed; only reads gadget properties (tool, pointCount, boundingRect).
#include <cstring>

#include <QtCore/QMetaProperty>
#include <QtCore/QMetaType>
#include <QtCore/QRectF>
#include <QtQuick/QQuickItem>

static QVariant prop(const QMetaObject *mo, const void *p, const char *n) {
    return mo->property(mo->indexOfProperty(n)).readOnGadget(p);
}

extern "C" void rmpp_format_probe(QQuickItem *, const char *) {
    QMetaType mt = QMetaType::fromName("Line");
    const QMetaObject *mo = mt.metaObject();
    const int size = int(mt.sizeOf());
    void *def = mt.create();
    unsigned char *p = static_cast<unsigned char *>(::operator new(size));
    std::memcpy(p, def, size);
    QByteArray hex = QByteArray(reinterpret_cast<char *>(p), size).toHex(' ');
    qWarning("[probe] default Line: %s", hex.constData());
    qWarning("[probe] default tool=%d count=%d", prop(mo, p, "tool").toInt(), prop(mo, p, "pointCount").toInt());
    // tool: a 4-byte field that makes `tool` read 18
    for (int off = 0; off + 4 <= size; off += 4) {
        qint32 old; std::memcpy(&old, p + off, 4);
        qint32 v = 18; std::memcpy(p + off, &v, 4);
        if (prop(mo, p, "tool").toInt() == 18) qWarning("[probe] tool at +%d (default %d)", off, old);
        std::memcpy(p + off, &old, 4);
    }
    // points vector: begin/end pair that changes pointCount
    static char buf[4096] = {};
    for (int off = 0; off + 16 <= size; off += 8) {
        unsigned char save[16]; std::memcpy(save, p + off, 16);
        quint64 b = quint64(buf), e = quint64(buf + 240);
        std::memcpy(p + off, &b, 8); std::memcpy(p + off + 8, &e, 8);
        const int n = prop(mo, p, "pointCount").toInt();
        if (n > 0) {
            const int sz = 240 / n;
            qWarning("[probe] points vector at +%d, %d points -> element size %d", off, n, sz);
            // which floats are x and y: give each float slot a distinct value and read the bounds
            for (int slot = 0; slot < sz / 4; ++slot) {
                std::memset(buf, 0, sizeof buf);
                for (int k = 0; k < n; ++k) {
                    float v = 100.0f + 10.0f * k;
                    std::memcpy(buf + k * sz + slot * 4, &v, 4);
                }
                QRectF r = prop(mo, p, "boundingRect").toRectF();
                qWarning("[probe]   float slot %d -> bounds %.1f %.1f %.1f %.1f", slot, r.x(), r.y(), r.width(), r.height());
            }
            std::memset(buf, 0, sizeof buf);
        }
        std::memcpy(p + off, save, 16);
    }
    mt.destroy(def);
}
