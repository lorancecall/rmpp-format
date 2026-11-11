// Probe: Line points as a QList at +16 (d, ptr, size). Raw, unowned data (d = null) on a copy that is never destroyed.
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
    const QMetaObject *mo = mt.isValid() ? mt.metaObject() : nullptr;
    if (!mo) { qWarning("[probe] no Line type yet"); return; }
    const int size = int(mt.sizeOf());
    void *def = mt.create();
    unsigned char *p = static_cast<unsigned char *>(::operator new(size));
    std::memcpy(p, def, size);
    static unsigned char fresh[128];
    std::memcpy(fresh, def, size);
    mt.destroy(def);
    static float buf[256];
    quint64 zero = 0, ptr = quint64(buf);
    std::memcpy(p + 16, &zero, 8);
    std::memcpy(p + 24, &ptr, 8);
    qint64 n = 1;
    std::memcpy(p + 32, &n, 8);
    qWarning("[probe] count=%d", prop(mo, p, "pointCount").toInt());
    // one point: which float slots are x / y
    for (int slot = 0; slot < 0; ++slot) {
        std::memset(buf, 0, sizeof buf);
        buf[slot] = 123.0f;
        std::memcpy(p + 40, fresh + 40, size - 40);
        QRectF r = prop(mo, p, "boundingRect").toRectF();
        QByteArray tail = QByteArray(reinterpret_cast<char *>(p + 40), size - 40).toHex(' ');
        qWarning("[probe] slot %d -> %.1f %.1f %.1f %.1f | %s", slot, r.x(), r.y(), r.width(), r.height(), tail.constData());
    }
    // two points: stride (x = slot 0 assumed; corrected below by the log)
    n = 2;
    std::memcpy(p + 32, &n, 8);
    for (int stride = 8; stride <= 600; stride += 2) {
        std::memset(buf, 0, sizeof buf);
        buf[0] = 10.0f; buf[1] = 10.0f;
        { float a = 500.0f, b = 700.0f; std::memcpy(reinterpret_cast<char *>(buf) + stride, &a, 4); std::memcpy(reinterpret_cast<char *>(buf) + stride + 4, &b, 4); }
        std::memcpy(p + 40, fresh + 40, size - 40);
        QRectF r = prop(mo, p, "boundingRect").toRectF();
        QByteArray tail = QByteArray(reinterpret_cast<char *>(p + 40), size - 40).toHex(' ');
        qWarning("[probe] stride %d bytes -> %.1f %.1f %.1f %.1f", stride, r.x(), r.y(), r.width(), r.height());
    }
    { std::memset(buf, 0, sizeof buf); buf[0] = 10.0f; buf[1] = 10.0f;
      std::memcpy(p + 40, fresh + 40, size - 40);
      QByteArray t = QByteArray(reinterpret_cast<char *>(p), size).toHex(' ');
      qWarning("[probe] full %s", t.constData()); }
    qWarning("[probe] done");
}
