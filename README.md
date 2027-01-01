# Motif on Qt

Compile old Motif and Athena (Xaw) programs, unmodified, against Qt 6. No X
server, no libXm, libXaw or libXt are needed at run time: the Xt/Motif C API,
and the part of Xlib these programs use, are implemented on Qt. The Athena
widgets, Xmu and the Xpm API come along, so programs that mix Motif with
Athena widgets (DDD) or use Athena alone build too. In the future, the Athena
widgets might be more deeply integrated in the thin shim over Qt infrastructure,
similar to how Motif is implemented. The genuine XForms 1.2.4 library
runs on it the same way (`-lforms`), and so does Sun's XView 3.2, the OPEN
LOOK toolkit (`-lxview -lolgx`). Programs run on any Qt
platform: Wayland, X11, Windows or macOS, or headless with `offscreen`.

| Motif 2.3.8 on X11 | the same source on Qt 6 |
| --- | --- |
| ![](docs/screenshots/tooltips-motif.png) | ![](docs/screenshots/tooltips-qt.png) |
| ![](docs/screenshots/setdate-motif.png) | ![](docs/screenshots/setdate-qt.png) |
| ![](docs/screenshots/autopopups-motif.png) | ![](docs/screenshots/autopopups-qt.png) |

The programs are Motif's own demos (`demos/programs` in the Motif 2.3.8
sources), copied into `examples/` without changes.

## A real application: xpdf

xpdf 3.04, the last Motif version of the PDF viewer (as Debian maintains it,
rendering through poppler), builds from its unmodified sources with its own
`./configure && make` (see `tools/build-xpdf.sh`) and runs on Qt, here on an
X11 display:

| xpdf with real Motif 2.3.8 | the same source on Motif on Qt |
| --- | --- |
| ![](docs/screenshots/xpdf-motif.png) | ![](docs/screenshots/xpdf-qt.png) |

Page navigation (toolbar, keys, page number entry), zoom, text search, the
right-click menu with its accelerators, the Open dialog (a
FileSelectionBox) and the About and Find dialogs work:

| Open | Find | menu |
| --- | --- | --- |
| ![](docs/screenshots/xpdf-open-qt.png) | ![](docs/screenshots/xpdf-find-qt.png) | ![](docs/screenshots/xpdf-menu-qt.png) |

The outline pane is `XPDFTree`, a widget class xpdf defines itself (a
subclass of XmManager with its own layout, drawing, constraints and
actions). It runs as written:

![](docs/screenshots/xpdf-outline-qt.png)

## NEdit

NEdit 5.7, the programmer's editor, built from the release tarball with its
own makefiles (`make linux` with the include and library paths of Motif on
Qt). Its text widget draws with Xlib (syntax highlighting in several fonts,
placed by column); the document tabs are Microline's XmLFolder with Xlt's
BubbleButton tabs, which subclasses XmPushButton:

![](docs/screenshots/nedit-qt.png)

![](docs/screenshots/nedit-open-qt.png)

## DDD

DDD 3.4.1, the graphical debugger front end, built with its own
`./configure && make`. It mixes Motif with Athena widgets: the data display
is a graph editor inside an Athena Porthole with a Panner. A session with a
breakpoint, the execution arrow and a data display:

![](docs/screenshots/ddd-qt.png)

DDD with real Motif and libXaw on X11, for comparison:

![](docs/screenshots/ddd-motif.png)

DDD registers its own resource converters (`@bf` font changes in its
strings, its pixmap search path) and tests classes with the `XmIsXxx`
macros of `XmP.h`; both work as with libXt and libXm.

## Grace

Grace 5.1.25 (xmgrace), the 2D plotting tool, built with its own
`./configure && make` and its bundled Xbae matrix widget and T1lib. Xbae
is a program-defined subclass of XmManager that draws its cells with Xlib
and the Manager's shadow GCs; Grace's own Tab widget (the notebook in its
dialogs) manages its pages by setting `core.managed` in their records; its
text is T1lib glyphs put through bitmap clip masks. A plot, with real Motif
on X11 for comparison:

| Motif 2.3.8 on X11 | the same source on Qt 6 |
| --- | --- |
| ![](docs/screenshots/grace-motif.png) | ![](docs/screenshots/grace-qt.png) |

The axis dialog on its Special page (user ticks in an Xbae matrix) and the
font tool (a matrix of glyphs):

![](docs/screenshots/grace-dialogs-qt.png)

## Athena widgets

The Athena widgets are libXaw 1.0.16's own sources, unmodified, running on
our Xt and drawing through our Xlib. Programs link them with `-lXaw7` (or
`-lXaw`, pkg-config `xaw7`), as with real X.

Label, Command, Toggle, MenuButton, Repeater, Scrollbar and the SimpleMenu
popup keep all of libXaw's behaviour (translations, actions, callbacks,
sizes, radio groups) but are painted with the Qt style, so they follow the
desktop theme (right; left the same program as libXaw itself draws it;
the menu of "Options" is open, "Green" is set):

![](docs/screenshots/athena-faces.png)

A SimpleMenu of plain entries (SmeBSB, SmeLine), popped up by a
MenuButton or Xt's MenuPopup action, runs as a real Qt menu: entry labels,
left bitmaps (check marks) as icons, greyed insensitive entries, lines as
separators, the menu label as a title and `menuName` submenus as Qt
submenus. The popup callbacks run first, so check marks set there show;
the chosen entry's notify method (its callbacks) and the popdown callbacks
run afterwards, as in libXaw. Menus with entries of other classes keep the
face above.

A program's own subclass that draws itself keeps its drawing. Tooltips
(`XtNtip`) are Qt tooltips.

Text and AsciiText are Qt plain text edits, in the Text widget's own X
font: Qt's editing, selection, clipboard, undo and input methods. Xaw
keeps its source, insertion point and selection, which the program reads
and sets as before: typing goes back by `XawTextReplace` (read-only texts
refuse it, the source's callbacks run), and the program's own changes
show. Keys the widget's translations bind to anything but plain editing
(a program's `<Key>Return: doit()`, Athena's Ctrl and Meta bindings such
as Ctrl+A for the start of the line) still run in Xt. Scroll bars appear
where the program asked for them.

List is a Qt list view with its items on Xaw's own grid (the same columns,
column-major with `verticalList`, Xaw's cell size and the list's X font),
so it keeps the size Xaw computes and a Viewport scrolls it as before.
Xaw keeps the items and the highlighted one: a click on a row runs the
widget's translations at that item (`Set()`, `Notify()`, a program's own
actions), and `XawListChange` and `XawListHighlight` show.

## XForms

The genuine XForms 1.2.4 library is built in, unmodified (`src/xforms/`),
and draws through our Xlib. Here is xcolmix (Debian's package source, built
unmodified with `-lforms`): real XForms 1.2.3 on X11, and the same source on
Qt.

| XForms on X11 | the same source on Qt 6 |
| --- | --- |
| ![](docs/screenshots/xcolmix-xforms.png) | ![](docs/screenshots/xcolmix-qt.png) |

Its objects are drawn with Qt's style and palette: buttons, check and
radio buttons, text fields, choices and selects (Qt combo boxes),
sliders, scroll bars, progress and fill sliders, counters and tab folder
tabs; a colour the program gives an object stays its colour.

Its popups (the classic `fl_dopup` ones of menus and choices, and the
newer `fl_popup_do` ones of nmenus and selects) are Qt menus, its tooltips
Qt tooltips, and its goodies Qt dialogs: alerts, questions, choices,
messages and input boxes are Qt message and input boxes, the file
selector is Qt's file dialog and the colour chooser Qt's colour dialog.
XForms' meaning is kept (titles, lines, check and radio items, sub-popups,
callbacks, default buttons, `fl_get_filename`). These are replacement
files in `src/xforms_qt/`, which leave out XForms' own drawing, popup
windows, tooltips and dialogs where Qt's take their place (the file
selector keeps its own when a program attaches it to a form or adds
buttons of its own, the choice box when it has more than three
choices); the genuine sources stay as they are.
Its input fields are Qt line edits and text edits, and its browsers Qt
list views: XForms keeps the lines, their selection and the top line;
the list shows the lines as XForms formats them (bold, italic, fixed,
sizes, colours, centred, underlined, separators, lines that cannot be
selected greyed) with Qt's scroll bars, and a click selects by XForms'
own rules for hold, select, multi and deselectable browsers, with its
callbacks, double-click callback and scroll callbacks.

Its push buttons, check, round and light buttons, sliders, fill sliders and
progress bars are Qt's too: a light button is a check box, or a radio
button if it is one of a group. Choices and selects are Qt combo boxes with
Qt's list (a menu if their items have check marks or sub-menus), counters
Qt arrow buttons around a Qt field, scroll bars and browser-style sliders Qt
scroll bars, and a tab folder's tabs Qt tabs. XForms still decides what a
click or a drag does, so touch, in/out, menu and return buttons, shortcuts
and callbacks work as before. Buttons with most kinds of symbol for a label,
or with another object on top of them, are painted in Qt's style instead.

XForms' form designer, fdesign, comes along (installed in motif-on-qt's
libdir, and on PATH under `motif-on-qt-env`): builds that run
`fdesign -convert x.fd` to generate their form code, such as mancala's,
work unchanged, with no display needed. The X core font names map to the
fonts made to the same metrics (Nimbus or Liberation for Times, Helvetica
and Courier) when they are installed; X's bitmap fonts still have a little
more line spacing.

## XView

Sun's XView 3.2p1.4 (as kept up by Vincent Cojot's fork), the OPEN LOOK
toolkit, is built from its own sources (`src/xview/`) and draws through our
Xlib: `libxview`, `libolgx` and the pixrect headers, linked with
`-lxview -lolgx`. The OPEN LOOK glyph and cursor fonts, which are pictures
rather than text, are read from XView's BDF files and drawn as the X server
drew them. Its other controls are drawn with Qt's style:
scroll bars (whose elevator keeps OPEN LOOK's three parts, so they work as
before), in Qt's window colour, and text field scroll buttons,
drop targets and resize corners as Qt's. These replacements of `libolgx` drawing functions are
whole-file copies in `src/xview_qt/`; no OPEN LOOK drawing is left.
Panel buttons and choices are Qt widgets: `PANEL_BUTTON` and the
abbreviated menu button are push buttons, `PANEL_CHOICE` and `PANEL_TOGGLE`
push buttons that stay down, or radio buttons and check boxes with
`PANEL_MARKED` feedback (`PANEL_CHECK_BOX`), choice stacks combo boxes. Qt
shows the press; XView still gets every mouse event and decides what it
does, so previews, dragging across choices, menus, default entries and
notify procs are its own. A combo box opens its own list on the left button
and XView's menu on the right. In XView's full keyboard mode Qt's focus
frame replaces the OPEN LOOK location cursor.
Sliders (`PANEL_SLIDER`) are Qt sliders with Qt's tick marks, their end
boxes push buttons, and a numeric field's up and down arrows Qt tool
buttons. XView tracks the mouse here too: a click beside the handle moves
it by one, held arrows repeat, and limits grey them. Gauges (`PANEL_GAUGE`)
are Qt progress bars, their tick marks still drawn by XView. A split panel has all
these, its text items and its scrolling lists in each of its views, which
stay in step.
Its text items (`PANEL_TEXT`, `PANEL_NUMERIC_TEXT`) are Qt line edits:
XView keeps the value, keyboard focus and notify procs (Return and Tab
still go to it), and a `PANEL_ALL` notify proc can still refuse a character.
Scrolling lists (`PANEL_LIST`) are Qt list views with Qt's scroll bar,
showing each row's text and glyph, inactive rows greyed: XView keeps the
rows and the selection, and a click is replayed to the list at that row,
so exclusive and non-exclusive lists, double-clicks, the notify proc and
the list's menu are XView's own. A row edited in place gets a Qt line edit
over it.
Menus (`menu_show`: menu buttons, the window and text pane menus,
pullrights) are real Qt menus: titles, items with their images, greyed
inactive items, the default item in bold (and under the pointer for a
pop-up menu), choice and toggle menus as radio and check items, blank
items as separators, pullrights as submenus; generate procedures are
called as XView calls them. The chosen item goes back through XView's own
`menu_done`, so notify procs, pullright results, choice and toggle
settings and the done proc work as before. Pushpins (pinned menus) are
left out.
Text subwindows (`TEXTSW`, `textedit`'s main window, with one view) are
Qt plain text edits with Qt's scroll bar: the textsw keeps the text, so
typing goes in through `textsw_replace` (its undo, edit count and
read-only checks apply, and XView's "read only" notice still appears),
and what the program changes (`textsw_replace`, a loaded file, the
insertion point, the selection) shows in Qt. The editor takes the keyboard
focus when XView gives it to the view; XView's menu and keys Qt does not
use still reach the textsw.
Notices are Qt message boxes: the notice's lines and buttons, the
default button on Return, `NOTICE_STATUS` set and the event proc called
as XView does. Those that wait for an answer (`notice_prompt`,
screen-locking and `NOTICE_BLOCK_THREAD` notices) return the button's
value; those that do not block leave the program running, report the
button later and can be taken down by the program (XV_SHOW FALSE,
xv_destroy). XView's own notice windows and their drawing are gone.
Its file chooser (`FILE_CHOOSER`, which `textedit`'s Open, Save and
Include use) is Qt's file dialog: XView's own checks (read and write
permission, overwrite confirmation) and the program's notify proc still
run, a notify proc refusing the file shows the dialog again, and
`FILE_CHOOSER_DIRECTORY` follows the chosen folder.
XView's `pin_menu` example's menu, with its pushpin:
![](docs/screenshots/xview-menu-qt.png)
Here are XView's own `choices` example and its `textedit` client: real
XView on X11, and the same sources on Qt.

| XView on X11 | on Qt 6 |
| --- | --- |
| ![](docs/screenshots/xview-choices-real.png) | ![](docs/screenshots/xview-choices-qt.png) |
| ![](docs/screenshots/xview-textedit-real.png) | ![](docs/screenshots/xview-textedit-qt.png) |

Its clients `clock`, `textedit`, `cmdtool` (with a real shell in its
terminal) and `props`, and the 95 programs of its `contrib/examples`, build
and run unmodified. Text is drawn in Qt fonts, so Lucida's bitmap fonts are
replaced by slightly larger outline fonts. XView needs Sun RPC's headers
(libtirpc). Two small changes are made to its sources, both in
`src/xview/patches/`: a 64-bit stack overwrite, and building with musl.

## Input methods

Program widgets (drawing areas, Athena widgets, a program's own text
widget) take part in Qt's input method: dead keys, compose, ibus, fcitx.
Committed text reaches the program as key presses, one per character, so
`XLookupString`, `XmbLookupString`/`Xutf8LookupString`/`XwcLookupString`
and translation tables see it, with or without an input context.
`XOpenIM`/`XCreateIC` and Motif's `XmIm` functions work and offer the over
the spot style: the candidate window opens at the spot the program gives
(`XNSpotLocation`, `XmNspotLocation`), and the pre-edit text shows in a
small popup there, as an X input method server draws it. Athena's
international text widget, for example, with text committed by an input
method:

![](docs/screenshots/athena-im-qt.png)

## How it works

* **The genuine headers.** `include/` holds the real public X11, Xt and
  Motif 2.3 headers (MIT and LGPL). Programs compile against exactly the API
  they were written for, and the implementation is type-checked against the
  same prototypes.
* **Widgets are Qt objects.** Each Motif widget owns a Qt widget (or a
  `QAction` when it lives in a menu): XmPushButton is a QPushButton, XmText
  a QPlainTextEdit or QLineEdit, a pulldown menu a QMenu. XmForm attachments,
  RowColumn packing and BulletinBoard positions are QLayouts that apply
  Motif's own geometry rules.
* **Resources behave like Motif's.** Every resource's type, size and
  default comes from Motif's own `XtResource` tables, extracted by
  `tools/gen_from_motif.py` into `src/generated/`. `XtGetValues` therefore
  writes the right number of bytes. App-defaults files, fallback resources,
  `~/.Xdefaults`, `-xrm` and the standard command-line options go through an
  Xrm database with the X precedence rules.
* **Xlib draws into images.** A widget's window is an id backed by a QImage.
  GCs, `XDrawLine`/`XFillArc`/`XCopyArea`, XOR drawing, pixmaps, bitmaps,
  XImages and fonts (XLFD names) map onto QPainter. Showing, resizing and
  `XClearArea` deliver Expose events, as an X server would.
* **Real Xt records.** Every widget is backed by a genuine Xt instance
  record (`CorePart`, `CompositePart`, the Manager and Primitive parts) and
  every class by a genuine class record (`xmManagerClassRec` ...), kept in
  step with the Qt side. Programs may read `w->core.width`, and may define
  their own widget classes: those are driven through their class methods
  (initialize, expose, resize, set_values, geometry_manager, change_managed,
  constraint methods, actions and translations) the way libXt drives them.
* **Athena, Xmu and Xpm.** The genuine libXaw and libXmu sources (MIT) are
  built into the library and run on our Xt like a program's own widget
  classes; the Xpm API is our own reader of the XPM format.
* **Events and the main loop.** `XtAppMainLoop` runs the Qt event loop.
  Qt input becomes XEvents for event handlers, translation tables and
  actions. Timeouts, work procs and input sources map onto QTimer and
  QSocketNotifier. Programs with their own `XtAppNextEvent` loop work too.

## Building

Requires CMake and Qt 6 (Widgets).

```bash
cmake -B build
```

```bash
cmake --build build
```

```bash
ctest --test-dir build
```

Motif on Qt is a static library: it is needed when a program is built, not
when it runs (the program depends on Qt only). `build/lib` contains
`libmotif-on-qt.a` and the link names `libXm.so`, `libXt.so`, `libX11.so`
(and `Xext`, `Xmu`, `Xpm` ...), which are small linker scripts that pull in
the archive and Qt, plus pkg-config files (`x11`, `xt`, `motif` ...). An
existing Motif program builds with its usual flags plus the header and
library paths; `motif-on-qt-env` sets them for a whole build:

```bash
build/motif-on-qt-env ./configure
```

```bash
build/motif-on-qt-env make
```

See [docs/user-guide.md](docs/user-guide.md) for building programs and
[docs/packaging.md](docs/packaging.md) for the installation layout and
distribution packages.

## Environment variables

* `MOTIFQT_DESKTOP_FONT=1` makes `XtDefaultFont` (the font of Athena and
  plain Xt programs that set none) the desktop's font instead of X's
  `fixed`. Xt's default colours (`XtDefaultBackground`,
  `XtDefaultForeground`) always follow the desktop's palette.
* `QT_QPA_PLATFORM=offscreen` runs without a display, which is useful for tests.
* `MOTIFQT_AUTOQUIT=<ms>` exits the program after that many milliseconds.
* `MOTIFQT_SCREENSHOT=<file.png>` saves the top-level windows just before
  the autoquit exit.
* `MOTIFQT_DUMP=1` prints the Qt widget tree, with Motif names and classes,
  at the autoquit exit.
* `MOTIFQT_SCRIPT="wait 500; key n; click quit"` drives a program
  headlessly. The steps are `wait <ms>`, `key [<widget>] <keys>`,
  `click <widget> [button]`, `type <widget> <text>`, `preedit` and
  `commit <widget> <text>` (input method text), `shot <file.png>`,
  `dump` and `quit`, where `<widget>` is a Motif widget name.

## HiDPI

On a screen with a device pixel ratio above 1 (or with `QT_SCALE_FACTOR`),
windows keep their backing images at the screen's resolution: what programs
draw with Xlib - text, lines, NEdit's editor, DDD's data displays - is
sharp, while programs still work in X pixels. Pixmaps stay 1:1 (programs
read and write their pixels) and are scaled when drawn. DDD's data display
at scale 2, before (left) and after:

![](docs/screenshots/hidpi-ddd.png)

## Running on X11

On an X11 desktop Qt itself (its xcb platform, and libGL) uses the system's
libX11. Linked statically with hidden symbols, a Motif program's X calls
are resolved inside the program and never meet that library. (The optional
shared build, `-DMQ_BUILD_SHARED=ON`, forwards Xlib calls for displays that
are not its own to the system libX11 instead.)

## What is implemented

* **Xt:** widget creation, management and destruction; popups; callbacks;
  `XtSetValues`/`XtGetValues` including the varargs forms and
  `XtVaTypedArg`; resource conversion from strings; application and
  subresources; the Xrm database; event handlers; translations and actions;
  accelerators in menus; timeouts, work procs and inputs; WM protocols.
* **Motif widgets:**
  * Primitives: Label, PushButton, ToggleButton, CascadeButton,
    ArrowButton, Separator, DrawnButton, and their gadgets.
  * Managers: BulletinBoard, Form, RowColumn (work area, radio box, menu
    bar, pulldown, popup and option menus, simple menus), Frame,
    DrawingArea, ScrolledWindow, MainWindow, PanedWindow.
  * Text and values: Text, TextField (with modify-verify callbacks), List,
    Scale, ScrollBar, ComboBox, SpinBox, SimpleSpinBox.
  * Dialogs: MessageBox, SelectionBox, FileSelectionBox, Command, and all
    the `XmCreate*Dialog` functions.
* **Motif utilities:** XmString (components, contexts, parse tables), font
  lists and render tables, tab lists, pixmaps and the image cache,
  `XmGetColors`, traversal, the clipboard, unit conversion, tool tips.
* **Xlib:** display and screen queries, windows, atoms and properties,
  colours (X colour names, `rgb:` and `#` specs), GCs and all drawing calls,
  pixmaps, bitmaps, XImages in every format and depth, fonts and font sets,
  cursors, keysyms (any character, Unicode keysyms included),
  `XLookupString` and the Xmb/Xutf8/Xwc lookups, input methods (XIM/XIC),
  cut buffer 0, and shaped windows. Text
  in the locale's encoding: bytes that are not valid UTF-8 are read as
  Latin-1, as old programs write them.
* **Athena (Xaw 1.0.16, all widgets), Xmu 1.1.3, Xpm** (pixmaps, XImages,
  XpmImage, files, buffers, colour symbols).

## Not supported

* **Most fields of Motif's instance records.** Programs may subclass any
  Motif class (Motif's own private headers are installed and every widget
  has its real record size), but only Core, the Primitive/Manager colours
  and the Label part (string, type, font, alignment, pixmaps, margins) are
  kept current; the other parts (`XmTextPart` ...) read as zero.
  `TextFP.h`, `DataFP.h` and `PrintSP.h` only provide the public API.
* **UIL/Mrm.**
* **Drag and drop, Container, Notebook, IconGadget and the Motif 2.2+
  extension widgets (Column, DataField, Tree, TabStack, ...).**
* **Colormap tricks** that need a PseudoColor visual: the visual is always
  24-bit TrueColor.

## Licence

LGPL 2.1 or later (`LICENSE.LGPL`), like Motif. The vendored Motif headers
and the example programs are from Motif 2.3.8 (LGPL 2.1); the X11 and Xt
headers, and the libXaw (`src/xaw/`), libXmu (`src/xmu/`) and libXpm
(`X11/xpm.h`) code, are under the MIT licence (their COPYING files are next
to them). XForms (`src/xforms/`) is under the LGPL 2.1. XView (`src/xview/`) is
under Sun's permissive licence in `src/xview/LEGAL_NOTICE`.

This repository used to hold the Qt Solutions "Qt/Motif extension", which
let Qt and real Motif share one X11 application. That code needed Motif and
an X server and was removed in favour of this approach; it is in the git
history.
