# Testing

## Unit of truth: real Motif

The reference for behaviour and looks is the same program built against the
real libXm 2.3.8 (Debian/Ubuntu `libmotif-dev`) and run under Xvfb. Compare
screenshots side by side; our layout should match Motif's structure (the
Qt style differs, by design).

```bash
gcc -Iexamples -o prog-real examples/prog.c -lXm -lXt -lX11
```

```bash
Xvfb :45 -screen 0 1024x768x24 &
```

```bash
DISPLAY=:45 ./prog-real & sleep 3; DISPLAY=:45 import -window root real.png; convert real.png -trim +repage real.png
```

Restart Xvfb between captures (without a window manager, old windows'
pixels stay on the root window).

## Headless runs of our build

- `QT_QPA_PLATFORM=offscreen` no display needed
- `MOTIFQT_AUTOQUIT=<ms>` exit after a delay; `MOTIFQT_SCREENSHOT=<png>`
  saves the windows first (`-1.png`, `-2.png` for further windows, menus last)
- `MOTIFQT_DUMP=1` prints the Qt widget tree with Motif names and classes
- `MOTIFQT_SCRIPT="wait 1500; click find; type text hello; key text Return;
  shot out.png; quit"` - steps: `wait <ms>`, `key [<widget>] <keys>`
  (QKeySequence syntax), `click <widget> [button] [x y]` (`click screen
  <button> x y` clicks whatever window is there, for toolkits that draw
  their own widgets), `click <list> row <n> [double] [ctrl] [shift] [arrow]`
  (row n, from 0, of a Qt list or tree view - the toolkits' list boxes
  and trees of `include/mq_widgets.h`; a tree's rows count as shown,
  `arrow` clicks the row's open / close arrow; on a combo box it picks entry n), `popup [<item/path>]` (chooses in the open Qt popup
  menu of `include/mq_menus.h`, FOX's and FLTK's; no path closes it),
  `pointer x y` (moves the pointer to x y on the screen: over the open
  menu, onto a menu bar's other title, or onto a window, which the window
  it was over is told it left - for tooltips),
  `drag <widget> x1 y1 x2 y2`, `menu File/Open...` (a menu bar item by its
  labels), `type <widget> <text>`, `preedit <widget> <text>`
  and `commit <widget> <text>` (input method events), `dialog [<answer>]`
  (answers the open Qt dialog of `include/mq_dialogs.h`, FOX's and FLTK's:
  a file dialog takes a name, an absolute path or `"a" "b"` for several; a
  message box a button's text; an input dialog the text; a colour dialog
  `#rrggbb`; a font dialog `Family,points[,bold][,italic]`; no answer
  cancels, or escapes a message box; `file` is the same step), `shot <png>`, `dump`, `quit`. Widgets are found by Motif name, optionally as a path (`a.b`),
  or else by the text they show (a button's or label's text, a window's
  title): XView and XForms objects have labels, not names.

ctest runs the examples and `tests/` headless (`ctest --test-dir build`).

## Grace

Configure with `--with-bundled-xbae --with-bundled-t1lib --disable-pdfdrv
--disable-netcdf --without-fftw --disable-xmhtml` and
`--x-includes/--x-libraries` pointing at Motif on Qt, under
`motif-on-qt-env`. Run from the build tree with `GRACE_HOME=$PWD`; a data
file on the command line is plotted, and the dialogs open with `menu`:

```bash
MOTIFQT_SCRIPT="wait 2000; menu Plot/Axis properties...; click tab 1 310 14; shot axis.png; quit" ./src/xmgrace data.dat
```

(the click selects the Special tab, drawn by Grace's own Tab widget). The
reference is Ubuntu's `grace` package under Xvfb.

## Memory

Run changed areas under valgrind; layout code that writes Xt records is the
usual suspect (an Object or RectObj record is shorter than a Core record).

```bash
QT_QPA_PLATFORM=offscreen MOTIFQT_AUTOQUIT=800 valgrind -q ./build/examples/autopopups
```

## X11 platform

Run with `QT_QPA_PLATFORM=xcb` on Xvfb too: Qt's own Xlib use must not
meet ours. `xclip -o -selection primary` checks selections.

## xpdf (real application)

```bash
apt-get source xpdf
```

```bash
tools/build-xpdf.sh xpdf-3.04+git20240202 build
```

`tests/mkpdf-outline.py` writes a 3-page PDF with a nested outline and a
link. Things worth scripting: toolbar and key navigation, page number entry,
zoom (`z`, `w`), Find dialog, right-click menu, Open dialog, outline
expand/collapse and selection, link click, drag selection, printing to a file.
