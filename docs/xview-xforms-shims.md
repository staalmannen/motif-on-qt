# Thin Qt Shims for XView, XForms (and Athena)

Athena-style fast import of the original sources is a useful **initial transition state**.
Ultimately the goal is to integrate Athena, XView and XForms as **thin shims over Qt**,
in the same style as the existing Motif implementation: genuine public headers, real
(or sufficiently compatible) object/instance records where the API requires them,
resource/attribute tables, and `MqClass`-style (or equivalent) create/apply/fetch hooks
that map packages/objects onto Qt widgets and layouts.

This document records the analysis of what is required and concrete package/object
mappings.

## Shared foundation (already present)

- Xlib-on-Qt (`src/xlib.cpp` and related): windows backed by QImages, GCs → QPainter,
  colours, fonts (XLFD), events, pixmaps, XImages, input methods, selections/clipboard.
- Qt event loop integration (`XtAppMainLoop` path and friends).
- Testing harness: `MOTIFQT_SCRIPT`, offscreen, screenshots, tree dump, autoquit.
- HiDPI, text encoding helpers (`mq_mb_decode` / `mq_mb_encode`).

Any gaps that surface when linking real XView or XForms sources against the current
Xlib layer become high-priority Xlib work; the same discipline used for Athena applies.

## Athena-style import scaffolding (in tree)

| Toolkit | Location            | Status |
|---------|---------------------|--------|
| XForms  | `src/xforms/`       | genuine XForms 1.2.4 library, unmodified, on our Xlib |
| XView   | `src/xview/`        | genuine XView 3.2p1.4 (libxview, libolgx), on our Xlib; see `src/xview/README.md` |

See the READMEs in those directories for exact vendor steps. The shims are built
into `libmotif-on-qt.a` with the rest (one archive, link names `xview`, `olgx`,
`forms`). They make their QApplication through `mq_ensure_app`, so one program
can mix toolkits and the headless hooks (`MOTIFQT_AUTOQUIT`, `MOTIFQT_SCREENSHOT`,
`MOTIFQT_SCRIPT`) work for them as for Motif and Athena.

## Athena (Xaw) — current state and target

**Current (transition):** Genuine libXaw 1.0.16 + libXmu sources under `src/xaw/` and
`src/xmu/` run as foreign classes via `xt_foreign.cpp`. Drawing goes through our Xlib.
Selected widgets (Label, Command, Toggle, MenuButton, Repeater, Scrollbar, SimpleMenu)
optionally receive Qt-style faces from `xaw_qt.cpp` (`MOTIFQT_XAW_CLASSIC=1` restores
classic drawing).

**Target (thin shims):** Replace the foreign-class path for the core set with Motif-style
`MqClass` implementations that own Qt widgets/layouts, keep the Xt instance records in
step, and continue to support program-defined subclasses. Classic faces remain available
as a painting option. The genuine sources can stay for reference and for any widgets that
are rarely used or that are pure drawing (e.g. some of the text/sink machinery).

### Athena widget → Qt mapping (core set)

| Athena class          | Typical Qt counterpart                          | Notes |
|-----------------------|--------------------------------------------------|-------|
| Label                 | QLabel                                           | Alignment, font, pixmap, justify |
| Command               | QPushButton                                      | Callbacks, set state |
| Toggle                | QCheckBox / QRadioButton                         | Radio groups |
| MenuButton            | QPushButton + QMenu                              | |
| SimpleMenu / SmeBSB / SmeLine | QMenu / QAction / separator               | Popup with grab |
| Scrollbar             | QScrollBar                                       | Orientation, thumb, callbacks |
| Repeater              | QPushButton (auto-repeat)                        | |
| Box                   | QHBoxLayout / QVBoxLayout / QGridLayout          | |
| Form                  | Custom QLayout (attachments) or QFormLayout      | |
| Paned                 | QSplitter                                        | |
| Viewport / Porthole   | QScrollArea                                      | |
| Panner                | Custom (or QScrollBar pair)                      | |
| Text / AsciiText      | QPlainTextEdit / QLineEdit                       | Source/sink complexity; keep Xlib drawing path for full fidelity if needed |
| List                  | QListWidget                                      | |
| Dialog / TransientShell | QDialog / QWidget (transient)                  | |
| Tip                   | Qt tooltips (already done)                       | |

Geometry and constraint handling for Form/Box follow the same iterative or packing rules
already implemented for Motif managers. Resources come from the existing generated tables
or from the Xaw `XtResource` lists.

## XView (OPEN LOOK)

**Current state:** like XForms, the genuine library now runs on our Xlib
(`src/xview/README.md`): the analysis below of a shim over Qt widgets
stays as the design for a later, deeper integration.

XView is **not** Xt-based. It provides an object-oriented C API with opaque handles,
packages, and attribute lists (`xv_create`, `xv_set`, `xv_get`, …). The Notifier replaces
the Xt main loop. Graphics primitives live in libolgx.

**Now the genuine library (Athena-style import).** The thin shim
(`src/xforms/fl_api.cpp`, a 44-call subset with its own `FL_OBJECT`) was
replaced by the real XForms 1.2.4 library, built unmodified from
`src/xforms/` into `libmotif-on-qt.a`. Programs get the full API and
ABI (`FL_OBJECT` fields, object classes, goodies, file selector, xyplot),
and XForms keeps its own look. What it needed from our Xlib:

- windows a program creates itself (`XCreateWindow`): `MqXWindow` widgets
  that turn Qt input into X events by the window's event mask, propagate
  pointer and key events to parents as X does, and send Expose,
  ConfigureNotify, Map/Unmap, Enter/Leave (EnterNotify always before the
  first motion or press) and WM_DELETE_WINDOW messages
- a real event queue: `XNextEvent`, `XPending`, `XCheck*Event`,
  `XPeekIfEvent`, `XPutBackEvent`, `XSendEvent` ...
- a connection file descriptor (`ConnectionNumber`) for XForms' `select()`
  loop: a pipe that becomes readable when an X event is queued, or when
  Qt has work (a watcher thread polls Qt's GLib main-context fds while the
  program waits) (`src/xconn.cpp`)
- small calls: `XSetWMProperties`, keyboard control, `XQueryKeymap` ...
- text drawn again over itself does not darken (antialiased glyphs over
  their own pixels): XForms redraws labels without clearing them

The scripted tests find XForms objects by label (`click Quit`,
`src/xforms_script.c`).

### Core object classes and suggested Qt mappings

| XForms class / object     | Role                                      | Suggested Qt mapping |
|---------------------------|-------------------------------------------|----------------------|
| FL_FORM                   | Top-level form / window                   | QWidget / QDialog    |
| Box / Frame / Labelframe  | Decorative containers                     | QFrame / QGroupBox   |
| Button (normal, light, round, …) | Push / toggle buttons                | QPushButton / QToolButton / QCheckBox |
| Slider / Scrollbar / Dial / Counter | Valuators                         | QSlider / QScrollBar / QDial / QSpinBox |
| Input (normal, multiline, …) | Text entry                             | QLineEdit / QPlainTextEdit |
| Browser / Select / Nmenu  | Lists / choice / menus                   | QListWidget / QComboBox / QMenu |
| Choice / Menu             | Pop-up choice                             | QComboBox / QMenu    |
| Text / Bitmap / Pixmap    | Static text / images                      | QLabel               |
| Canvas                    | Free drawing surface                      | MqCanvas (Xlib)      |
| Timer                     | Timed objects                             | QTimer               |
| Tabfolder / Folder        | Notebook-style                            | QTabWidget           |
| Free object               | Application-drawn                         | MqCanvas + expose    |

### Implementation notes for a thin XForms shim

1. Public headers for the Forms Library API (`fl_*`, `FL_*`).
2. Form and object registries with create / set / get / destroy hooks; `FL_OBJECT` points at
   our private data while exposing the fields the public API and free-object handlers expect.
3. Event loop: `fl_do_forms` (and the callback model) driven from the Qt event loop; mouse,
   keyboard and expose events already arrive via the Xlib layer.
4. Drawing helpers and image support that currently use Xlib/Xpm map directly onto the
   existing implementation.
5. Geometry is mostly absolute or simple packing; Qt layouts can be used for containers while
   free/canvas objects keep Xlib coordinates.

Because the object set is bounded and the design is clean, XForms is the lowest-effort
target for a first complete thin-shim library after the Athena core.

## Recommended sequence

1. **Vendor the sources** into `src/xforms/` and `src/xview/` (see the READMEs there).
2. **Xlib completeness** — any missing calls discovered by linking the real sources.
3. **Athena thin-shim conversion** of the already-faced widgets (Label, Command, Toggle,
   MenuButton, Scrollbar, SimpleMenu, …) while keeping foreign-class fallback for the rest.
4. **XForms prototype** — form + button / input / slider / browser; then grow the object set.
5. **XView prototype** — FRAME + PANEL + a handful of panel items + CANVAS; Notifier bridge;
   then menus, notices, textsw.
6. Packaging: optional components, linker scripts / pkg-config entries following the Motif /
   Xaw pattern, so unmodified clients can be built with the same `motif-on-qt-env` style
   wrappers.

## Testing

Reuse the existing harness:

```bash
QT_QPA_PLATFORM=offscreen \
MOTIFQT_SCRIPT="wait 500; click …; shot out.png; dump; quit" \
./xview-or-xforms-client
```

Side-by-side screenshots against real XView / XForms under Xvfb remain the acceptance
criterion, exactly as for Motif and Athena.

## References inside the tree

- `docs/architecture.md` — Motif / Xt / Xlib layering and `MqClass` model
- `docs/target-applications.md` — clients that exercise the current Motif/Athena support
- `src/xaw_qt.cpp` — example of Qt faces on top of foreign Athena classes
- `src/xt_foreign.cpp` — how program-defined (and currently Athena) classes are driven
- `src/xforms/README`, `src/xview/README` — vendor steps for the Athena-style imports

This analysis is intended as a living design note; update the mapping tables as individual
packages/objects are implemented.
