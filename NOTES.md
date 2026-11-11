# Findings: character formatting while typing (OS 3.29.1, Qt 6.10.3)

How xochitl formats typed text, measured on the tablet and read from the QML in xochitl's resources.

## Bold / Italic

- The text selection menu (`SelectionContextualMenu`) has B / I buttons:
  `onClicked: controller.setTextStyle(TextFormatting.TextStyle.Bold)` (Italic likewise); `selected` comes from
  `TextFormattingUtils.checkTextStyle()`: `hasTextSelection ? textSelectionStyles & style : textStyles & style`.
- C++: `SceneController::setTextStyle(scene::CharacterStyle::Type)`; `scene::CharacterStyle::Type`: None 0, Bold 1,
  Italic 2, Link 4. Properties `textStyles` / `textSelectionStyles` (`QFlags<scene::CharacterStyle::Type>`), signals
  `textStylesChanged()` / `textSelectionStylesChanged()`.
- **Without a selection it toggles the style at the cursor** (xochitl logs "setTextStyle: no selection - toggle
  cursor style"): the next typed characters get it. Verified: called from C++, then typed "BOLD" -> bold. So "apply
  to the next typed text" is native; the add-on only needs a button.
- The property updates asynchronously (read right after the call it is still 0; QML sees 1 a moment later).
- Calling `setTextStyle(1)` from injected QML (`sc.setTextStyle(style)` with an `int`) did nothing (no error logged):
  the int does not convert to `scene::CharacterStyle::Type`. The add-on calls it from C++ (`qt_metacall`).
- Stored as per-character formatting in the document (same as the selection menu's B / I), so it syncs with the
  document like any edit. The add-on adds nothing of its own to the file.

## Colour

- No text colour in the document model: `CharacterStyle` has only Bold / Italic / Link; `textColor` exists only in
  QML UI components.
- Colour on typed text = highlights: the highlighter pen with "snap to text" calls
  `SceneController::highlightWithLine(Line, SceneController::LineSnapMode)` (from `onStrokeCompleted` when
  `stroke.isHighlighter`); the result is a `SceneGlyphRangeItem` (a glyph range, the same kind of item as PDF text
  highlights) that stays attached to the characters.
- `Line` is a Q_GADGET value type (88 bytes, default constructible, no constructors or setters exposed to QML, no
  QDataStream operators). Layout found by probing (`probes/layout*.cpp`): +0 `Line::Tool` (int), +4 `Line::Color`,
  +8 ARGB (uint32), +16 `QList<Point>` (d, ptr, size), +40 double 1.0, +56 cached `boundingRect` (QRectF).
  Point = 14 bytes, packed: float x, y; u16 speed, width (px * 4); u8 direction, pressure (as in the .rm v6 format).
- `Line::Color`: HighlighterYellow 3, HighlighterGreen 4, HighlighterPink 5, HighlighterBlue 14,
  HighlighterOrange 15, HighlighterGray 16 (also ArgbCode 9). Tool Highlighterv2 = 18.
- A synthetic Line (tool 18, colour, 12 points along the text line, width = line height) passed to
  `highlightWithLine(line, SnapEnabled)` creates a real typed-text highlight. Verified on the tablet (`probes/hl.cpp`).
- Positions: `selectTextRange(start, end)`, then `textCursorAnchorPosition` (start) and `textCursorPosition` (end)
  are the bottom of the first / last line in scene coordinates (scene x is centred: x = screen x - 810 at default
  zoom); `textLineHeight`; `rootDocumentBoundingRect` = text column. These update asynchronously (0 ms later still old;
  wait for `textSelectionBoundsChanged()`). `clearSelectedText()` clears the selection (does not delete);
  `selectTextRange(i, i)` puts the cursor back.
- Snapping behaviour (same as the pen): one stroke that goes down to another line highlights both whole lines, so
  the add-on draws one stroke per visual line. A stroke that covers part of a word highlights the whole word
  ("gam" -> "gamma"); a long run without spaces counts as one word.
- Each `highlightWithLine` is one undo step. Overlapping highlights look darker, like overlapping pen strokes.
- Sync: highlights are scene items of the page, stored with the page like pen highlights, so they sync with the
  document. Not checked: how the reMarkable desktop / mobile apps draw them on typed text, and how they behave when
  the text is edited later (they are glyph ranges, so they should follow the characters).

## Format bar (FormatMenuVirtualKeyboard)

- A black `Rectangle` (height 82) with `sceneController`, tab, undo (`#undoButton`), redo (`#redoButton`), the
  paragraph styles centred in `formatArea`, close button; an `Epaper.ScreenModeItem` (`#vkb-format-menu`) covers it
  (no input effect). Free space left of the styles, right after redo: the add-on puts B, I, colour there (the rmpp-lang
  language indicator sits on the right, 112 px from the edge).

## Gotchas

- A probe that touches `QMetaType::fromName("Line")` before xochitl's QML types are registered (right after a
  restart) crashed xochitl (null meta object). The dev loader now ignores commands for 20 s after start and until the
  format bar exists; `deploy.sh --probe` refuses when xochitl is younger than 30 s.
- `QQuickWindow::grabWindow` screenshots are grayscale; highlight colours have to be checked on the device.

## Verified on the tablet (2026-11-11, notebook "rmpp-format test")

- B / I by tapping: "plain **bold** ***both*** *italic* plain" typed with the toggles.
- Colour while typing: yellow, a pause -> highlighted; changing to green / turning off closes the stretch at that
  point; letters typed fast while a stretch was being highlighted all arrived in order. Korean (rmpp-lang, keys
  composed into syllables): nothing is selected while the last character is Hangul; after a space and a pause the
  Korean words were highlighted (pink). Highlights stayed after a xochitl restart (saved in the page).
- Not tried yet: choosing a colour with text selected; B / I with a selection from the bar; ranges over 2+ lines;
  how the desktop / mobile apps show the highlights.
