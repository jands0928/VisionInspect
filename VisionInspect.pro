#-------------------------------------------------
# VisionInspect —— 基于 Qt + OpenCV 的零件视觉检测系统
#   阶段一：工程骨架 + 图像与标定页
#     （图像/摄像头、像素当量标定、棋盘格相机标定与畸变校正）
#   后续：几何测量、表面缺陷检测、检测记录
#-------------------------------------------------

QT       += core gui widgets sql
CONFIG   += c++17
TARGET    = VisionInspect
TEMPLATE  = app

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    imagecanvas.cpp \
    calibpage.cpp \
    measurepage.cpp \
    defectpage.cpp \
    defectdetector.cpp \
    inspectiondb.cpp \
    recordspage.cpp \

HEADERS += \
    mainwindow.h \
    cvutils.h \
    imagecanvas.h \
    calibpage.h \
    measurepage.h \
    defectpage.h \
    defectdetector.h \
    inspectiondb.h \
    recordspage.h

FORMS += \
    mainwindow.ui \
    calibpage.ui \
    measurepage.ui \
    defectpage.ui \
    recordspage.ui

#---------------- OpenCV 4.5.5 (MinGW x64) ----------------
OPENCV_DIR = D:/study/OpenCV455/OpenCV-MinGW-Build-OpenCV-4.5.5-x64
OPENCV_INC = $$OPENCV_DIR/include
OPENCV_LIB = $$OPENCV_DIR/x64/mingw/lib
OPENCV_BIN = $$OPENCV_DIR/x64/mingw/bin

INCLUDEPATH += $$OPENCV_INC
DEPENDPATH  += $$OPENCV_INC

# 阶段一用到的模块：
#   core      Mat
#   imgproc   灰度/滤波/阈值/形态学（后面阶段也用）
#   imgcodecs imread/imdecode/imencode
#   videoio   摄像头
#   calib3d   相机标定 calibrateCamera / undistort / 轮廓相关
#   （calib3d 运行期还依赖 features2d、flann，DLL 一并拷贝）
LIBS += -L$$OPENCV_LIB \
        -lopencv_core455 \
        -lopencv_imgproc455 \
        -lopencv_imgcodecs455 \
        -lopencv_videoio455 \
        -lopencv_calib3d455

# 可执行文件输出到 $$OUT_PWD/bin，并把所需 OpenCV DLL 拷到旁边
win32 {
    DESTDIR = $$OUT_PWD/bin

    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_core455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_imgproc455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_imgcodecs455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_videoio455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_calib3d455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_features2d455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\libopencv_flann455.dll\" \"$$shell_path($$DESTDIR)\" $$escape_expand(\\n\\t)
    QMAKE_POST_LINK += $$QMAKE_COPY \"$$shell_path($$OPENCV_BIN)\\opencv_videoio_ffmpeg455_64.dll\" \"$$shell_path($$DESTDIR)\"
}
