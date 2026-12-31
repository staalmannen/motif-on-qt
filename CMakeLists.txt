cmake_minimum_required (VERSION 3.16)
project (motif-on-qt VERSION 0.1 LANGUAGES C CXX)

# Motif on Qt: the Xt/Motif C API (and the part of Xlib Motif programs use)
# implemented with Qt widgets. Unmodified Motif programs compile against the
# genuine headers in include/ and link with -lXm -lXt -lX11, which all point
# at this one library. No X server and no libXm are needed at run time.

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_AUTOMOC OFF)

find_package (Qt6 COMPONENTS Widgets QUIET)
if (Qt6_FOUND)
  set (QT_WIDGETS Qt6::Widgets)
else ()
  message (FATAL_ERROR "Qt 6 (Widgets) is required")
endif ()

set (MQ_SOURCES
  src/xt_core.cpp
  src/xt_resources.cpp
  src/xt_events.cpp
  src/xlib.cpp
  src/xconn.cpp
  src/xm_string.cpp
  src/xm_base.cpp
  src/xm_managers.cpp
  src/xm_text.cpp
  src/xm_dialogs.cpp
  src/xm_misc.cpp
  src/xm_records.c
  src/xt_selection.cpp
  src/mq_script.cpp
  src/mq_dialogs.cpp
  src/mq_menus.cpp
  src/mq_tooltips.cpp
  src/mq_widgets.cpp
  src/xt_foreign.cpp
  src/xaw_qt.cpp
  src/xpm.cpp
  src/xim.cpp
  src/xfont_bdf.cpp)

# Xft (anti-aliased text, for FOX, FLTK and xfe) on Qt fonts, with the real
# fontconfig for patterns; its header includes FreeType's
find_package (PkgConfig QUIET)
if (PkgConfig_FOUND)
  pkg_check_modules (MQ_FC QUIET fontconfig freetype2)
endif ()
if (MQ_FC_FOUND)
  list (APPEND MQ_SOURCES src/xft.cpp)
  set (MQ_XFT ON)
endif ()

# XForms: the genuine XForms 1.2.4 library (LGPL), unmodified, on our Xlib.
# Its sources include "include/forms.h" (our include/forms.h, the header
# XForms' build assembles) and fd/ includes "../include/forms.h"
file (GLOB MQ_XFORMS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/xforms/*.c ${CMAKE_CURRENT_SOURCE_DIR}/src/xforms/fd/*.c)
list (FILTER MQ_XFORMS_SOURCES EXCLUDE REGEX "vms_readdir\\.c$")   # VMS only, as in XForms' build
# src/xforms_qt/: whole-file replacements of XForms sources (copies of the
# genuine ones, changes marked "motif-on-qt:") that use Qt's menus,
# tooltips, dialogs and style; the genuine file of the same name is left out
file (GLOB MQ_XFORMS_QT_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/xforms_qt/*.c)
foreach (f ${MQ_XFORMS_QT_SOURCES})
  get_filename_component (n ${f} NAME)
  list (REMOVE_ITEM MQ_XFORMS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/xforms/${n})
endforeach ()
list (APPEND MQ_XFORMS_SOURCES ${MQ_XFORMS_QT_SOURCES})
set_source_files_properties (${MQ_XFORMS_SOURCES} PROPERTIES
  INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/xforms;${CMAKE_CURRENT_SOURCE_DIR};${CMAKE_CURRENT_SOURCE_DIR}/src"
  COMPILE_OPTIONS "-w;-DHAVE_CONFIG_H;-DMAKING_FORMS")
list (APPEND MQ_SOURCES ${MQ_XFORMS_SOURCES} src/xforms_script.c)
set_source_files_properties (src/xforms_script.c PROPERTIES
  INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/xforms;${CMAKE_CURRENT_SOURCE_DIR}" COMPILE_OPTIONS "-DHAVE_CONFIG_H")

# Xmu and the Athena widgets: the genuine MIT sources of libXmu 1.1.3 and
# libXaw 1.0.16, running on our Xt like a program's own widget classes
file (GLOB MQ_XMU_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/xmu/*.c)
# all of libXaw but Tip.c (tips are Qt tooltips, src/xaw/xaw_tip.c). Vendor.c
# is built for its shell extension (Athena's input method support), with its
# VendorShell class renamed: Motif's VendorShell stays the real one
file (GLOB MQ_XAW_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/xaw/*.c)
set_source_files_properties (${MQ_XMU_SOURCES} PROPERTIES
  INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src/xmu;${CMAKE_CURRENT_SOURCE_DIR}/include/X11/Xmu" COMPILE_OPTIONS "-w;-DHAVE_CONFIG_H")
set_source_files_properties (${MQ_XAW_SOURCES} PROPERTIES
  INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/src/xaw COMPILE_OPTIONS "-w;-DHAVE_CONFIG_H")
set_property (SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/xaw/Vendor.c APPEND PROPERTY COMPILE_DEFINITIONS
  vendorShellClassRec=_mq_xaw_vendorShellClassRec vendorShellWidgetClass=_mq_xaw_vendorShellWidgetClass)
list (APPEND MQ_SOURCES ${MQ_XMU_SOURCES} ${MQ_XAW_SOURCES})
set (MQ_WARNINGS -Wall -Wno-unused-parameter $<$<COMPILE_LANGUAGE:CXX>:-Wno-register> -Wno-misleading-indentation $<$<COMPILE_LANGUAGE:CXX>:-Wno-write-strings> -Wno-deprecated-declarations)

# XView: the genuine XView 3.2p1.4 (Sun's OPEN LOOK toolkit, as kept up by
# Vincent Cojot's 64-bit fork), unmodified, on our Xlib: libxview, libolgx
# and the pixrect headers. Its own archive, libmotif-on-qt-xview.a, which
# -lxview and -lolgx pull in: XView's notifier defines read(), select() and
# fcntl() (it interposes them, as on SunOS), which no other program may get.
# It needs Sun RPC (rpc/rpc.h in its public headers): libtirpc.
option (MQ_BUILD_XVIEW "Build XView (needs libtirpc)" ON)
if (MQ_BUILD_XVIEW)
  find_package (PkgConfig QUIET)
  if (PkgConfig_FOUND)
    pkg_check_modules (TIRPC QUIET libtirpc)
  endif ()
  if (NOT TIRPC_FOUND)
    message (WARNING "libtirpc not found: XView is not built")
    set (MQ_BUILD_XVIEW OFF)
  endif ()
endif ()
if (MQ_BUILD_XVIEW)
  include (src/xview/xview_lists.cmake)   # tools/gen_xview_lists.py
  # the notifier's system calls come from src/xview_compat.c
  list (FILTER MQ_XVIEW_SOURCES EXCLUDE REGEX "notify/linux_select\\.c$")
  # src/xview_qt/: whole-file replacements of XView sources (copies,
  # changes marked "motif-on-qt:"; src/xview_qt/X.c replaces
  # src/xview/lib/X.c) drawing its controls with Qt's style
  file (GLOB_RECURSE MQ_XVIEW_QT_SOURCES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/src/xview_qt ${CMAKE_CURRENT_SOURCE_DIR}/src/xview_qt/*.c)
  foreach (f ${MQ_XVIEW_QT_SOURCES})
    get_filename_component (d ${f} DIRECTORY)
    list (REMOVE_ITEM MQ_XVIEW_SOURCES src/xview/lib/${f})
    list (APPEND MQ_XVIEW_SOURCES src/xview_qt/${f})
    set_property (SOURCE src/xview_qt/${f} APPEND PROPERTY INCLUDE_DIRECTORIES
      ${CMAKE_CURRENT_SOURCE_DIR}/src/xview/lib/${d} ${CMAKE_CURRENT_SOURCE_DIR}/src/xview_qt/libolgx)
  endforeach ()
  # its headers where its install puts them: <xview/...>, <olgx/...>,
  # <pixrect/...>, <xview_private/...>
  set (MQ_XVIEW_INCLUDE ${CMAKE_BINARY_DIR}/xview-include)
  foreach (h ${MQ_XVIEW_HEADERS})
    string (REPLACE "|" ";" h "${h}")
    list (GET h 0 from)
    list (GET h 1 to)
    get_filename_component (n ${from} NAME)
    configure_file (${from} ${MQ_XVIEW_INCLUDE}/${to}/${n} COPYONLY)
  endforeach ()
  # the icons and bitmaps programs include (<images/terminal.icon>)
  foreach (d images bitmaps)
    file (GLOB pics RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/src/xview/${d} ${CMAKE_CURRENT_SOURCE_DIR}/src/xview/${d}/*)
    list (FILTER pics EXCLUDE REGEX "Imakefile$")
    foreach (f ${pics})
      configure_file (src/xview/${d}/${f} ${MQ_XVIEW_INCLUDE}/${d}/${f} COPYONLY)
    endforeach ()
  endforeach ()
  add_library (motif-on-qt-xview STATIC ${MQ_XVIEW_SOURCES} src/xview_compat.c)
  # the defines of the Linux build (Build-LinuxXView.bash, its config);
  # gnu89 and -fcommon: K&R C with globals defined in several files
  target_compile_definitions (motif-on-qt-xview PRIVATE X11R6 NO_CAST_VATOAV _DEFAULT_SOURCE SYSV_WAIT
    _XV_API_BROKEN_64BIT OS_HAS_LOCALE OS_HAS_MMAP OPTIMIZED OPENWINHOME_DEFAULT="/usr")
  # src/xview_port.h: headers glibc brings along and musl does not
  # K&R-era C: pointers passed as integers and the like, which newer
  # compilers (clang 16, GCC 14) reject by default
  set (MQ_XVIEW_CFLAGS -w -std=gnu89 -fcommon -Wno-error=int-conversion
    -Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration
    -Wno-error=implicit-int -Wno-error=return-type)
  if (CMAKE_C_COMPILER_ID MATCHES "Clang")
    list (APPEND MQ_XVIEW_CFLAGS -Wno-error=incompatible-function-pointer-types)
  endif ()
  # XView declares C library functions itself ("char *strcat ();"), which
  # fortified headers built on clang's overloadable functions (Chimera's)
  # refuse: no fortify for XView's sources
  list (APPEND MQ_XVIEW_CFLAGS -U_FORTIFY_SOURCE)
  target_compile_options (motif-on-qt-xview PRIVATE ${MQ_XVIEW_CFLAGS} -include ${CMAKE_CURRENT_SOURCE_DIR}/src/xview_port.h)
  target_include_directories (motif-on-qt-xview PRIVATE ${MQ_XVIEW_INCLUDE} ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/xview ${TIRPC_INCLUDE_DIRS})
  # each source finds its directory's private headers ("foo_impl.h")
  foreach (f ${MQ_XVIEW_SOURCES})
    get_filename_component (d ${CMAKE_CURRENT_SOURCE_DIR}/${f} DIRECTORY)
    set_property (SOURCE ${f} APPEND PROPERTY INCLUDE_DIRECTORIES ${d})
  endforeach ()
  # all but the notifier's read(): its own declaration clashes with glibc's
  # under _GNU_SOURCE (which gives the others fd_set's fds_bits)
  set (MQ_XVIEW_GNU ${MQ_XVIEW_SOURCES})
  list (FILTER MQ_XVIEW_GNU EXCLUDE REGEX "notify/ndet_read\\.c$")
  set_property (SOURCE ${MQ_XVIEW_GNU} APPEND PROPERTY COMPILE_DEFINITIONS _GNU_SOURCE)
  # the notifier's read, select and fcntl under other names: the program's
  # are in src/xview_compat.c, which keeps other threads out of them
  set_property (SOURCE src/xview/lib/libxview/notify/ndet_read.c APPEND PROPERTY COMPILE_DEFINITIONS read=mq_xv_notifier_read)
  set_property (SOURCE src/xview/lib/libxview/notify/ndetselect.c APPEND PROPERTY COMPILE_DEFINITIONS select=mq_xv_notifier_select)
  set_property (SOURCE src/xview/lib/libxview/notify/ndet_fcntl.c APPEND PROPERTY COMPILE_DEFINITIONS fcntl=mq_xv_notifier_fcntl)
  set_target_properties (motif-on-qt-xview PROPERTIES POSITION_INDEPENDENT_CODE ON
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif ()

# The library is static: programs resolve every X/Xt/Motif symbol when they
# are linked, nothing is looked up at run time, and nothing is exported from
# the finished program (hidden visibility), so the system libX11 that Qt's
# own X11 support loads never meets these symbols. Qt stays a shared
# library, as for any Qt program.
include (GNUInstallDirs)
# the OPEN LOOK glyph and cursor fonts (BDF), built into the library: XView
# programs then need no font files at run time
set (MQ_BDF_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/xview/fonts/bdf/misc)
file (GLOB MQ_BDF_FILES ${MQ_BDF_SRC}/*.bdf ${MQ_BDF_SRC}/fonts.alias)
add_custom_command (OUTPUT ${CMAKE_BINARY_DIR}/generated/xfont_bdf_builtin.inc
  COMMAND ${CMAKE_COMMAND} -DDIR=${MQ_BDF_SRC} -DOUT=${CMAKE_BINARY_DIR}/generated/xfont_bdf_builtin.inc
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_bdf.cmake
  DEPENDS ${MQ_BDF_FILES} tools/embed_bdf.cmake)
set_property (SOURCE src/xfont_bdf.cpp APPEND PROPERTY OBJECT_DEPENDS ${CMAKE_BINARY_DIR}/generated/xfont_bdf_builtin.inc)
set_property (SOURCE src/xfont_bdf.cpp APPEND PROPERTY INCLUDE_DIRECTORIES ${CMAKE_BINARY_DIR}/generated)
add_library (motif-on-qt STATIC ${MQ_SOURCES})
target_include_directories (motif-on-qt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include PRIVATE src)
target_compile_options (motif-on-qt PRIVATE ${MQ_WARNINGS})
target_link_libraries (motif-on-qt PUBLIC ${QT_WIDGETS})
if (MQ_XFT)
  target_include_directories (motif-on-qt PUBLIC ${MQ_FC_INCLUDE_DIRS})
  target_link_libraries (motif-on-qt PUBLIC ${MQ_FC_LINK_LIBRARIES})
endif ()
set_target_properties (motif-on-qt PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON
  ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Optional shared build (exports only the C API, in its own symbol version,
# and forwards foreign displays to the system libX11; see src/motif-on-qt.map)
option (MQ_BUILD_SHARED "Also build libmotif-on-qt.so" OFF)
if (MQ_BUILD_SHARED)
  add_library (motif-on-qt-shared SHARED ${MQ_SOURCES})
  target_include_directories (motif-on-qt-shared PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include PRIVATE src)
  target_compile_options (motif-on-qt-shared PRIVATE ${MQ_WARNINGS})
  target_link_libraries (motif-on-qt-shared PUBLIC ${QT_WIDGETS})
  if (MQ_XFT)
    target_include_directories (motif-on-qt-shared PUBLIC ${MQ_FC_INCLUDE_DIRS})
    target_link_libraries (motif-on-qt-shared PUBLIC ${MQ_FC_LINK_LIBRARIES})
  endif ()
  target_link_options (motif-on-qt-shared PRIVATE -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/motif-on-qt.map -Wl,-Bsymbolic-functions)
  set_target_properties (motif-on-qt-shared PROPERTIES OUTPUT_NAME motif-on-qt VERSION ${PROJECT_VERSION} SOVERSION 0
    LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/motif-on-qt.map LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/shared)
endif ()

include (GNUInstallDirs)

# Drop-in link names: lib/libXm.so, libXt.so, libX11.so ... are GNU ld
# scripts that pull in the archive and its Qt dependencies, so Makefiles that
# say -lXm -lXt -lX11 work unchanged with -L<libdir>. pkg-config files for
# x11, xt and friends point configure scripts at the same place.
set (MQ_LINK_NAMES Xm Xt X11 Xext Xmu Xmuu Xpm Xaw Xaw7 ICE SM Mrm forms)
set (MQ_XVIEW_LINK_NAMES xview olgx)
set (MQ_INSTALL_LIBDIR ${CMAKE_INSTALL_FULL_LIBDIR}/motif-on-qt)
set (MQ_INSTALL_INCLUDEDIR ${CMAKE_INSTALL_FULL_INCLUDEDIR}/motif-on-qt)
set (MQ_INSTALL_DATADIR ${CMAKE_INSTALL_FULL_DATADIR}/motif-on-qt)
set (MQ_QT_LIBS "-lQt6Widgets -lQt6Gui -lQt6Core")
# The C++ runtime the link scripts name for C programs: libstdc++, or
# LLVM's libc++ where that is the system's (Chimera, the BSDs ...)
include (CheckCXXSourceCompiles)
check_cxx_source_compiles ("#include <version>
#ifndef _LIBCPP_VERSION
#error not libc++
#endif
int main () { return 0; }" MQ_LIBCXX)
if (MQ_LIBCXX)
  set (MQ_CXX_RUNTIME "-lc++")
else ()
  set (MQ_CXX_RUNTIME "-lstdc++")
endif ()
function (mq_link_script file archive qtlibs)
  file (GENERATE OUTPUT ${file} CONTENT
"/* GNU ld script: Motif on Qt (the X11, Xt and Motif APIs on Qt 6). */
GROUP ( ${archive} )
INPUT ( ${qtlibs} ${MQ_CXX_RUNTIME} -lm -ldl ${ARGN} )
")
endfunction ()
function (mq_pc_files dir libdir includedir)
  foreach (pc "x11|X11|1.8.7|-lX11" "xt|Xt|1.3.0|-lXt -lX11" "xext|Xext|1.3.6|-lXext" "xmu|Xmu|1.1.3|-lXmu -lXt -lX11"
               "xpm|Xpm|3.5.20|-lXpm" "xaw7|Xaw|1.0.16|-lXaw7 -lXmu -lXt -lX11"
               "xmuu|Xmuu|1.1.3|-lXmuu" "ice|ICE|1.0.10|-lICE" "sm|SM|1.2.3|-lSM" "motif|Motif|2.3.8|-lXm -lXt -lX11"
               "motif-on-qt|Motif on Qt|${PROJECT_VERSION}|-lXm -lXt -lX11")
    string (REPLACE "|" ";" f "${pc}")
    list (GET f 0 name)
    list (GET f 1 desc)
    list (GET f 2 version)
    list (GET f 3 libs)
    file (WRITE ${dir}/${name}.pc
"libdir=${libdir}
includedir=${includedir}

Name: ${desc}
Description: ${desc} API provided by Motif on Qt
Version: ${version}
Cflags: -I\${includedir}
Libs: -L\${libdir} ${libs}
")
  endforeach ()
  if (MQ_XFT)
    foreach (pc "xft|Xft|2.3.6|-lXft|fontconfig freetype2" "xrender|Xrender|0.9.11|-lXrender|x11")
      string (REPLACE "|" ";" f "${pc}")
      list (GET f 0 name)
      list (GET f 1 desc)
      list (GET f 2 version)
      list (GET f 3 libs)
      list (GET f 4 req)
      file (WRITE ${dir}/${name}.pc
"libdir=${libdir}
includedir=${includedir}

Name: ${desc}
Description: ${desc} API provided by Motif on Qt
Version: ${version}
Requires: ${req}
Cflags: -I\${includedir}
Libs: -L\${libdir} ${libs}
")
    endforeach ()
  endif ()
endfunction ()

# build tree: absolute paths to this build and to the Qt it was built with
set (MQ_BUILD_QT "$<TARGET_LINKER_FILE:Qt6::Widgets> $<TARGET_LINKER_FILE:Qt6::Gui> $<TARGET_LINKER_FILE:Qt6::Core>")
foreach (n ${MQ_LINK_NAMES})
  mq_link_script (${CMAKE_BINARY_DIR}/lib/lib${n}.so ${CMAKE_BINARY_DIR}/lib/libmotif-on-qt.a "${MQ_BUILD_QT}")
endforeach ()
if (MQ_XFT)
  mq_link_script (${CMAKE_BINARY_DIR}/lib/libXft.so ${CMAKE_BINARY_DIR}/lib/libmotif-on-qt.a "${MQ_BUILD_QT}" -lfontconfig)
  mq_link_script (${CMAKE_BINARY_DIR}/lib/libXrender.so ${CMAKE_BINARY_DIR}/lib/libmotif-on-qt.a "${MQ_BUILD_QT}")
endif ()
if (MQ_BUILD_XVIEW)
  foreach (n ${MQ_XVIEW_LINK_NAMES})
    mq_link_script (${CMAKE_BINARY_DIR}/lib/lib${n}.so "${CMAKE_BINARY_DIR}/lib/libmotif-on-qt-xview.a ${CMAKE_BINARY_DIR}/lib/libmotif-on-qt.a"
      "${MQ_BUILD_QT}" -ltirpc)
  endforeach ()
endif ()
mq_pc_files (${CMAKE_BINARY_DIR}/lib/pkgconfig ${CMAKE_BINARY_DIR}/lib ${CMAKE_CURRENT_SOURCE_DIR}/include)

# installed: /usr/lib/motif-on-qt/{libmotif-on-qt.a, libXm.so ..., pkgconfig/}
set (MQ_STAGE ${CMAKE_BINARY_DIR}/install-files)
foreach (n ${MQ_LINK_NAMES})
  mq_link_script (${MQ_STAGE}/lib${n}.so ${MQ_INSTALL_LIBDIR}/libmotif-on-qt.a "${MQ_QT_LIBS}")
endforeach ()
if (MQ_XFT)
  mq_link_script (${MQ_STAGE}/libXft.so ${MQ_INSTALL_LIBDIR}/libmotif-on-qt.a "${MQ_QT_LIBS}" -lfontconfig)
  mq_link_script (${MQ_STAGE}/libXrender.so ${MQ_INSTALL_LIBDIR}/libmotif-on-qt.a "${MQ_QT_LIBS}")
  install (FILES ${MQ_STAGE}/libXft.so ${MQ_STAGE}/libXrender.so DESTINATION ${MQ_INSTALL_LIBDIR})
endif ()
if (MQ_BUILD_XVIEW)
  foreach (n ${MQ_XVIEW_LINK_NAMES})
    mq_link_script (${MQ_STAGE}/lib${n}.so "${MQ_INSTALL_LIBDIR}/libmotif-on-qt-xview.a ${MQ_INSTALL_LIBDIR}/libmotif-on-qt.a"
      "${MQ_QT_LIBS}" -ltirpc)
  endforeach ()
endif ()
mq_pc_files (${MQ_STAGE}/pkgconfig ${MQ_INSTALL_LIBDIR} ${MQ_INSTALL_INCLUDEDIR})
set (MQ_LIBDIR ${MQ_INSTALL_LIBDIR})
set (MQ_INCLUDEDIR ${MQ_INSTALL_INCLUDEDIR})
set (MQ_EXTRA_CPPFLAGS "")
if (MQ_BUILD_XVIEW)
  foreach (d ${TIRPC_INCLUDE_DIRS})
    string (APPEND MQ_EXTRA_CPPFLAGS " -I${d}")
  endforeach ()
endif ()
configure_file (tools/motif-on-qt-env.in ${MQ_STAGE}/motif-on-qt-env @ONLY)
set (MQ_LIBDIR ${CMAKE_BINARY_DIR}/lib)
set (MQ_INCLUDEDIR ${CMAKE_CURRENT_SOURCE_DIR}/include)
if (MQ_BUILD_XVIEW)   # the build tree: XView's headers where its install would put them
  set (MQ_EXTRA_CPPFLAGS " -I${MQ_XVIEW_INCLUDE}${MQ_EXTRA_CPPFLAGS}")
endif ()
configure_file (tools/motif-on-qt-env.in ${CMAKE_BINARY_DIR}/motif-on-qt-env @ONLY
  FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# fdesign, XForms' form designer (unmodified, src/fdesign/): programs' builds
# run "fdesign -convert x.fd" to turn their forms into C. Installed in our
# libdir's bin/ (motif-on-qt-env puts it on PATH), apart from a system
# XForms' fdesign. -fcommon: its sources define globals in several files,
# as C compilers allowed before GCC 10
option (MQ_BUILD_FDESIGN "Build XForms' fdesign" ON)
if (MQ_BUILD_FDESIGN)
  file (GLOB MQ_FDESIGN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/fdesign/*.c)
  add_executable (fdesign ${MQ_FDESIGN_SOURCES})
  # its generated form headers include "../lib/include/forms.h", XForms'
  # source tree layout: our header, placed so
  file (MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/xforms-tree/fdesign)
  configure_file (include/forms.h ${CMAKE_BINARY_DIR}/xforms-tree/lib/include/forms.h COPYONLY)
  target_include_directories (fdesign PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/fdesign ${CMAKE_CURRENT_SOURCE_DIR}/src/fdesign/xpm
    ${CMAKE_CURRENT_SOURCE_DIR}/src/xforms ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR}/xforms-tree/fdesign)
  target_compile_options (fdesign PRIVATE -w -fcommon -DHAVE_CONFIG_H)
  target_link_libraries (fdesign PRIVATE motif-on-qt m)
  set_target_properties (fdesign PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/bin)
  install (TARGETS fdesign RUNTIME DESTINATION ${MQ_INSTALL_LIBDIR}/bin)
  install (FILES src/fdesign/fdesign.man DESTINATION ${CMAKE_INSTALL_MANDIR}/man1 RENAME fdesign-motif-on-qt.1)
endif ()

# Example and test programs: unmodified Motif sources
option (MQ_BUILD_EXAMPLES "Build the example Motif programs" ON)
if (MQ_BUILD_EXAMPLES AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/examples/CMakeLists.txt)
  enable_testing ()
  add_subdirectory (examples)
endif ()

install (TARGETS motif-on-qt ARCHIVE DESTINATION ${MQ_INSTALL_LIBDIR})
foreach (n ${MQ_LINK_NAMES})
  install (FILES ${MQ_STAGE}/lib${n}.so DESTINATION ${MQ_INSTALL_LIBDIR})
endforeach ()
install (DIRECTORY ${MQ_STAGE}/pkgconfig DESTINATION ${MQ_INSTALL_LIBDIR})
install (FILES ${MQ_STAGE}/pkgconfig/motif-on-qt.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
install (DIRECTORY include/ DESTINATION ${MQ_INSTALL_INCLUDEDIR})
if (MQ_BUILD_XVIEW)
  install (TARGETS motif-on-qt-xview ARCHIVE DESTINATION ${MQ_INSTALL_LIBDIR})
  foreach (n ${MQ_XVIEW_LINK_NAMES})
    install (FILES ${MQ_STAGE}/lib${n}.so DESTINATION ${MQ_INSTALL_LIBDIR})
  endforeach ()
  install (DIRECTORY ${MQ_XVIEW_INCLUDE}/ DESTINATION ${MQ_INSTALL_INCLUDEDIR})
  install (FILES src/xview/LEGAL_NOTICE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/motif-on-qt RENAME LEGAL_NOTICE.xview)
endif ()
# XView's own clients (src/xview/clients), built as their Imakefiles do and
# installed as programs; off by default (the library is a build dependency,
# these run): distributions package them on their own
option (MQ_BUILD_XVIEW_CLIENTS "Build and install XView's clients (clock, textedit, cmdtool, props)" OFF)
if (MQ_BUILD_XVIEW AND MQ_BUILD_XVIEW_CLIENTS)
  function (xview_client name defines)
    add_executable (xv-${name} ${ARGN})
    set_target_properties (xv-${name} PROPERTIES OUTPUT_NAME ${name} LINKER_LANGUAGE C
      RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/xview-clients
      LINK_DEPENDS "${CMAKE_BINARY_DIR}/lib/libmotif-on-qt.a;${CMAKE_BINARY_DIR}/lib/libmotif-on-qt-xview.a")
    target_include_directories (xv-${name} PRIVATE ${MQ_XVIEW_INCLUDE} ${TIRPC_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options (xv-${name} PRIVATE ${MQ_XVIEW_CFLAGS})
    target_compile_definitions (xv-${name} PRIVATE ${defines})
    add_dependencies (xv-${name} motif-on-qt motif-on-qt-xview)
    target_link_options (xv-${name} PRIVATE -L${CMAKE_BINARY_DIR}/lib)
    target_link_libraries (xv-${name} PRIVATE xview olgx X11 m)
    install (TARGETS xv-${name} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endfunction ()
  set (c ${CMAKE_CURRENT_SOURCE_DIR}/src/xview/clients)
  xview_client (clock "STANDALONE;NO_LIB_DESKSET" ${c}/clock/clock.c)
  xview_client (textedit "STANDALONE" ${c}/textedit/textedit.c)
  target_include_directories (xv-textedit PRIVATE ${c}/textedit)
  xview_client (cmdtool "STANDALONE" ${c}/cmdtool/cmdtool.c)
  xview_client (props "STANDALONE" ${c}/props/props.c ${c}/props/color_props.c
    ${c}/props/color.c ${c}/props/l10n_props.c ${c}/props/l10n_read.c)
  target_include_directories (xv-props PRIVATE ${c}/props)
  # shelltool is cmdtool under another name, as the Imakefile links it
  install (CODE "file (CREATE_LINK cmdtool \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/shelltool\" SYMBOLIC)")
  foreach (m clock/clock textedit/textedit cmdtool/cmdtool cmdtool/shelltool props/props)
    get_filename_component (b ${m} NAME)
    install (FILES ${c}/${m}.man DESTINATION ${CMAKE_INSTALL_MANDIR}/man1 RENAME ${b}.1)
  endforeach ()
endif ()
if (MQ_BUILD_XVIEW)
  # XView's help texts (the Help key) and the text and terminal windows'
  # menu and key files, where its Linux build looks for them
  set (s src/xview/misc/support)
  install (FILES ${s}/xview.info ${s}/textsw.info ${s}/ttysw.info ${s}/clock.info
    ${s}/props.info ${s}/textedit.info DESTINATION ${CMAKE_INSTALL_DATADIR}/openwin/help)
  install (FILES ${s}/text_extras_menu ${s}/ttyswrc DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/X11/xview)
endif ()
install (PROGRAMS ${MQ_STAGE}/motif-on-qt-env DESTINATION ${CMAKE_INSTALL_BINDIR})
install (FILES README.md LICENSE.LGPL DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/motif-on-qt)
