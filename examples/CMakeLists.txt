# Unmodified Motif programs (from the Motif 2.3.8 demos, LGPL) built the way
# their own Makefiles would: plain C, the genuine headers, -lXm -lXt -lX11.
set (MQ_LIBDIR ${CMAKE_BINARY_DIR}/lib)

function (motif_program name)
  add_executable (${name} ${ARGN})
  set_target_properties (${name} PROPERTIES LINKER_LANGUAGE C)
  target_include_directories (${name} PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR})
  # gnu17: Motif-era code uses unprototyped functions, which C23 (GCC 15's
  # default) reads as taking no arguments
  target_compile_options (${name} PRIVATE -w -std=gnu17)
  add_dependencies (${name} motif-on-qt)
  set_target_properties (${name} PROPERTIES LINK_DEPENDS ${MQ_LIBDIR}/libmotif-on-qt.a)   # the link scripts hide this
  target_link_options (${name} PRIVATE -L${MQ_LIBDIR})
  target_link_libraries (${name} PRIVATE Xm Xt X11 m)   # the lib/lib*.so link scripts
  add_test (NAME ${name} COMMAND ${name})
  set_tests_properties (${name} PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=500;XAPPLRESDIR=${CMAKE_CURRENT_SOURCE_DIR}/"
    TIMEOUT 30)
endfunction ()

motif_program (tooltips tooltips.c)
motif_program (setdate setdate.c)
motif_program (earth earth.c)


motif_program (autopopups autopopups.c)

# Regression tests (our own small programs)
motif_program (formchain ${CMAKE_SOURCE_DIR}/tests/formchain.c)
motif_program (athena ${CMAKE_SOURCE_DIR}/tests/athena.c)
target_link_libraries (athena PRIVATE Xaw7 Xmu Xpm)
motif_program (inputmethod ${CMAKE_SOURCE_DIR}/tests/inputmethod.c)
target_link_libraries (inputmethod PRIVATE Xaw7 Xmu)
# its own check exits at 1.5 s, after the scripted commits
set_tests_properties (inputmethod PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=10000")
motif_program (grace ${CMAKE_SOURCE_DIR}/tests/grace.c)
set_tests_properties (grace PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=10000")
motif_program (xawfaces ${CMAKE_SOURCE_DIR}/tests/xawfaces.c)
target_link_libraries (xawfaces PRIVATE Xaw7 Xmu)
set_tests_properties (xawfaces PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=10000")
motif_program (xawtext ${CMAKE_SOURCE_DIR}/tests/xawtext.c)
target_link_libraries (xawtext PRIVATE Xaw7 Xmu)
set_tests_properties (xawtext PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
motif_program (xawlist ${CMAKE_SOURCE_DIR}/tests/xawlist.c)
target_link_libraries (xawlist PRIVATE Xaw7 Xmu)
set_tests_properties (xawlist PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
motif_program (xawpaned ${CMAKE_SOURCE_DIR}/tests/xawpaned.c)
target_link_libraries (xawpaned PRIVATE Xaw7 Xmu)
set_tests_properties (xawpaned PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=10000")
motif_program (xlib_test ${CMAKE_SOURCE_DIR}/tests/xlib.c)
set_tests_properties (xlib_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
motif_program (qtdialogs_test ${CMAKE_SOURCE_DIR}/tests/qtdialogs.c)
set (QD_DIR "${CMAKE_BINARY_DIR}/qtdialogs-dir")
file (MAKE_DIRECTORY "${QD_DIR}")
file (TOUCH "${QD_DIR}/a.txt" "${QD_DIR}/b.txt")
set_tests_properties (qtdialogs_test PROPERTIES TIMEOUT 30 ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QTDIALOGS_DIR=${QD_DIR};MOTIFQT_SCRIPT=wait 500\\;file b.txt\\;wait 400\\;file \"a.txt\" \"b.txt\"\\;wait 400\\;file new.dat\\;wait 400\\;file other.dat\\;wait 400\\;file\\;wait 400\\;dialog don't save\\;wait 400\\;dialog\\;wait 400\\;dialog Ada Lovelace\\;wait 400\\;dialog\\;wait 400\\;dialog #123456\\;wait 400\\;dialog DejaVu Sans Mono,14,bold,italic")
motif_program (qtmenus_test ${CMAKE_SOURCE_DIR}/tests/qtmenus.c)
set_tests_properties (qtmenus_test PROPERTIES TIMEOUT 30 ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;MOTIFQT_SCRIPT=wait 500\\;popup cut\\;wait 300\\;popup Insert/Date\\;wait 300\\;popup\\;wait 300\\;key Left\\;wait 300\\;pointer 60 10")
motif_program (qttooltips_test ${CMAKE_SOURCE_DIR}/tests/qttooltips.c)
set_tests_properties (qttooltips_test PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
motif_program (qtwidgets_test ${CMAKE_SOURCE_DIR}/tests/qtwidgets.c)
set_tests_properties (qtwidgets_test PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
motif_program (qtstyle_test ${CMAKE_SOURCE_DIR}/tests/qtstyle.c)
set_tests_properties (qtstyle_test PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if (MQ_XFT)
  motif_program (xft_test ${CMAKE_SOURCE_DIR}/tests/xft.c)
  target_include_directories (xft_test PRIVATE ${MQ_FC_INCLUDE_DIRS})
  target_link_libraries (xft_test PRIVATE Xft)
  set_tests_properties (xft_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
endif ()

# XView and XForms programs, linked the way their Makefiles do
motif_program (xforms_hello ${CMAKE_SOURCE_DIR}/examples/xforms_hello.c)
if (MQ_BUILD_XVIEW)
  # XView programs are K&R-era C and include <xview/...> from its install
  motif_program (xview_test ${CMAKE_SOURCE_DIR}/tests/xview.c)
  target_include_directories (xview_test PRIVATE ${CMAKE_BINARY_DIR}/xview-include ${TIRPC_INCLUDE_DIRS})
  target_link_libraries (xview_test PRIVATE xview olgx)
  add_dependencies (xview_test motif-on-qt-xview)
  set_tests_properties (xview_test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=20000;MOTIFQT_SCRIPT=wait 500\\;click Quit"
    TIMEOUT 10)
  # text items as Qt line edits (src/xview_qt/libxview/panel/p_txt.c)
  motif_program (xviewtext_test ${CMAKE_SOURCE_DIR}/tests/xviewtext.c)
  target_include_directories (xviewtext_test PRIVATE ${CMAKE_BINARY_DIR}/xview-include ${TIRPC_INCLUDE_DIRS})
  target_link_libraries (xviewtext_test PRIVATE xview olgx)
  add_dependencies (xviewtext_test motif-on-qt-xview)
  set_tests_properties (xviewtext_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
  # text subwindows as Qt plain text edits (src/xview_qt/libxview/textsw/txt_qt.c)
  motif_program (xviewtextsw_test ${CMAKE_SOURCE_DIR}/tests/xviewtextsw.c)
  target_include_directories (xviewtextsw_test PRIVATE ${CMAKE_BINARY_DIR}/xview-include ${TIRPC_INCLUDE_DIRS})
  target_link_libraries (xviewtextsw_test PRIVATE xview olgx)
  add_dependencies (xviewtextsw_test motif-on-qt-xview)
  set_tests_properties (xviewtextsw_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
  motif_program (xviewnotice_test ${CMAKE_SOURCE_DIR}/tests/xviewnotice.c)
  target_include_directories (xviewnotice_test PRIVATE ${CMAKE_BINARY_DIR}/xview-include ${TIRPC_INCLUDE_DIRS})
  target_link_libraries (xviewnotice_test PRIVATE xview olgx)
  add_dependencies (xviewnotice_test motif-on-qt-xview)
  set_tests_properties (xviewnotice_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
  motif_program (xviewfilechooser_test ${CMAKE_SOURCE_DIR}/tests/xviewfilechooser.c)
  target_include_directories (xviewfilechooser_test PRIVATE ${CMAKE_BINARY_DIR}/xview-include ${TIRPC_INCLUDE_DIRS})
  target_link_libraries (xviewfilechooser_test PRIVATE xview olgx)
  add_dependencies (xviewfilechooser_test motif-on-qt-xview)
  set_tests_properties (xviewfilechooser_test PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
endif ()
target_link_libraries (xforms_hello PRIVATE forms)
# XForms' popups and goodies on Qt's menus and dialogs (src/xforms_qt/)
motif_program (xformsqt_test ${CMAKE_SOURCE_DIR}/tests/xformsqt.c)
target_link_libraries (xformsqt_test PRIVATE forms)
set_tests_properties (xformsqt_test PROPERTIES TIMEOUT 30 ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;MOTIFQT_SCRIPT=wait 500\\;dialog Yes\\;wait 300\\;popup Gamma\\;wait 300\\;popup Beta/Two\\;wait 300\\;popup Alpha\\;wait 300\\;popup Second\\;wait 300\\;dialog Ada\\;wait 300\\;dialog Two\\;wait 300\\;file /etc/hosts")
# XForms' input objects as Qt line edits (src/xforms_qt/input.c)
motif_program (xformsinput_test ${CMAKE_SOURCE_DIR}/tests/xformsinput.c)
target_link_libraries (xformsinput_test PRIVATE forms)
set_tests_properties (xformsinput_test PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
motif_program (xformsbrowser_test ${CMAKE_SOURCE_DIR}/tests/xformsbrowser.c)
target_link_libraries (xformsbrowser_test PRIVATE forms)
set_tests_properties (xformsbrowser_test PROPERTIES TIMEOUT 30 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# a scripted click on Quit must end them through their own callbacks
# (notify_stop, fl_finish): the auto-quit comes after the test's timeout
foreach (t xforms_hello)
  set_tests_properties (${t} PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;MOTIFQT_AUTOQUIT=20000;MOTIFQT_SCRIPT=wait 300\\;click Quit"
    TIMEOUT 10)
endforeach ()

# The headers compile as C++17 (C++ Motif programs such as xpdf)
add_executable (cxx-headers ${CMAKE_SOURCE_DIR}/tests/cxx-headers.cpp)
target_include_directories (cxx-headers PRIVATE ${CMAKE_SOURCE_DIR}/include)
set_target_properties (cxx-headers PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_compile_options (cxx-headers PRIVATE -Werror=register)
target_link_libraries (cxx-headers PRIVATE motif-on-qt)
