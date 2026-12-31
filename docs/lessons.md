# Lessons learned

Things that cost time once; check here before debugging something similar.

## Headers and C++

- Include Qt before X11: X defines `None`, `Bool`, `Status`, `KeyPress`,
  `FocusIn`, `CursorShape`... which break Qt headers. Use the `MQ_Q*` event
  type aliases and `mq_qcursor()`.
- Qt's `emit` is a macro: don't name variables `emit`.
- Global variables declared `extern "C"` in the vendored headers keep C
  linkage when defined without `extern "C"` (C++ does not mangle variables).
- Match the vendored prototypes exactly (`NeedWidePrototypes` is 0: use
  `Position`/`Dimension`/`Boolean`, not `int`).
- `IntrinsicP.h`/`XmP.h` define macros for functions we implement
  (`XtWindow`, `XtIsRealized`, `XtIsRectObj`...): `private.h` undefines them.

## Xt records

- Object and RectObj records are shorter than Core: never write
  `core.name`, `core.window`, `core.popup_list` (Core-only fields) for
  gadgets or objects - it silently corrupts the heap (valgrind finds it).
- Gadgets in Motif have no window: a composite redraws them by calling their
  class `expose`. Every class record must have a callable `expose`.
- Class records referenced as superclasses must be constant-initialized
  (`&core_rec`), not looked up at static-init time.
- A widget's preferred size belongs in `core.width/height` before layout:
  Xt layout code reads it.
- XtGetValues writes the resource's size, not an XtArgVal. Forwarded
  get_values must write through the owning child (`get_other` gets the
  destination pointer).

## Behaviour that differs from intuition

- QWidget::adjustSize caps top-levels at 2/3 of the screen; Motif shells take
  their content's full size (`size_to_content`).
- DrawingArea needs Motif's default translations (keys and buttons to
  `DrawingAreaInput`) so programs' `XtOverrideTranslations` merge with them.
- TextField `activate()` also activates the dialog's default button.
- resizeCallback / resize methods fire for every resize of a realized widget,
  including the first layout (xpdf keeps the size it last heard).
- Toolkit-wide: a constraint `set_values` returning True means "redisplay
  the child": XClearArea on its window (for a gadget, the parent's window).
- Motif computes some defaults at run time (`XmRCallProc`): background,
  foreground and shadow colours come from the Qt palette.

## Lessons from NEdit

- Programs subclass any Motif widget (Xlt's BubbleButton is an XmPushButton)
  and read records through the private headers' macros: install Motif's
  genuine private headers, allocate every widget with its real record size,
  give the class records Motif's names (`xmPushButtonClassRec`), keep the
  parts programs read current, and let subclasses call our methods
  (`(*superclass->core_class.realize) (...)`).
- The old/request records Xt hands to set_values are copies: Xt calls on
  them (`XtIsSensitive (old)`) must work, so the copies carry our header.
- Only constraint classes have a constraint part: a program's shell parent
  has none, and reading one calls whatever lies there.
- `composite.children` must stay the same array until children change:
  XmLFolder walks it while configuring them.
- Xt modifier lists need no spaces (`Ctrl~Meta~Alt<Key>slash`), and `osf`
  keysyms are virtual keys with default bindings; an unresolved keysym must
  not fall back to its first letter (every "o" became an `osf` binding).
- X text is integer: each glyph advances by whole pixels and a string is
  the sum. Programs place runs by column; Qt's fractional advances cut the
  end of each run off. Draw glyph by glyph at the integer positions.
- XLFD patterns may have fewer fields ('*' matches across '-').
- XmMainWindow gives extra height to the work window only; a command area
  that grows hands the extra to XmLFolder, which keeps it.
- Resize methods should only see a widget's final size: Qt passes through
  transient sizes while a hidden window is laid out.
- XtGetValues of `XmNaccelerator` returns a copy (programs free it).
- XrmParseCommand must not write a terminator past an argv copy that has no
  room for one.
- Without a display, XtOpenDisplay returns NULL (programs still answer
  `-version`); Qt would abort.

## Lessons from DDD and Athena

- Programs veto only the user's edits in modifyVerify by testing
  `cbs->event`: XmTextSetString and XmTextReplace pass no event (DDD's
  read-only source window stayed empty).
- Programs replace Xt's converters (DDD's String to XmString reads `@bf`
  font changes); registered converters must win over built-in ones.
- `XmP.h` redefines `XmIsXxx` as fast-subclass bit tests in the class's
  `XmQmotif` extension; `XtIsTopLevelShell` tests a `class_inited` bit.
- Real Xt sets `core.managed` in XtManageChild, and Athena's Box lays out
  from it; Box unmaps children while it moves them and maps them back with
  `XMapSubwindows`.
- XmText's rows, columns, wordWrap, scrollVertical ... live in TextIn.c and
  TextOut.c, which have no class record: the generator maps them to XmText.
- Programs remove timers and inputs from their own static destructors at
  exit: Xt's tables must outlive them.
- Old programs write Latin-1 whatever the locale (DDD's sources, gdb in the
  C locale): Qt's fromLocal8Bit is always UTF-8, so decode invalid UTF-8 as
  Latin-1.
- `XtRFontStruct` resources are XFontStruct pointers, not font lists.
- Resource values have escapes: `\ooo` octal bytes (DDD writes its UTF-8
  names that way), `\ ` a kept blank, `\n`, `\\`. XrmParseCommand binds a
  specifier without `.`/`*` to the program name with `.`.
- One string may hold a Latin-1 byte next to a UTF-8 sequence (DDD's About
  text); decode sequence by sequence, not all or nothing.
- Xm.h's `FMT8BIT` macro clashes with Xaw's Text.h, as with the real
  libraries.
- XmTextInsert at the cursor moves the cursor past the new text; text
  before the cursor shifts it, text after leaves it. DDD's console reads its
  prompt position back from the cursor after each insert (output came out
  of order and commands were sent with the prompt). In modifyVerify,
  newInsert starts as the cursor, and callbacks may move startPos/endPos.
- Qt only routes input method text to widgets with
  Qt::WA_InputMethodEnabled; without it dead keys and compose type nothing.
  Commits are easiest to deliver as ordinary key presses.
- Athena's international text widget finds its input context through the
  "shellext" object Xaw's Vendor.c creates in every vendor shell; without
  it XawIm falls back to XLookupString and widens bytes to wide characters
  one by one.
- A test's check must run before MOTIFQT_AUTOQUIT, or it passes unseen.
- Xt grants geometry requests of unmanaged widgets, or of children of an
  unrealized parent, without the geometry manager: Athena's Form refuses
  non-resizable children, so Boxes inside Forms stayed 4x4.
- Core's width/height arguments must be in the record before a program
  class's initialize: Athena's Label sizes itself to its text only when no
  width was given.
- Actions are looked up in the widget's class, its superclasses, then the
  application: Command, Toggle, Scrollbar and SmeBSB each define "set".
- A popup shell is realized by XtPopup, not with its parent's tree: run
  its change_managed there (SimpleMenu sizes itself in it); an unrealized
  shell's size is 0, whatever size Qt gives the new window.
- Xaw's Command swaps its foreground and background while set; QPalette's
  setColor (role, c) sets every colour group, the disabled one too.
- HiDPI: X's 1-pixel line covers [y, y+1); Qt centres a 1-unit pen on y, so
  on a scaled image it straddles two X pixels and a program that erases it
  by clearing its pixels (NEdit's cursor) leaves a sliver. Shift odd-width
  strokes by half a pixel, not fills or text.
- Compare old and new screenshots of the same programs at scale 1 (must be
  identical) before trusting a drawing change; animations and clocks
  (earth, setdate) differ between runs anyway.
- A destroyed widget's Qt object goes with deleteLater, its record at once:
  detach the event bridge and drop the window id, or events posted in
  between read freed memory (glibc survived it, musl crashed; valgrind
  shows it on both).
- Rebuilding a program after the library changed: make does not see the
  installed archive change; remove the binary to relink.

## Lessons from Grace and Xbae

- Depth-1 pixmaps hold set bits as white. `createMaskFromColor` gives
  white index 1 and `QBitmap::fromImage` maps white to color0, so masks
  built that way select the clear bits: every GC clip mask, stipple and
  shape mask was inverted. Build the QBitmap with explicit colours.
- A dialog shell popped up by managing its child must be realized the way
  `XtRealizeWidget` does it: `change_managed` bottom-up, then the realize
  procs. Only flagging the shell as realized left program classes inside
  dialogs without either.
- A class may manage children by writing `core.managed` (Grace's Tab
  keeps one page managed). Xt reads that field, so after a program's
  `change_managed` the records are the truth.
- Program subclasses of XmManager / XmPrimitive draw with the part's
  GCs (`manager.top_shadow_GC` ...). They must exist, one per widget,
  since programs change their clip rectangles.
- Styles give text push buttons an 80 pixel minimum width (dialog
  buttons). Motif sizes a push button from its label: rows of small
  buttons (Grace's ZX ZY ...) were twice as wide, and NEdit's Find and
  Cancel did not match real Motif.
- Widget code calls Xt's converters directly (`XtCvtStringToPixel` in
  Xbae); a program may also register one of them for the very conversion
  it then asks for, so the built-in path must not call back into program
  converters.
- Grace's configure tests Motif with `XmRegisterConverters` and reads
  `_XmVersionString`; Motif exports both without declaring the first.

## Lessons from XView

- XView reads the event queue's length straight from the display
  (`QLength`, `dpy->qlen`): our queue keeps that field current. It pings
  with `XSync` after `XPending` found nothing, so `XSync` arms the
  connection watch too.
- XView selects input with `XChangeWindowAttributes (CWEventMask)`, not
  only `XSelectInput`. Before that was honoured, only clicks its passive
  button grabs caught got through, which hid the gap: menus did not open.
- Its notifier replaces `read`, `select` and `fcntl` for the whole process.
  In dispatch mode a `read()` from any thread (our connection watcher,
  Qt's) re-enters it and corrupts it. They are built under other names;
  `src/xview_compat.c` sends only the main thread, outside Qt's event
  loop, through them. Its `fcntl` takes the argument as an `int`, which
  cuts pointers in half on 64-bit systems: only `F_GETFL`/`F_SETFL` go to it.
- It walks descriptors up to `getdtablesize()` through `fd_set`s: with a
  raised limit (containers allow 20000 and more) glibc's fortify check
  aborts. Ours stops at `FD_SETSIZE`; real XView needs `ulimit -n 1024`.
- The fork builds 32-bit even on x86_64 (its `host.def`). Built 64-bit,
  real XView overwrote the stack where `XFindContext` stores a pointer in
  an enum (`src/xview/patches/01-lp64-xfindcontext.patch`, applied to ours).
- OPEN LOOK draws with fonts that are pictures (glyph and cursor fonts):
  our Xlib reads their BDF files and draws the bitmaps. XLFD point sizes
  with `*` resolution give 75 dpi pixels, as the X server's bitmap fonts do.
- Child windows have X borders outside them: the parent paints them.
- musl: `TIOCSWINSZ` and friends need `<sys/ioctl.h>`, `va_list` is an
  array (`va_copy`), no `sys_errlist`, no GNU regex internals
  (`src/xview_port.h`, `xview_compat.c`, `patches/02-musl.patch`); no
  `getwd` or `sigsetmask` for its clients; and `sprintf (msg, "%s ...",
  msg)`, which glibc happens to survive, loses the message
  (`patches/03-overlapping-sprintf.patch`).

## Lessons from FLTK

- FLTK walks Xlib's private region struct (`r->numRects`, `r->rects`,
  from `X11/Xregion.h` or its own copy of the layout) to draw masked images
  one rectangle at a time. Our `_XRegion` starts with Xlib's fields and
  copies the QRegion into them after every change (`mq_region_sync`); the
  genuine `Xregion.h` is installed too.
- A GC's protocol defaults are not all zero: `arc_mode` is `ArcPieSlice`
  (1; `ArcChord` is 0), `cap_style` is `CapButt`, dashes are 4. With a
  zeroed GC FLTK's rounded "plastic" boxes, made of 45- and 90-degree pies,
  came out as slivers.
- Programs fill in an `XImage` themselves and call `XPutImage` without
  `XInitImage`; the struct has no functions then. `XPutImage` and
  `XGetSubImage` set them up.
- FLTK 1.3 `dlopen`s libXrandr (and other toolkits other X extension
  libraries) when dlopen is available, and calls it with our Display:
  a crash in the real libX11. Our `dlopen` refuses X client libraries to
  the program (not to Qt or other foreign callers, which need the real
  ones); the program then works as on a server without the extension.
- `XListFonts` with a core-font pattern must list real XLFD names with
  sizes: FLTK picks a size from the list, and an echoed pattern gave it
  the smallest. `core_font_names` generates the usual 75/100 dpi set.
- Key and crossing events need `x_root`/`y_root` (and crossing events
  their root, state and same_screen) like button and motion events: FLTK
  places tooltips at `Fl::event_x_root()`, which an Enter event sets; they
  showed in the screen's corner.
- Static C++ objects in the program (FLTK's built-in pixmaps) free X
  resources from their destructors at exit, after function-local static
  tables in our library were destroyed. Those tables are allocated once
  and never freed (`static T &h = *new T`).

## Lessons from FOX

- Build FOX (and FLTK) static only: a shared libFOX links its own copy of
  our static library, and the program a second one; two Xlib and Qt
  states then crash at start.
- Only `XYBitmap` images are drawn in the GC's foreground and background.
  A depth-1 `ZPixmap` holds pixel values: FOX writes its icon masks with
  a GC whose foreground and background are both all ones.
- QPainter has only some of X's 16 raster operations. FOX greys icons with
  `XCopyPlane` in `GXandInverted`, then `GXor`; `draw_raster_op` combines
  the pixels itself for any function but `GXcopy` (and any plane mask).
- Window properties keep their type and format: `XGetWindowProperty`
  reported everything as 8-bit STRING with the length in bytes, which
  broke anything reading back WINDOW, ATOM or CARDINAL lists.
- FOX sleeps in `select()` on the connection with no timeout, like XForms,
  and between `XEventsQueued` and that `select()` it repaints, merging
  exposes with `XCheckWindowEvent`. Every call that runs Qt ends the
  watch on the connection (xconn.cpp), so one that finds nothing must
  start it again, as `XPending` does; otherwise the program sleeps for
  good. Also: a cancel sent just after a watch's `poll()` returned stayed
  in the cancel pipe and ended the next watch without a wake-up. Both
  showed only now and then, mostly with tests run in parallel.
- Xvfb has only 75 dpi bitmap fonts, so real FOX gets a 12-pixel Helvetica
  for its 9 point at 100 dpi request; ours scales to 12.5. A size apart in
  screenshots is that, not a bug.

## Build and link

- Generated tables: names/types only defined in Motif's private headers
  (e.g. `XmRPositionValue`) are emitted as the string literals they stand for.
- GNU ld scripts as `libXm.so` hide the archive from CMake's dependency
  tracking: set `LINK_DEPENDS` on programs, or they are not relinked.
- glibc accepts a single versioned definition for an unversioned reference
  per object, so symbol versioning alone cannot keep Qt's Xlib calls away
  from a shared libXm replacement; static linking with hidden visibility
  does (the shared build forwards foreign displays instead).
- Arch's makepkg strips static libraries and builds LTO objects by default:
  library packages need `options=(staticlibs !lto)`.
- Build in a real Alpine root now and then: a glibc machine with
  libmotif-dev installed hid that our headers included `ScrollFrameT.h`,
  `TransferT.h`, `NavigatorT.h` and `X11/Xfuncs.h` without shipping them,
  and that `dladdr1()` is glibc-only (`dl_iterate_phdr()` works on both).
- Qt 6.11 refuses `findChild<T>` / `findChildren<T>` / `qobject_cast<T>`
  for classes without Q_OBJECT; the library has no moc, so walk
  `children()` with `dynamic_cast`.
- GCC 15 compiles C23 by default: Motif-era code with unprototyped
  functions needs `-std=gnu17`.
- Programs on plain Xlib (XForms ones) `exit()` from a callback with the
  QApplication alive and windows open or just `deleteLater`ed. Qt's own
  exit-time cleanup then deletes them after the platform plugin freed its
  window data: harmless on glibc, a crash on musl. `xwindows_at_exit`
  (xlib.cpp) deletes them first; it is registered with `atexit` once a
  platform window exists, because handlers run last-registered first.
- Debugging inside the Alpine root: an `apk add` of our own package stays
  installed, and abuild then builds against it instead of the new one.
- Qt 6.5 and later switch a C or Latin-1 locale to C.UTF-8 when the
  application starts (Ubuntu's 6.4 does not): `mq_ensure_app` puts the
  program's `LC_CTYPE` back. musl names the C locale's codeset `ASCII`,
  glibc `ANSI_X3.4-1968`.

## Testing

- Xvfb without a window manager keeps old windows' pixels: restart it
  between captures.
- `import -window <id>` with an empty id waits for a click: never call it
  without a window id (use `-window root` and trim).
- A flat PDF outline from LibreOffice HTML export is not a nested outline;
  `tests/mkpdf-outline.py` writes one.

## Lessons from Xft (for FOX and xfe)

- xfe refuses a FOX built without Xft, so Xft is part of the library
  (`src/xft.cpp`, with `-lXft`, `xft.pc`, `xrender.pc`). Patterns, matching
  and font lists are the real fontconfig's; Qt loads the very file
  fontconfig matched (`QFontDatabase::addApplicationFont`), so faces and
  sizes are Xft's.
- Xft's `height` is the face's line spacing and can be smaller than
  `ascent + descent`; ascent and descent are rounded up.
- The default DPI comes from the screen (`DisplayHeight / DisplayHeightMM`),
  as in Xft: point sizes then differ by display, as they do on X.
- Advances are whole pixels, laid out glyph by glyph, so what
  `XftTextExtents*` says is where `XftDrawString*` puts the glyphs.

## Lessons from xfe

- ConfigureNotify only when a window's geometry changes, never for
  creating or mapping it, as from a real server. Qt sends a resize and a
  move event when a window is first shown; FOX passes a child's
  SEL_CONFIGURE on to its target, and a never-configured 1x1 child told
  xfi's main window it was 1x1 (the window stayed white, its children one
  pixel wide). Each window keeps the geometry X last reported.
- xfe calls `XkbSetDetectableAutoRepeat`: a held key then sends presses
  only. Qt marks the auto-repeat releases, which are dropped once a program
  asks. The genuine XKBlib.h, XKB.h and XKBstr.h are in `include/` (xfe
  found the system's before).
- xfe's built-in terminal (st) draws glyph by glyph with
  `XftDrawGlyphFontSpec` and opens fonts from XLFD names with
  `XftXlfdParse`.

## Lessons from Qt dialogs for FOX and FLTK

- Qt's per-thread OpenGL context storage, read by every QWindow's
  destructor, is made on first use; a tooltip or dialog painting first made
  it after our exit handler was registered, so it was gone when our
  windows were deleted at exit. It is now made before the handler is
  registered (`XMapWindow`).
- `QToolTip::hideText` only starts a delayed hide that a toolkit's loop may
  never reach: the tooltip label is hidden directly.

- Dialogs are made on the heap, parented to the program's window: a
  program that exits inside one (a timer, a callback calling exit) has its
  windows deleted at exit with their children, and a dialog on the stack
  was freed a second time ("double free" in FLTK's message demo).
- FLTK's `take_focus()` maps a window that was never shown (X11 focus needs
  a mapped window): a toolkit's own dialog code must hand over to Qt before
  anything in it touches focus, or its empty window shows behind Qt's.
- FOX's `FXFontSelector::setFontSelection` clamps every slant above
  `ReverseOblique` (1) to it, so Italic (8) cannot go back through it;
  fox-made-qt keeps the Qt choice beside the dialog instead.

- `include/mq_dialogs.h` is the C door to Qt's dialogs for toolkits that
  draw their own widgets; the toolkit side is a replacement of one of its
  source files (fox-made-qt's and fltk-made-qt's `qt/`), not a patch.
- A QFileDialog creates Qt statics (OpenGL context thread storage) whose
  destructors run before an exit handler registered earlier: deleting our
  windows at exit then crashed. `mq_xwindows_exit_late` registers the
  handler again after each dialog.
- `QFileDialog::selectFile` does nothing until the file list has loaded
  (a thread fills it); the script's `file` step types into the name field
  (`fileNameEdit`) instead, as a user does.


- `include/mq_style.h` draws a toolkit's boxes with Qt's style into an X
  drawable (through the GC's clip) and gives Qt's palette. The style draws
  with the painter's current brush and pen (Fusion's line-edit frame fills
  with the brush): reset both, or the GC's foreground fills the field.
- Qt lays a scroll bar's parts out from (0, 0) whatever `option.rect`
  says: translate the painter and give a rect at the origin.
  `mq_style_draw_scrollbar` puts Qt's thumb where the toolkit's is by
  choosing range and page in pixels of Qt's groove (page = thumb length,
  value = thumb offset), so clicks still hit what is drawn.
- Our Xt keeps a composite's children itself, but a foreign class may do
  work in `insert_child` / `delete_child` (Athena's Paned makes and
  destroys its grips there): call the parent's, as Xt does, after the
  child's initialize and before its destroy. Our composite records get
  no-op ones for classes to chain up to, and `composite.children` must
  drop a destroyed child at once (no dangling pointer until the next sync).
- Two resources can share one field: Athena's Grip stores its
  `foreground` in Core's background. Ours must follow the class's value,
  or syncing Core puts the window colour back.
- A Qt face over a canvas (a QLabel is transparent) needs the canvas
  filled with the widget's background first, or the surface's old
  contents show through.
- XView's controls are drawn by libolgx, so replacing its drawing
  functions (`src/xview_qt/`) restyles every control at once; the
  scroll bar keeps OPEN LOOK's moving elevator (line back, drag, line
  forward), drawn as a short Qt scroll bar, so its clicks still mean what
  XView's code expects.
- XView's menus draw their own windows with libolgx too: items come with
  `OLGX_MENU_ITEM` (also the buttons of a pinned menu's window), and the
  menu's frame is an `olgx_draw_box` round the whole override-redirect
  window, which is how the replacement tells it from other boxes and
  draws Qt's menu frame. Qt's separator is too faint for a text field's
  underline (`olgx_draw_text_ledge`): that one is a line in Qt's dark
  colour.

## Keycodes and Qt widgets for other toolkits

- X's KeyCode is 8 bits, and toolkits keep tables that size (FLTK's
  256-bit key vector, indexed by the event's keycode). Events once carried
  whole keysyms as keycodes: FLTK wrote far outside its vector, and read
  Tab back from XKeycodeToKeysym ((KeyCode) 0xff09) as a tab character
  (arrow keys as letters). Keycodes are now 8 bits from a table
  (mq_keysym_keycode); rare keysyms share a few round-robin codes, so the
  lookups (XLookupString ...) take an event's exact keysym from a short
  list kept by time and code (mq_event_keysym).
- A Qt widget inside a toolkit's X window (mq_widgets.h) takes Qt's focus
  from the top-level window: that must not reach the toolkit as a
  FocusOut, nor the focus coming back as a FocusIn (MqXWindow's
  child_focus_). Keys it ignores (Tab, Return, Escape) go on to the X
  window as key presses through Qt's normal propagation.

- XForms draws some objects into a pixmap and copies it to the window
  (double buffering): during FL_DRAW `obj->form->window` is that pixmap,
  a different id for every object. A Qt child widget must be parented on
  `fl_get_real_object_window (obj)`, the form's real window.
- Qt's text editors insert a tab, and QLineEdit's Return handling works,
  only from the key event's text: scripted keys (mq_script.cpp) must carry
  "\t", "\r" and ESC as a keyboard does, or Tab in a QPlainTextEdit
  silently moves on.
- Widgets destroyed by the at-exit handler run after Qt's own statics are
  gone: QPlainTextEdit's focus-out handling then crashes in text layout.
  mq_widgets.cpp's fields skip it once `mq_exiting` is set.
- XView frames set WM_HINTS input False and WM_PROTOCOLS (as a property,
  not with XSetWMProtocols) with WM_TAKE_FOCUS: they move the keyboard
  focus to a panel themselves, but only when a window manager sends
  WM_TAKE_FOCUS. Without it XView text items could not be typed into at
  all. Our Xlib sends it when the top-level window is activated, and on
  the offscreen platform (no window manager) activates mapped top-level
  windows as a window manager would.
- XView text items: keep Qt's notifications out of Qt's event handling
  (a notifier itimer picks them up); xv_set from inside XPending re-enters
  XView.

- XtSetValues of an Athena widget's width/height must reach `core` before
  the class's set_values runs, and go to the parent's geometry manager
  after: Athena's Form lays children out from their core sizes when it is
  realized (xmessage sizes its text that way). They used to reach only our
  resource table.
- A child of a widget that is not a composite (Athena's Text creates its
  scroll bars so, realizing and mapping them itself) still lives inside
  its parent's window: give its Qt widget the parent's, or it maps as a
  top-level window.
- A QPlainTextEdit sends textChanged for a document margin or font change:
  a mirror must not take the editor's text back before it was ever given
  the toolkit's.
- `/etc/X11/app-defaults` on the test machine is read (Xmessage there sets
  `scrollVertical: Always`): check it before calling a scroll bar a bug.
- A Qt face that covers its widget must not be opaque: Qt skips painting
  a widget under opaque children, and the paint is where Xaw's changes are
  synced (List: transparent viewport). Then every setter in the sync must
  run only on a change, or the face repaints the widget forever
  (QAbstractScrollArea does not keep contents margins: setting them each
  time looped; isVisible() is false while an ancestor is hidden, so test
  isHidden()).
- Xaw's Viewport puts its child's window in its clip window with
  XReparentWindow; ours moves the Qt widget (before, the child stayed a
  sibling under the clip window, hidden).
- XDestroyWindow only deleteLater()s a Qt window, and toolkits running
  their own event loop (XView, XForms) may not return to Qt's for a long
  time: hide it at once (a destroyed XView scroll bar stayed on screen).
- An XView textsw makes its scroll bar after the view is first painted:
  removing it once at creation finds nothing, so look on every sync.
- Follow XView's own keyboard focus (TXTSW_HAS_FOCUS / focus_view) rather
  than X's input focus, and only when it changes: taking Qt's focus on
  every tick took it back from the textsw the program had just focused.
- Test programs link our libraries through linker scripts: make does not
  relink them after the archive changes (delete the binary first).
- XView's scrolling list finds the row from the click's y and its own
  scroll bar's view start: a replayed Qt click first scrolls XView's view
  to the row (make_row_visible), then uses get_row_rect.
