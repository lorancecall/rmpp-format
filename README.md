# rmpp-format

Word-processor style character formatting while typing on the reMarkable Paper Pro: **Bold**, *Italic* and a
highlight colour on the format bar above the on-screen keyboard (next to undo / redo). Turn Bold on, type, turn it off: the text you
typed in between is bold, like in a word processor. With text selected, the buttons format the selection. The font
itself stays the device's font.

Status: **prototype** (branch `feature/format-bar`). Tested on OS 3.29.1 (Qt 6.10.3). Needs developer mode and
[rmpp-preload](https://github.com/lorancecall/rmpp-packages).

## How it works

`librmpp-format.so` is loaded into xochitl by rmpp-preload (`/usr/lib/rmpp-preload.d/50-rmpp-format.so`). It finds
xochitl's keyboard format bar (QML `FormatMenuVirtualKeyboard`) and adds two buttons (QML, no moc) right of redo.
They call xochitl's own `SceneController.setTextStyle(TextFormatting.TextStyle.Bold | Italic)`, the same call as the
B / I buttons in the text selection menu:

- with a selection: toggles the style on the selected characters;
- without a selection: toggles the style at the cursor (xochitl logs "no selection - toggle cursor style"), so the
  next typed characters get it.

A button shows inverted (white) while its style is on, from `SceneController.textStyles` (cursor) or
`textSelectionStyles` (selection).

Bold and italic are xochitl's own per-character styles (`scene::CharacterStyle`: Bold = 1, Italic = 2) and are saved in
the document like formatting made with the selection menu, so they sync like any other edit.

There is no text colour in xochitl's document model; colour on typed text exists only as highlights. The colour
button opens a row of highlighter colours (none, yellow, green, pink, orange, blue, gray). With a colour on, a stretch
of typing is highlighted when it ends (a pause, the cursor moved elsewhere, the colour changed, the keyboard closed):
the add-on selects the stretch for a moment to measure it (keys typed meanwhile are held and sent afterwards) and
calls xochitl's `SceneController::highlightWithLine()` with a highlighter stroke across it, one per line, the call the
highlighter pen makes. With text selected, choosing a colour highlights the selection. Highlights snap to whole words
like the pen's. The stroke is built in memory (xochitl's `Line` layout, checked at start-up; if it does not match, the
colour button stays hidden). Details: [NOTES.md](NOTES.md).

## Build and try

```sh
./build.sh                    # -> build/librmpp-format.so (Arm GNU aarch64 toolchain + Qt 6.10, SDK=../sdk)
sh deploy.sh rmpp             # install over ssh and restart xochitl
sh deploy.sh rmpp --remove    # take it out again
```

Development: `./build.sh probes/NAME.cpp` builds a probe, `sh deploy.sh rmpp --probe build/NAME.so [ARG]` runs it
inside the running xochitl (no restart; only while `/tmp/rmpp-format-dev/` exists on the tablet).

## License

GPL-3.0-only. See [LICENSE](LICENSE).
