// Probe: what SceneController and the Line value type offer (for typed-text highlights).
#include <QtCore/QMetaMethod>
#include <QtCore/QMetaType>
#include <QtCore/QRegularExpression>
#include <QtQuick/QQuickItem>

static void dumpMo(const QMetaObject *mo, const QRegularExpression &re) {
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QByteArray s = mo->method(i).methodSignature();
        if (re.match(QString::fromLatin1(s)).hasMatch()) qWarning("[probe] method %s", s.constData());
    }
    for (int i = 0; i < mo->constructorCount(); ++i) qWarning("[probe] ctor %s", mo->constructor(i).methodSignature().constData());
    for (int i = 0; i < mo->propertyCount(); ++i)
        if (re.match(QString::fromLatin1(mo->property(i).name())).hasMatch())
            qWarning("[probe] prop %s %s", mo->property(i).typeName(), mo->property(i).name());
    for (int i = 0; i < mo->enumeratorCount(); ++i) {
        QMetaEnum e = mo->enumerator(i);
        QByteArray v;
        for (int k = 0; k < e.keyCount(); ++k) v += QByteArray(e.key(k)) + "=" + QByteArray::number(e.value(k)) + " ";
        qWarning("[probe] enum %s: %s", e.name(), v.constData());
    }
}

extern "C" void rmpp_format_probe(QQuickItem *bar, const char *arg) {
    qWarning("[probe] bar=%p arg=%s", (void *)bar, arg);
    QObject *sc = bar ? bar->property("sceneController").value<QObject *>() : nullptr;
    if (sc) {
        qWarning("[probe] sceneController %s", sc->metaObject()->className());
        dumpMo(sc->metaObject(), QRegularExpression(QStringLiteral("(?i)highlight|style|range|select|line|text")));
        qWarning("[probe] textStyles=%d sel=%d idx=%s", sc->property("textStyles").toInt(), sc->property("textSelectionStyles").toInt(),
                 qPrintable(sc->property("textCursorIndex").toString()));
    }
    for (const char *n : {"Line", "Line*", "Point", "SceneGlyphRangeItem", "scene::CharacterStyle::Types", "TextFormatting"}) {
        QMetaType mt = QMetaType::fromName(n);
        if (!mt.isValid()) { qWarning("[probe] type %s: none", n); continue; }
        qWarning("[probe] type %s id=%d size=%d flags=0x%x ds=%d dbg=%d defctor=%d", n, mt.id(), int(mt.sizeOf()), unsigned(mt.flags()),
                 mt.hasRegisteredDataStreamOperators(), mt.hasRegisteredDebugStreamOperator(), mt.isDefaultConstructible());
        if (const QMetaObject *mo = mt.metaObject()) dumpMo(mo, QRegularExpression(QStringLiteral(".")));
    }
}
