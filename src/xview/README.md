# XView 3.2p1.4 (genuine, on our Xlib)

Sun's XView, the OPEN LOOK toolkit, from Vincent Cojot's maintained fork
(https://github.com/ElCoyote27/XView, tag `v3.2p1.4-25.41`, the `XView/`
directory), which carries Debian's and Red Hat's patches. See
`README.fork.md` and `LEGAL_NOTICE` (Sun's licence).

What is here, as the fork has it:

- `lib/libxview`, `lib/libolgx`, `lib/pixrect`: the libraries and headers
- `images/`, `bitmaps/`: icons and bitmaps (installed with the headers)
- `fonts/bdf/misc`: the OPEN LOOK glyph and cursor fonts, built into the
  library (`tools/embed_bdf.cmake`) and drawn by our Xlib (`src/xfont_bdf.cpp`)
- `misc/support`: the help texts (`share/openwin/help`) and the text and
  terminal windows' menu and key files (`/etc/X11/xview`)
- `clients/`: `clock`, `textedit`, `cmdtool`, `props`

Not taken: the window managers (olwm, olvwm), the Lucida bitmap fonts (text
uses Qt fonts), `contrib/`, the documentation and the Imake configuration.

## Changes

The sources are unmodified except for `patches/` (already applied):

- `01-lp64-xfindcontext.patch`: two `XFindContext` calls stored a pointer
  in an enum, overwriting the stack on 64-bit systems (the fork itself
  builds 32-bit).
- `02-musl.patch`: `va_copy`, `sigisemptyset` and POSIX `regcomp` where the
  code only knew glibc.
- `03-overlapping-sprintf.patch`: its error messages were printed into
  themselves, which musl's `sprintf` does not survive.

Everything else is done around the sources: `src/xview_port.h` (included
ahead of each source: headers musl does not bring along), `src/xview_compat.c`
(the notifier's `read`, `select` and `fcntl` wrappers, `getdtablesize`,
`sys_errlist`, the test script's look-up of panel items) and our Xlib.

## Building

`tools/gen_xview_lists.py` reads the Imakefiles and writes
`xview_lists.cmake` (the sources of I18N level 3, the Linux build's, and
where each header installs). CMakeLists.txt builds them with the Linux
build's defines into `libmotif-on-qt-xview.a`; `-lxview` and `-lolgx` link
it with the main archive and `-ltirpc`. `MQ_BUILD_XVIEW=OFF` leaves it out.

To update: replace the directories above with the new release's, apply
`patches/`, and run `tools/gen_xview_lists.py`.
