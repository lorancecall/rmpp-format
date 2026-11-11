// Probe: call SceneController::setTextStyle(scene::CharacterStyle::Type) from C++ (arg: 1 bold, 2 italic) and
// read textStyles before and after.
#include <QtCore/QMetaMethod>
#include <QtQuick/QQuickItem>

extern "C" void rmpp_format_probe(QQuickItem *bar, const char *arg) {
    QObject *sc = bar ? bar->property("sceneController").value<QObject *>() : nullptr;
    if (!sc) { qWarning("[probe] no sceneController"); return; }
    const QMetaObject *mo = sc->metaObject();
    const int idx = mo->indexOfMethod("setTextStyle(scene::CharacterStyle::Type)");
    int style = QByteArray(arg).toInt();
    qWarning("[probe] before textStyles=%d idx=%d", sc->property("textStyles").toInt(), sc->property("textCursorIndex").toInt());
    void *a[] = {nullptr, &style};
    sc->qt_metacall(QMetaObject::InvokeMetaMethod, idx, a);
    qWarning("[probe] after textStyles=%d", sc->property("textStyles").toInt());
}
