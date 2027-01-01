# Architecture

## Headers

`include/` holds the genuine public headers: X11 and Xt from the X.Org
releases (MIT) and Motif 2.3.8 (LGPL), including the Motif 2.3 extension
widgets. Programs compile against exactly the API they were written for and
the implementation is type-checked against the same prototypes.

Private headers:

- Real: `X11/IntrinsicP.h`, `CoreP.h`, `CompositeP.h`, `ConstrainP.h`,
  `ObjectP.h`, `RectObjP.h`, `ShellP.h`, `VendorP.h`, and Motif's `XmP.h`,
  `ManagerP.h`, `PrimitiveP.h`, `GadgetP.h`, `BaseClassP.h`, `ColorP.h`.
  The instance and class records they describe exist (see below).
- Shims, for the other widgets' `*P.h`: they include the public header and
  `XmP.h`, so programs that only include them compile. Those widgets'
  instance parts (`XmPushButtonPart` ...) are not populated.

`private.h` includes these and then undefines the Xt convenience macros
(`XtWindow`, `XtIsRealized` ...) that this library implements as functions,
as libXt does.

## Widgets and classes

```
  block = [ MqRec (our C++ data) | Xt instance record: CorePart, CompositePart, ... ]
                                   ^ Widget
```

`R(w)` reaches the `MqRec`: the class hooks (`MqClass`), the Qt object
(QWidget, or QAction for menu entries), resources as set, callbacks,
children, event handlers, translations. The Xt record is what programs see;
`mq_sync_core` and `mq_sync_children` keep `core.*`, `composite.children`,
and the Manager/Primitive colour fields current (geometry comes from Qt on
resize/move events; before layout, `core.width/height` hold the preferred
size, as after an Xt widget's initialize).

Each class has a genuine Xt class record (`widgetClassRec`,
`xmManagerClassRec`, or a generic `MqXtClassRec`) registered with its
`MqClass` (`MQ_DEFINE_CLASS[_XT]`). `MqClass` holds the hooks: `create`
(build the Qt object), `apply` (react to a resource), `fetch` (dynamic
values for XtGetValues), `place`/`unplace` (managed children), `relayout`,
`initialize` (internal children), `set_other`/`get_other` (forward
resources to internal children, e.g. XmDropDown).

## Program-defined classes (xt_foreign.cpp)

A class record not registered by us belongs to the program. `mq_foreign_class`
builds an `MqClass` from its nearest known superclass, runs class and
class-part initialization (resolving `XtInherit*` from the superclass
record), and registers its actions. Its widgets get a canvas QWidget and
are driven through the class methods: resources are written at their
offsets (args > database > default procs), then initialize/initialize_hook,
realize, expose (from Qt paint events, with an Xlib Region), resize,
set_values (+ set_values_almost, geometry requests), destroy,
query_geometry; composites get change_managed and geometry_manager, and
their children's constraint records and constraint methods. Children of
such composites are positioned by the class (XtConfigureWidget,
XmeConfigureObject); gadget children have no window and are drawn into the
parent's window when the parent's expose calls their class expose.

## Resources

`src/generated/resources.inc` has every XtResource of Motif 2.3 (name,
class, type, size, default), extracted by `tools/gen_from_motif.py`.
Resolution: defaults < Xrm database < arguments. The database implements
the X precedence rules over app-defaults, fallback resources,
`~/.Xdefaults`, `XENVIRONMENT`, `-xrm` and the standard options.
XtGetValues writes `size` bytes; XmString values are copied.

## Layout

Managers are QLayouts implementing Motif's rules: Form attachments (an
iterative solver for the preferred size), RowColumn packing/columns,
BulletinBoard/DrawingArea positions, PanedWindow (QSplitter), MainWindow
areas, ScrolledWindow (automatic or application-defined). Shells size to
their content's full preferred size.

## Xlib

Windows and pixmaps are ids in a registry; a widget's window draws into a
backing QImage painted by its QWidget. GCs carry X state; drawing calls are
QPainter operations with X pixel conventions (no antialiasing, XOR via
raster ops, arcs in 1/64 degrees). Fonts are XLFD/fontconfig names mapped to
QFont. Colours parse X names, `rgb:` and `#` specs; the visual is 24-bit
TrueColor. Showing, resizing and XClearArea produce Expose events.

## Athena, Xmu, Xpm

`src/xaw/` and `src/xmu/` are the genuine libXaw 1.0.16 and libXmu 1.1.3
sources (Tip.c left out: Athena tips become Qt tooltips in `xaw_tip.c`;
Vendor.c is built with its VendorShell class renamed, so Motif's VendorShell
stays the real one, for the "shellext" object Athena's input method code
hangs off each vendor shell - our Xt creates it with the shell and realizes
it with the shell, through weak references, so Motif-only programs do not
link Athena). Their classes are program-defined
classes to our Xt (xt_foreign.cpp) and draw through our Xlib, so nothing in
them is patched: what they need goes into Xt and Xlib, where Motif programs
benefit too - `core.managed` set by XtManageChild, `get_values_hook`,
`XMapSubwindows`, font sets (one QFont each), `_XtCopyFromArg`,
`XtGetClassExtension`.
`src/xpm.cpp` reads XPM data, buffers and files into pixmaps, XImages and
XpmImage.

## Athena faces (xaw_qt.cpp)

For Athena's Label, Command, Toggle, MenuButton, Repeater, Scrollbar and
SimpleMenu (and a subclass that still uses that class's expose), the
canvas hosts a real Qt widget: `QLabel`, `QPushButton`, `QScrollBar`, or,
for a SimpleMenu, one `QLabel` / `QFrame` per menu entry. The child ignores
the pointer, so translations, actions, callbacks and radio groups stay
libXaw's. Xaw's expose is not run for these classes, so the classic drawing
does not show through. State still comes from the Xaw record (label, font,
justification, `command.set`, the scroll bar's top/shown, the menu's
`entry_set`). The class records are weak references (Motif-only programs
do not link Athena). A SimpleMenu (a program's override shell with its own
expose) is created as a canvas window, and as a Qt popup when popped up
with a grab. A SimpleMenu holding only SmeBSB / SmeLine / Sme entries
(submenus likewise) does not get that far: `XtPopup` with a grab hands it
to `mq_xaw_run_menu`, which runs the popup callbacks, builds a Qt menu
(mq_menus.h) from the entries, runs it at the shell's position and then
calls the chosen entry's class notify (as SimpleMenu's notify() action
does) and the popdown callbacks. The shell is never mapped.

## Input methods (xim.cpp)

Program widgets (MqCanvas) set Qt::WA_InputMethodEnabled when they read
keys (event handlers or translations with key events, drawing areas, XmIm
registration, an input context's focus window). A QInputMethodEvent's
commit string is sent back to the widget as one QKeyEvent per character
(the keysym is the character's), so every X way of reading keys sees it.
The pre-edit string is shown in a ToolTip-flagged QLabel at the spot; the
spot (XNSpotLocation, XmNspotLocation) answers Qt::ImCursorRectangle.
XOpenIM/XCreateIC/XGetIMValues/XGetICValues answer as an X input method
server offering over-the-spot and root styles; XFilterEvent is always
False, since Qt filters keys before they reach us.

## Converters and class bits

Converters a program registers (`XtSetTypeConverter`, `XtAddConverter`)
take precedence over our built-in string conversions, with their
conversion arguments computed as Xt does (`XtBaseOffset`, `XtResourceString`
...). Every Motif class record carries Motif's base class extension
(`XmQmotif`) with the fast subclass bits, so the `XmIsXxx` macros of `XmP.h`
work; program subclasses inherit a copy before their `class_part_initialize`.
`class_inited` has Xt's WMShell and TopLevelShell bits.

## Text encoding

Program text (XmText, XmString, titles, the clipboard, `Xmb*`) is decoded
by `mq_mb_decode`: valid UTF-8 is UTF-8; otherwise a non-Latin-1 8-bit
locale codeset if there is one, else valid UTF-8 sequences as UTF-8 and the
other bytes as Latin-1 (programs join strings of both kinds). `mq_mb_encode` writes back UTF-8 under a
UTF-8 locale and Latin-1 when the text fits, so Latin-1 round-trips.

## HiDPI

A window's backing image has its widget's device pixel ratio (QImage
devicePixelRatio), so QPainter scales the X (logical) coordinates; the
paint event copies the device pixels of the exposed area. XCopyArea copies
at the source's resolution and lets QPainter convert; XGetImage and
XCopyPlane read X pixels (scaled down). Pixmaps stay 1:1. X's thin lines
are one X pixel wide (a 1-unit pen, not a cosmetic one) and strokes of odd
width are shifted by half a pixel, so a line covers the pixels X says it
does (programs erase lines by clearing those pixels). At ratio 1 every path
is the one used before, and output is byte-identical.

## Events

`XtAppMainLoop` runs the Qt event loop. An event filter per widget turns Qt
events into XEvents for event handlers and translation tables (Xt syntax,
our parser) whose actions come from XtAppAddActions, program classes, or
built-ins (`DrawingAreaInput`, `ArmAndActivate` ...). Timeouts, work procs
and input sources map onto QTimer/QSocketNotifier; XtAppNextEvent works for
programs with their own loop. Selections map onto QClipboard (PRIMARY to the
selection clipboard).

## Linking

Static archive with hidden visibility: programs resolve every X/Xt/Motif
symbol at link time and export none, so Qt's own use of the system libX11
(xcb platform, libGL) never meets them. `lib/libXm.so` etc. are GNU ld
scripts naming the archive and Qt. The optional shared build versions its
exports and forwards Xlib calls for foreign displays to the system libX11.
