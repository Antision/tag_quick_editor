QT       += core gui
QT       += network
# The menu of the secondary button is a .ui file. Use QUiLoader to read from qrc (SC-10) when running.
QT       += uitools
# common/audio (prompt sound) Use QMediaPlayer; without this module, the link will fail
QT       += multimedia
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++20

VERSION = 1.0.0
DEFINES += APP_VERSION=\\\"$$VERSION\\\"

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

CONFIG+=precompile_header
PRECOMPILED_HEADER=src/pch.h
# QMAKE_CXXFLAGS += /MP
LIBS += -luser32
LIBS += -ldwmapi
LIBS += -lgdi32
RC_ICONS = res/icon.ico

# HEIC/HEIF decoding (libheif + libde265, self-contained DLLs, no system HEIF extension).
# common/imageio/imageio.pri consumes HEIF_ROOT; keep the env/fallback convention used by DEDUP_*.
HEIF_ROOT = $$(HEIF_ROOT)
isEmpty(HEIF_ROOT): HEIF_ROOT = F:/libs/libheif
!exists($$HEIF_ROOT): HEIF_ROOT = D:/libs/libheif
DEFINES += QT_STATICPLUGIN

# Public code base (shared with gallery_info, independent warehouse, git submodule -> ../common)
include($$PWD/common/common.pri)

# Deduplication window (common/dedup, S10). The library path is an absolute path on the build machine, so it is given by the consumer;
# The module itself only requires OpenCV and libjpeg-turbo (ffmpeg is not in this module).
# Original build machine uses F:/libs; other machines can set the env vars or
# fall back to the D:/libs layout. Keep the old default so neither breaks.
DEDUP_OPENCV_ROOT = $$(DEDUP_OPENCV_ROOT)
isEmpty(DEDUP_OPENCV_ROOT): DEDUP_OPENCV_ROOT = F:/libs/opencv
!exists($$DEDUP_OPENCV_ROOT): DEDUP_OPENCV_ROOT = D:/libs/opencv
DEDUP_JPEG_ROOT = $$(DEDUP_JPEG_ROOT)
isEmpty(DEDUP_JPEG_ROOT): DEDUP_JPEG_ROOT = F:/libs/libjpeg-turbo64
!exists($$DEDUP_JPEG_ROOT): DEDUP_JPEG_ROOT = D:/libs/libjpeg-turbo64
include($$PWD/common/dedup/dedup.pri)
SOURCES += \
    src/colorpicker.cpp \
    src/connectivityoverlay.cpp \
    src/ctag.cpp \
    src/litemessage.cpp \
    src/picturepathpreview.cpp \
    src/linkgeometry.cpp \
    src/mergelevelslider.cpp \
    src/mergefileops.cpp \
    src/mergepairwindow.cpp \
    src/mergeplan.cpp \
    src/mergesession.cpp \
    src/func.cpp \
    src/main.cpp \
    src/mainwindow.cpp \
    src/numberpad.cpp \
    src/picturefilecaptionsource.cpp \
    src/prefix_priority.cpp \
    src/provenancepopup.cpp \
    src/secondarybutton.cpp \
    src/secondarycaption.cpp \
    src/secondarymenu.cpp \
    src/testyle.cpp \
    src/suggestionsource.cpp \
    src/danbooruclient.cpp \
    src/wikieditorpage.cpp \
    src/wikiservice.cpp \
    src/wikistore.cpp \
    src/wikitext.cpp \
    src/wikiwindow.cpp \
    src/tagviewhost.cpp \
    src/decorationeditorpage.cpp \
    src/autoeditorpage.cpp \
    src/settingsdialog.cpp \
    src/decorationcontrol.cpp \
    src/teeditor.cpp \
    src/teeditor_derive.cpp \
    src/teeditorcontrol.cpp \
    src/teeditorlist.cpp \
    src/teeditorlistpageview.cpp \
    src/teimagewidget.cpp \
    src/tepicturefile.cpp \
    src/tepicturelistview.cpp \
    src/tereftaglistwidget.cpp \
    src/teselectiontaglist.cpp \
    src/tesignalwidget.cpp \
    src/tetag.cpp \
    src/tetagdisplaywidget.cpp \
    src/tetaglistwidget.cpp \
    src/trojan.cpp \
    src/widget_pool.cpp

HEADERS += \
    src/colorpicker.h \
    src/clothesbuttons.h \
    src/clothesemoji.h \
    src/connectivityoverlay.h \
    src/ctag.h \
    src/litemessage.h \
    src/linkgeometry.h \
    src/mergelevelslider.h \
    src/mergefileops.h \
    src/mergepairwindow.h \
    src/mergeplan.h \
    src/mergesession.h \
    src/func.h \
    src/mainwindow.h \
    src/pch.h \
    src/numberpad.h \
    src/picturefilecaptionsource.h \
    src/prefix_priority.h \
    src/provenancepopup.h \
    src/picturepathpreview.h \
    src/secondarybutton.h \
    src/secondarycaption.h \
    src/secondarymenu.h \
    src/suggestionsource.h \
    src/danbooruclient.h \
    src/wikieditorpage.h \
    src/wikiservice.h \
    src/wikistore.h \
    src/wikitext.h \
    src/wikiwindow.h \
    src/tagviewhost.h \
    src/decorationeditorpage.h \
    src/autoeditorpage.h \
    src/settingsdialog.h \
    src/decorationcontrol.h \
    src/teeditor.h \
    src/teeditor_derive.h \
    src/teeditorcontrol.h \
    src/teclothescontrol.h \
    src/tefacecontrols.h \
    src/tebodycontrols.h \
    src/tehaircontrols.h \
    src/temisccontrols.h \
    src/teeditorhelpers.h \
    src/teeditorlist.h \
    src/teeditorlistpageview.h \
    src/teimagewidget.h \
    src/tepicturefile.h \
    src/tepicturelistview.h \
    src/tereftaglistwidget.h \
    src/teselectiontaglist.h \
    src/tesignalwidget.h \
    src/testyle.h \
    src/tetag.h \
    src/tetagdisplaywidget.h \
    src/tetaglistwidget.h \
    src/trojan.h \
    src/widget_pool.h \
    src/windows_frame.h

FORMS += \
    src/mainwindow.ui \
    src/settingsdialog.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    LICENSES/licenses.qrc \
    src/res.qrc

DISTFILES +=

win32 {
    # Qt is deployed with exe when running: double-click exe directly to run, no longer relying on PATH injected by Qt Creator
    CONFIG(debug, debug|release) {
        RUNTIME_DST = $$OUT_PWD/debug
    } else {
        RUNTIME_DST = $$OUT_PWD/release
    }
    CONFIG(debug, debug|release) {
        QMAKE_POST_LINK += $$escape_expand(\\n\\t) windeployqt --no-translations --no-compiler-runtime --debug $(DESTDIR_TARGET)
    } else {
        QMAKE_POST_LINK += $$escape_expand(\\n\\t) windeployqt --no-translations --no-compiler-runtime --release $(DESTDIR_TARGET)
    }
    # Runtime of deduplication window (common/dedup): OpenCV and libjpeg-turbo are not part of Qt,
    # windeployqt will not bring it. If one is missing, it will not work when the window is opened.
    OPENCV_BIN = $$DEDUP_OPENCV_ROOT/build/x64/vc16/bin
    JPEG_BIN   = $$DEDUP_JPEG_ROOT/bin
    CONFIG(debug, debug|release) {
        QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY /Y "$$shell_path($$OPENCV_BIN/opencv_world4120d.dll)" "$$shell_path($$RUNTIME_DST)"
    } else {
        QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY /Y "$$shell_path($$OPENCV_BIN/opencv_world4120.dll)" "$$shell_path($$RUNTIME_DST)"
    }
    QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY /Y "$$shell_path($$JPEG_BIN/jpeg62.dll)" "$$shell_path($$RUNTIME_DST)"
    QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY /Y "$$shell_path($$JPEG_BIN/turbojpeg.dll)" "$$shell_path($$RUNTIME_DST)"
    # libheif + HEVC codec DLLs (heif.dll hard-depends on libx265.dll as well).
    HEIF_BIN   = $$HEIF_ROOT/lib
    HEIF_DLLS  = heif.dll libde265.dll libx265.dll
    for(dll, HEIF_DLLS) {
        QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY /Y "$$shell_path($$HEIF_BIN/$$dll)" "$$shell_path($$RUNTIME_DST)"
    }
}
