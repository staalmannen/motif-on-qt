# Motif on Qt (motif-on-qt)

The Xt/Motif C API, and the part of Xlib Motif programs use, implemented on
Qt 6, so unmodified Motif and Athena (Xaw) programs compile and run without
X11, libXm or libXaw. Static library; programs depend only on Qt at run time.

## Commands

```bash
cmake -B build && cmake --build build -j8 && ctest --test-dir build
```

Headless runs: `QT_QPA_PLATFORM=offscreen MOTIFQT_AUTOQUIT=800
MOTIFQT_SCREENSHOT=out.png ./prog`, or `MOTIFQT_SCRIPT="wait 500; click
quit"` (see docs/testing.md).

## Layout

- `include/` vendored genuine X11/Xt (MIT) and Motif 2.3.8 (LGPL) headers;
  most widget `*P.h` are generated shims (tools/gen_private_shims.py), the
  core private headers (IntrinsicP.h, CoreP.h, XmP.h, ManagerP.h ...) are real
- `src/generated/` resource tables, enum and keysym names from the Motif
  sources (tools/gen_from_motif.py) - do not edit by hand
- `src/xt_*.cpp` Xt (core, resources, events, selections, program-defined
  classes), `src/xlib.cpp` Xlib on QPainter, `src/xm_*.cpp` Motif widgets
- `src/xaw/`, `src/xmu/` genuine libXaw 1.0.16 / libXmu 1.1.3 sources (MIT),
  unmodified, run as foreign classes on our Xt (`src/xaw/xaw_tip.c` and
  `config.h` are ours; Vendor.c is built with its VendorShell renamed);
  `src/xpm.cpp` the Xpm API; `src/xim.cpp` input methods (XIM, XmIm);
  `src/xaw_qt.cpp` Qt style faces for Athena's buttons, labels, scroll bars
  and menus (behaviour stays libXaw's; SimpleMenus of plain entries run as
  Qt menus from XtPopup: `mq_xaw_run_menu`), and Text as a Qt plain text edit
  (mq_widgets.h; the source stays the model, keys bound to other actions
  go to Xt: `mq_translation_actions`), List as a Qt list view on Xaw's
  grid (clicks go to its translations as button events at the item)
- `src/xforms/` the genuine XForms 1.2.4 library (LGPL), unmodified, on our
  Xlib (`include/forms.h` is its assembled header; fix gaps in Xlib, not
  there); `src/fdesign/` its form designer (installed in our libdir's bin/);
  `src/xconn.cpp` the X connection fd XForms select()s on;
  `src/xforms_qt/` whole-file replacements of XForms sources (copies,
  changes marked "motif-on-qt:", the genuine file is then left out of the
  build) giving it Qt's popups, tooltips, goodies, file dialog, palette and
  object faces (buttons, fields, choices, sliders, scroll bars ...; xfq.h);
  inputs are Qt line edits and plain text edits, browsers Qt list views
  (tbox.c; mq_widgets.h), buttons, check
  marks, choices, selects, counters, tabs, sliders, scroll and progress bars
  Qt ones (`xfq_btn.c`, ours; mouse events go on to XForms, which decides, and
  opens a choice's list with `mq_button_popup`; most symbol labels, covered
  objects and ones with a pre/post handler stay painted)
- `src/xview/` the genuine XView 3.2p1.4 (Cojot's fork: libxview, libolgx,
  pixrect headers, BDF fonts, clients), unmodified but for
  `src/xview/patches/`; own archive `libmotif-on-qt-xview.a` (`-lxview`,
  needs libtirpc); source lists from its Imakefiles
  (tools/gen_xview_lists.py); `src/xview_compat.c` keeps other threads out
  of its notifier (it replaces read/select/fcntl); `src/xfont_bdf.cpp`
  bitmap fonts for the OPEN LOOK glyph font; `src/xview_qt/` whole-file
  replacements (`src/xview_qt/X.c` for `src/xview/lib/X.c`, changes marked
  "motif-on-qt:") drawing its controls with Qt's style (libolgx/xvq.h);
  `libxview/panel/p_txt.c` text items as Qt line edits, `p_list.c`
  scrolling lists as Qt list views (rows edited in place under a Qt line edit, no XView row drawing left); `p_btn.c`/`p_ambtn.c`/`p_choice.c`
  buttons and choices as Qt push buttons, check boxes, radio buttons and combo
  boxes (xvq_btn.c, ours: a set in each view of a split panel; mouse events go on
  to XView, which decides), `p_slider.c` sliders as Qt sliders, `p_num_txt.c`
  numeric fields' arrows as Qt tool buttons, `p_gauge.c` gauges as Qt
  progress bars (the same way); text items and
  lists also have one Qt widget in each view (`xvq_in_view`), `p_set.c` keeps
  the focus in a text field just clicked when its window becomes active;
  `libxview/menu/om_public.c` menus (`om_render.c` trimmed to item sizes)
  (menu_show) as Qt menus, the choice put back through menu_done;
  `libxview/textsw/txt_qt.c` (ours, called from copies of txt_disp.c and
  txt_once.c) text subwindows as Qt plain text edits;
  `libxview/notice/` notices as Qt message boxes (non-blocking ones
  polled by an itimer; notice_ol.c/notice_itm.c drawing removed), `libxview/file_chooser/file_chsr.c` the file chooser as
  Qt's file dialog (mq_dialogs.h)
- `include/mq_menus.h`, `mq_tooltips.h`, `mq_dialogs.h`, `mq_style.h`,
  `mq_widgets.h` plain C interfaces giving toolkits on our Xlib (FLTK,
  FOX) Qt's menus, tooltips, dialogs, style and widgets (a Qt line edit,
  plain text edit, list or tree view, button, check box, combo box, slider or progress bar inside an X window, reporting back as
  ClientMessages or a callback)
- `examples/` Motif's own demos, unmodified; `tests/` our regression programs

## Conventions

- `private.h` includes Qt before X11 (X macros break Qt); use `MQ_QKeyPress`
  etc. instead of `QEvent::KeyPress`
- A `Widget` points at a genuine Xt instance record; our C++ data is `R(w)`
  (an `MqRec` just before it). Class hooks live in `MqClass` (`mq_class()`),
  the Xt class record is `MqClass::xt`. Keep core fields in step via
  `mq_sync_core` / `mq_sync_children`
- Classes are defined with `MQ_DEFINE_CLASS` / `MQ_DEFINE_CLASS_XT`;
  superclasses by `&xxx_rec`, never `mq_class(...)` (static init order)
- Fix gaps under libXaw (Xt, Xlib), never in the vendored sources
- Program text goes through `mq_mb_decode`/`mq_mb_encode`, not
  `fromLocal8Bit`
- Verify against real Motif: same program built with system libXm under
  Xvfb, screenshots side by side (docs/testing.md); run valgrind on changes
  to memory layout
- Commits end with the session attribution trailers; no model names in
  commits; branch `claude/motif-on-qt`

## More

- docs/architecture.md - how it works
- docs/testing.md - headless testing, comparison with real Motif, xpdf
- docs/lessons.md - pitfalls found the hard way
- docs/user-guide.md, docs/packaging.md - for users and packagers
