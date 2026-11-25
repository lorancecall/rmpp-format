// rmpp-format: word-processor style character formatting while typing on the reMarkable Paper Pro (xochitl, loaded
// with LD_PRELOAD via rmpp-preload). Adds Bold, Italic and a highlight colour to the format bar above the on-screen
// keyboard (QML FormatMenuVirtualKeyboard).
//
// Bold / Italic call xochitl's own SceneController::setTextStyle(scene::CharacterStyle::Type), the same call as the
// B / I buttons of the text selection menu: with a selection it formats the selection, without one it toggles the
// style at the cursor, so the next typed characters get it.
//
// Colour: typed text has no colour in xochitl's document model, only highlights (the highlighter pen snapped to
// text, stored as glyph ranges). With a colour on, the add-on remembers where typing started and, when a stretch of
// typing ends (pause, cursor moved elsewhere, colour changed, keyboard closed), selects that range for a moment to
// get its positions and calls SceneController::highlightWithLine() with a highlighter Line across it, one stroke per
// visual line, the same call the highlighter pen makes. With text selected, choosing a colour highlights the selection.
#include <dlfcn.h>

#include <cstring>
#include <functional>
#include <memory>
#include <utility>

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QMetaMethod>
#include <QtCore/QMetaType>
#include <QtCore/QPointer>
#include <QtCore/QRectF>
#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QInputMethod>
#include <QtGui/QInputMethodQueryEvent>
#include <QtGui/QWindow>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlContext>
#include <QtQml/QQmlEngine>
#include <QtQml/QQmlPropertyMap>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>

namespace {

QQmlPropertyMap *g_state = nullptr;   // "color" (Line::Color, 0 = off), "command" (written by the buttons)
QPointer<QQuickItem> g_bar;           // xochitl's keyboard format bar

QQuickItem *findItem(QQuickItem *root, const std::function<bool(QQuickItem *)> &pred, int depth = 0) {
    if (!root || depth > 250) return nullptr;
    if (pred(root)) return root;
    for (QQuickItem *k : root->childItems())
        if (QQuickItem *f = findItem(k, pred, depth + 1)) return f;
    return nullptr;
}

bool classStarts(QObject *o, const char *prefix) {
    return qstrncmp(o->metaObject()->className(), prefix, qstrlen(prefix)) == 0;
}

QObject *sceneController() {
    return g_bar ? g_bar->property("sceneController").value<QObject *>() : nullptr;
}

bool invoke(QObject *o, const char *sig, void **args) {
    const int i = o ? o->metaObject()->indexOfMethod(sig) : -1;
    if (i < 0) { qWarning("[rmpp-format] missing %s", sig); return false; }
    o->qt_metacall(QMetaObject::InvokeMetaMethod, i, args);
    return true;
}

void selectRange(QObject *sc, int s, int e) {
    void *a[] = {nullptr, &s, &e};
    invoke(sc, "selectTextRange(int,int)", a);
}

// ---------------------------------------------------------------------------------------------------------------
// Highlights

// xochitl's Line (OS 3.29): 88 bytes, +0 Line::Tool, +4 Line::Color, +8 ARGB, +16 QList<Point>, +40 double (1.0),
// +56 cached bounds. Point: 14 bytes as in the .rm v6 format. Checked at start-up against the gadget's properties.
#pragma pack(push, 1)
struct Point { float x, y; quint16 speed, width; quint8 direction, pressure; };
#pragma pack(pop)
static_assert(sizeof(Point) == 14, "Point is 14 bytes");
constexpr int kHighlighterV2 = 18;
bool g_lineOk = false;

bool checkLineLayout() {
    QMetaType mt = QMetaType::fromName("Line");
    const QMetaObject *mo = mt.isValid() ? mt.metaObject() : nullptr;
    if (!mo || mt.sizeOf() != 88) return false;
    QVariant v(mt);
    auto *p = static_cast<unsigned char *>(v.data());
    qint32 tool = kHighlighterV2;
    std::memcpy(p, &tool, 4);
    new (p + 16) QList<Point>({Point{10, 20, 0, 40, 0, 255}, Point{110, 20, 0, 40, 0, 255}});
    const QRectF b = mo->property(mo->indexOfProperty("boundingRect")).readOnGadget(p).toRectF();
    // (isHighlighter is not checked; highlightWithLine accepts Highlighterv2 lines)
    const int tl = mo->property(mo->indexOfProperty("tool")).readOnGadget(p).toInt();
    const int n = mo->property(mo->indexOfProperty("pointCount")).readOnGadget(p).toInt();
    // bounds = the points plus a fixed margin (16 px for this tool), so only check that they enclose both points
    const bool ok = tl == kHighlighterV2 && n == 2 && b.left() <= 10 && b.left() > -40 && b.right() >= 110 && b.right() < 160
        && b.top() <= 20 && b.bottom() >= 20;
    qWarning("[rmpp-format] Line layout %s (tool %d, points %d, bounds %.1f..%.1f)", ok ? "ok" : "unknown: highlights off",
             tl, n, b.left(), b.right());
    return ok;
}

void highlightSegment(QObject *sc, int color, QPointF a, QPointF b, double width) {
    QMetaType mt = QMetaType::fromName("Line");
    QVariant v(mt);
    auto *p = static_cast<unsigned char *>(v.data());
    qint32 tool = kHighlighterV2, col = color;
    std::memcpy(p + 0, &tool, 4);
    std::memcpy(p + 4, &col, 4);
    QList<Point> pts;
    const int n = 12;
    for (int k = 0; k < n; ++k) {
        const double t = double(k) / (n - 1);
        pts.append(Point{float(a.x() + (b.x() - a.x()) * t), float(a.y() + (b.y() - a.y()) * t), 0,
                         quint16(width * 4), 0, 255});
    }
    new (p + 16) QList<Point>(std::move(pts));   // the default Line's list is empty: nothing to release
    int snap = 1;                                  // SceneController::SnapEnabled
    void *args[] = {nullptr, p, &snap};
    invoke(sc, "highlightWithLine(Line,SceneController::LineSnapMode)", args);
}

// While a range is selected to measure it, typed keys would replace it: hold them and send them afterwards.
bool g_busy = false;
QList<QPair<QPointer<QObject>, QEvent *>> g_held;
QPointer<QQuickItem> g_buttons;   // our Row on the format bar

bool containsScenePoint(QQuickItem *i, QPointF scenePos) {
    return i && i->isVisible() && i->contains(i->mapFromScene(scenePos));
}

// A press anywhere outside the colour row (and its button) closes the row; the press itself goes on as usual.
void closePickerOnPressOutside(QObject *o, QEvent *e) {
    const auto t = e->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::TouchBegin && t != QEvent::TabletPress) return;
    if (!o->isWindowType() || !g_buttons || !g_buttons->property("pickerOpen").toBool()) return;
    const auto *pe = static_cast<QPointerEvent *>(e);
    if (pe->points().isEmpty()) return;
    const QPointF pos = pe->points().first().scenePosition();
    auto *picker = g_buttons->findChild<QQuickItem *>(QStringLiteral("rmppFormatPicker"));
    auto *button = g_buttons->findChild<QQuickItem *>(QStringLiteral("rmppFormatColor"));
    if (containsScenePoint(picker, pos) || containsScenePoint(button, pos)) return;
    g_buttons->setProperty("pickerOpen", false);
}

class InputHolder : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject *o, QEvent *e) override {
        closePickerOnPressOutside(o, e);
        if (!g_busy) return false;
        const auto t = e->type();
        if (t != QEvent::KeyPress && t != QEvent::KeyRelease && t != QEvent::InputMethod) return false;
        g_held.append({QPointer<QObject>(o), e->clone()});
        return true;
    }
};

void releaseHeld() {
    g_busy = false;
    const auto held = std::exchange(g_held, {});
    for (const auto &h : held) {
        if (h.first) QCoreApplication::sendEvent(h.first, h.second);
        delete h.second;
    }
}

// Highlight [s, e) with colour, then put the cursor at `cursor` (or leave it at the end of the range if -1).
void highlightRange(QObject *sc, int s, int e, int color, int cursor) {
    if (!g_lineOk || !sc || e <= s || g_busy) return;
    g_busy = true;
    selectRange(sc, s, e);
    QPointer<QObject> scp(sc);
    auto done = std::make_shared<bool>(false);
    auto finish = [scp, color, cursor, done] {
        if (*done) return;
        *done = true;
        if (!scp) { releaseHeld(); return; }
        const QPointF pa = scp->property("textCursorAnchorPosition").toPointF();   // bottom of the first line
        const QPointF pc = scp->property("textCursorPosition").toPointF();         // bottom of the last line
        const double lh = scp->property("textLineHeight").toInt();
        const QRectF col = scp->property("rootDocumentBoundingRect").toRectF().normalized();
        void *none[] = {nullptr};
        invoke(scp, "clearSelectedText()", none);
        const double ya = pa.y() - lh / 2, yc = pc.y() - lh / 2;
        // one stroke per visual line (a stroke that goes down a line highlights whole lines)
        if (qAbs(pc.y() - pa.y()) < lh / 2) {
            highlightSegment(scp, color, {pa.x(), ya}, {pc.x(), yc}, lh);
        } else {
            highlightSegment(scp, color, {pa.x(), ya}, {col.right(), ya}, lh);
            // lines in between, spaced evenly
            const int between = qMax(0, qRound((yc - ya) / (lh * 1.5)) - 1);
            for (int k = 1; k <= between; ++k) {
                const double y = ya + (yc - ya) * k / (between + 1);
                highlightSegment(scp, color, {col.left(), y}, {col.right(), y}, lh);
            }
            highlightSegment(scp, color, {col.left(), yc}, {pc.x(), yc}, lh);
        }
        if (cursor >= 0) selectRange(scp, cursor, cursor);
        QTimer::singleShot(60, qApp, [] { releaseHeld(); });
    };
    // the positions follow the selection asynchronously
    const int sig = sc->metaObject()->indexOfSignal("textSelectionBoundsChanged()");
    struct Relay : QObject {
        std::function<void()> f;
        int qt_metacall(QMetaObject::Call call, int id, void **a) override {
            id = QObject::qt_metacall(call, id, a);
            if (id == 0 && call == QMetaObject::InvokeMetaMethod) { f(); return -1; }
            return id - 1;
        }
    };
    auto *relay = new Relay;
    relay->f = [finish, relay] { QTimer::singleShot(30, qApp, finish); relay->deleteLater(); };
    QMetaObject::connect(sc, sig, relay, relay->metaObject()->methodCount());
    QTimer::singleShot(700, qApp, finish);   // fallback
}

// Typing with a colour on.
struct Pending {
    QPointer<QObject> sc;
    QVariant doc;
    int anchor = -1, lastIdx = -1, lastLen = -1;
    double anchorY = 0;
    qint64 lastChange = 0;
    int color = 0;
} g_p;

QChar charBeforeCursor() {
    QObject *fo = QGuiApplication::focusObject();
    if (!fo) return {};
    QInputMethodQueryEvent q(Qt::ImSurroundingText | Qt::ImCursorPosition);
    QCoreApplication::sendEvent(fo, &q);
    const QString text = q.value(Qt::ImSurroundingText).toString();
    const int pos = q.value(Qt::ImCursorPosition).toInt();
    return pos > 0 && pos <= text.size() ? text.at(pos - 1) : QChar();
}

bool mayBeComposing(QChar c) {   // a Hangul syllable or jamo may still change: never select under it
    const ushort u = c.unicode();
    return (u >= 0xAC00 && u <= 0xD7A3) || (u >= 0x3130 && u <= 0x318F) || (u >= 0x1100 && u <= 0x11FF);
}

void flushPending(int cursor) {
    if (g_p.sc && g_p.color && g_p.anchor >= 0 && g_p.lastIdx > g_p.anchor)
        highlightRange(g_p.sc, g_p.anchor, g_p.lastIdx, g_p.color, cursor);
}

void resetPending(QObject *sc) {
    g_p.sc = sc;
    g_p.doc = sc ? sc->property("textDocumentId") : QVariant();
    g_p.anchor = g_p.lastIdx = sc ? sc->property("textCursorIndex").toInt() : -1;
    g_p.lastLen = sc ? sc->property("rootDocumentLength").toInt() : -1;
    g_p.anchorY = sc ? sc->property("textCursorPosition").toPointF().y() : 0;
    g_p.lastChange = QDateTime::currentMSecsSinceEpoch();
    g_p.color = g_state->value(QStringLiteral("color")).toInt();
}

void trackTyping() {
    if (g_busy) return;
    const int color = g_state->value(QStringLiteral("color")).toInt();
    if (!color && !g_p.color) return;          // nothing to do while no colour is on
    QObject *sc = sceneController();
    const bool typing = sc && g_bar && g_bar->isVisible() && QGuiApplication::inputMethod()->isVisible();
    if (!color || !typing || sc != g_p.sc || sc->property("textDocumentId") != g_p.doc || color != g_p.color) {
        if (g_p.color && g_p.sc) flushPending(g_p.sc->property("textCursorIndex").toInt());
        resetPending(color && typing ? sc : nullptr);
        return;
    }
    if (sc->property("hasTextSelection").toBool()) return;
    const int idx = sc->property("textCursorIndex").toInt();
    const int len = sc->property("rootDocumentLength").toInt();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int dIdx = idx - g_p.lastIdx, dLen = len - g_p.lastLen;
    // the cursor moved without typing: close the stretch where it was (small mismatches: input method composing)
    if (qAbs(dIdx - dLen) > 2 || (dIdx != dLen && !mayBeComposing(charBeforeCursor()))) {
        flushPending(idx);
        resetPending(sc);
        return;
    }
    if (dIdx != 0) {
        g_p.lastChange = now;
        if (idx < g_p.anchor) { g_p.anchor = idx; g_p.anchorY = sc->property("textCursorPosition").toPointF().y(); }
    }
    g_p.lastIdx = idx;
    g_p.lastLen = len;
    if (idx <= g_p.anchor) return;
    const QChar before = charBeforeCursor();
    if (mayBeComposing(before)) return;
    const double lh = sc->property("textLineHeight").toInt();
    const bool idle = now - g_p.lastChange > 1500;
    const bool longRange = sc->property("textCursorPosition").toPointF().y() - g_p.anchorY > lh * 2.5;
    if (idle || longRange) {
        flushPending(idx);
        g_p.anchor = idx;
        g_p.anchorY = sc->property("textCursorPosition").toPointF().y();
    }
}

void command(const QString &cmd) {
    QObject *sc = sceneController();
    if (!sc) return;
    if (cmd.startsWith(QLatin1String("style:"))) {
        int style = cmd.mid(6).toInt();
        void *a[] = {nullptr, &style};
        invoke(sc, "setTextStyle(scene::CharacterStyle::Type)", a);
    } else if (cmd.startsWith(QLatin1String("color:"))) {
        const int color = cmd.mid(6).toInt();
        if (sc->property("hasTextSelection").toBool()) {
            // a selection: highlight it once, typing mode stays as it was
            const int a = sc->property("textCursorAnchorIndex").toInt(), b = sc->property("textCursorIndex").toInt();
            if (color) highlightRange(sc, qMin(a, b), qMax(a, b), color, qMax(a, b));
            return;
        }
        if (g_p.color) flushPending(sc->property("textCursorIndex").toInt());
        g_state->insert(QStringLiteral("color"), color);
        resetPending(color ? sc : nullptr);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Buttons

// B, I and the colour, left of the paragraph styles (right after redo). The bar is black; a style that is on is
// shown inverted. The colour button opens a row of colours above the bar.
const char *kButtonsQml = R"QML(
import QtQuick
import ark.controls as ArkControls

Row {
    id: root
    objectName: "rmppFormatButtons"
    required property Item bar
    required property Item after
    readonly property var sc: bar ? bar.sceneController : null
    readonly property int styles: !sc ? 0 : (sc.hasTextSelection ? sc.textSelectionStyles : sc.textStyles)
    readonly property var colors: [
        { "c": 0, "fill": "transparent" }, { "c": 3, "fill": "#ffe94d" }, { "c": 4, "fill": "#9be76a" },
        { "c": 5, "fill": "#ff9ccd" }, { "c": 15, "fill": "#ffb84d" }, { "c": 14, "fill": "#8fc8ff" },
        { "c": 16, "fill": "#c8c8c8" } ]
    function fillOf(c) { for (const o of colors) if (o.c === c) return o.fill; return "transparent"; }
    property bool pickerOpen: false
    // room between redo and the paragraph styles (set by the add-on); a narrow bar gets smaller buttons
    property real room: 100000
    readonly property bool compact: room < 3 * 80 + 24 + 16
    readonly property int size: compact ? 60 : 80
    x: after ? after.x + after.width + (compact ? 8 : 24) : 300
    y: bar ? Math.round((bar.height - height) / 2) : 0
    height: size
    z: 5
    onVisibleChanged: pickerOpen = false

    component Face: Rectangle {
        property bool on: false
        property bool pressed: false
        anchors.fill: parent; anchors.margins: 4; radius: 8
        color: on ? "white" : "black"
        border.color: "white"; border.width: pressed ? 3 : 0
    }

    component StyleButton: MouseArea {
        id: b
        required property int style
        required property string iconSource
        readonly property bool on: (root.styles & style) !== 0
        width: root.size; height: root.size
        Face { on: b.on; pressed: b.containsPress }
        ArkControls.Icon {
            anchors.centerIn: parent
            source: b.iconSource
            color: b.on ? "black" : "white"
            antialiasing: false
        }
        onClicked: rmppFormat.command = "style:" + style + "#" + Date.now()
    }

    StyleButton { objectName: "rmppFormatBold"; style: 1; iconSource: "qrc:/ark/icons/bold" }
    StyleButton { objectName: "rmppFormatItalic"; style: 2; iconSource: "qrc:/ark/icons/italic" }

    MouseArea {
        id: colorButton
        objectName: "rmppFormatColor"
        width: root.size; height: root.size
        Face { on: root.pickerOpen; pressed: colorButton.containsPress }
        // a marker tip over a colour bar (no colour: an empty outlined bar)
        Text {
            anchors.horizontalCenter: parent.horizontalCenter; y: root.compact ? 6 : 12
            text: "A"; font.pixelSize: root.compact ? 26 : 34; font.bold: true
            color: root.pickerOpen ? "black" : "white"
        }
        Rectangle {   // the colour in use; no colour: white with a red diagonal
            anchors.horizontalCenter: parent.horizontalCenter; y: root.compact ? 39 : 52
            width: root.compact ? 36 : 46; height: root.compact ? 12 : 14; radius: 3
            clip: true
            color: rmppFormat.color === 0 ? "white" : root.fillOf(rmppFormat.color)
            border.color: root.pickerOpen ? "black" : "white"; border.width: 2
            Rectangle {
                visible: rmppFormat.color === 0
                anchors.centerIn: parent; width: 50; height: 3; rotation: -15; color: "#e0201b"
            }
        }
        onClicked: root.pickerOpen = !root.pickerOpen
    }

    Rectangle {
        id: picker
        objectName: "rmppFormatPicker"
        visible: root.pickerOpen
        parent: root
        x: colorButton.x - 8
        y: -height - 6
        width: pickRow.width + 16; height: 96; radius: 12
        color: "black"; border.color: "white"; border.width: 2
        Row {
            id: pickRow
            anchors.centerIn: parent
            spacing: 4
            Repeater {
                model: root.colors
                MouseArea {
                    required property var modelData
                    objectName: "rmppFormatColor" + modelData.c
                    width: 76; height: 76
                    Rectangle {   // ring around the colour in use
                        visible: rmppFormat.color === modelData.c
                        anchors.fill: parent; radius: 38
                        color: "transparent"; border.color: "white"; border.width: 4
                    }
                    Rectangle {
                        anchors.fill: parent; anchors.margins: 9; radius: 29
                        clip: true
                        color: modelData.c === 0 ? "white" : modelData.fill
                        border.color: "#808080"; border.width: 1
                        Rectangle {   // "no colour": a red diagonal
                            visible: modelData.c === 0
                            anchors.centerIn: parent; width: 64; height: 4; rotation: -45; color: "#e0201b"
                        }
                    }
                    onClicked: {
                        rmppFormat.command = "color:" + modelData.c + "#" + Date.now();
                        root.pickerOpen = false;
                    }
                }
            }
        }
    }
}
)QML";

bool isInside(QQuickItem *i, QQuickItem *ancestor) {
    for (; i; i = i->parentItem())
        if (i == ancestor) return true;
    return false;
}

// Free width right of redo: up to the leftmost narrow visible item of the bar that starts after redo (the paragraph
// styles; full-width layers such as the screen mode item are skipped).
void updateRoom(QQuickItem *bar, QQuickItem *redo, QQuickItem *buttons) {
    if (!bar || !redo || !buttons || !bar->isVisible() || bar->width() <= 0) return;
    const qreal start = redo->mapToItem(bar, QPointF(redo->width(), 0)).x();
    qreal limit = bar->width();
    std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
        for (QQuickItem *k : i->childItems()) {
            if (!k->isVisible() || k == buttons || k == redo) continue;
            const qreal left = k->mapToItem(bar, QPointF(0, 0)).x();
            const bool narrow = k->width() > 0 && k->height() > 0 && k->width() < bar->width() / 2;
            if (narrow && left >= start && !isInside(redo, k)) limit = qMin(limit, left);
            else walk(k);   // a wide layer, an item left of redo or one that holds redo: look inside
        }
    };
    walk(bar);
    buttons->setProperty("room", limit - start);
}

void tryInject() {
    for (QWindow *w : QGuiApplication::allWindows()) {
        auto *qw = qobject_cast<QQuickWindow *>(w);
        if (!qw) continue;
        QQuickItem *bar = findItem(qw->contentItem(), [](QQuickItem *i) { return classStarts(i, "FormatMenuVirtualKeyboard"); });
        if (!bar) continue;
        g_bar = bar;
        if (bar->property("_rmppFormat").toBool()) {
            if (g_buttons && g_buttons->parentItem() == bar)
                updateRoom(bar, findItem(bar, [](QQuickItem *i) { return i->objectName() == QLatin1String("redoButton"); }), g_buttons);
            continue;
        }
        QQuickItem *redo = findItem(bar, [](QQuickItem *i) { return i->objectName() == QLatin1String("redoButton"); });
        QQmlEngine *eng = qmlEngine(bar);
        QQmlContext *base = qmlContext(bar);
        if (!eng || !base || !redo) continue;
        bar->setProperty("_rmppFormat", true);
        if (!g_lineOk) g_lineOk = checkLineLayout();
        auto *ctx = new QQmlContext(base, bar);
        ctx->setContextProperty(QStringLiteral("rmppFormat"), g_state);
        QQmlComponent comp(eng);
        comp.setData(QByteArray(kButtonsQml), QUrl(QStringLiteral("qrc:/rmppformat/Buttons.qml")));
        QObject *o = comp.createWithInitialProperties(
            {{QStringLiteral("bar"), QVariant::fromValue(bar)}, {QStringLiteral("after"), QVariant::fromValue(redo)}}, ctx);
        auto *item = qobject_cast<QQuickItem *>(o);
        if (!item) {
            for (const auto &e : comp.errors()) qWarning("[rmpp-format] %s", qPrintable(e.toString()));
            delete o;
            continue;
        }
        item->setParentItem(bar);
        item->setParent(bar);
        g_buttons = item;
        updateRoom(bar, redo, item);
        if (!g_lineOk)
            if (QObject *cb = item->findChild<QObject *>(QStringLiteral("rmppFormatColor"))) cb->setProperty("visible", false);
        qWarning("[rmpp-format] buttons added to the format bar");
    }
}

#ifdef RMPP_FORMAT_DEV
// Development builds only (DEV=1 ./build.sh): when /tmp/rmpp-format-dev/ exists, "load <file.so> [arg]" in its cmd
// file dlopens a probe and calls its rmpp_format_probe(QQuickItem *formatBar, const char *arg). Lets experiments run
// without restarting. Release builds have no loader.
void devPoll() {
    static const QString dir = QStringLiteral("/tmp/rmpp-format-dev");
    // never during start-up (xochitl's QML types are not registered yet): drop a command left from before a restart
    static const qint64 started = QDateTime::currentSecsSinceEpoch();
    QFile f(dir + QStringLiteral("/cmd"));
    if (!f.exists()) return;
    if (QDateTime::currentSecsSinceEpoch() - started < 20 || !g_bar) { f.remove(); return; }
    if (!f.open(QIODevice::ReadOnly)) return;
    const QList<QByteArray> lines = f.readAll().split('\n');
    f.close();
    f.remove();
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (!line.startsWith("load ")) continue;
        const QByteArray rest = line.mid(5);
        const int sp = rest.indexOf(' ');
        const QByteArray path = sp < 0 ? rest : rest.left(sp), arg = sp < 0 ? QByteArray() : rest.mid(sp + 1);
        void *h = dlopen(path.constData(), RTLD_NOW | RTLD_LOCAL);
        if (!h) { qWarning("[rmpp-format] dev: %s", dlerror()); continue; }
        using Probe = void (*)(QQuickItem *, const char *);
        auto fn = reinterpret_cast<Probe>(dlsym(h, "rmpp_format_probe"));
        if (fn) fn(g_bar, arg.constData()); else qWarning("[rmpp-format] dev: no rmpp_format_probe");
    }
}
#endif

void init() {
    auto *app = QCoreApplication::instance();
    g_state = new QQmlPropertyMap(app);
    g_state->insert(QStringLiteral("color"), 0);
    g_state->insert(QStringLiteral("command"), QString());
    QObject::connect(g_state, &QQmlPropertyMap::valueChanged, app, [](const QString &key, const QVariant &v) {
        if (key == QLatin1String("command")) command(v.toString().section('#', 0, 0));
    });
    app->installEventFilter(new InputHolder(app));
    auto *slow = new QTimer(app);
    QObject::connect(slow, &QTimer::timeout, app, [] {
        tryInject();
#ifdef RMPP_FORMAT_DEV
        devPoll();
#endif
    });
    slow->start(1500);
    auto *fast = new QTimer(app);
    QObject::connect(fast, &QTimer::timeout, app, [] { trackTyping(); });
    fast->start(250);
    qWarning("[rmpp-format] loaded");
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(init)
