#ifndef CVUTILS_H
#define CVUTILS_H

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <opencv2/opencv.hpp>

// VisionInspect 各页共用的小工具
namespace cvutils {

// Mat -> QImage（深拷贝，脱离 Mat 生命周期）
inline QImage matToQImage(const cv::Mat &mat)
{
    if (mat.empty()) {
        return QImage();
    }
    switch (mat.type()) {
    case CV_8UC1: {
        QImage img(mat.data, mat.cols, mat.rows, int(mat.step), QImage::Format_Grayscale8);
        return img.copy();
    }
    case CV_8UC3: {
        QImage img(mat.data, mat.cols, mat.rows, int(mat.step), QImage::Format_BGR888);
        return img.copy();
    }
    case CV_8UC4: {
        cv::Mat rgba;
        cv::cvtColor(mat, rgba, cv::COLOR_BGRA2RGBA);
        QImage img(rgba.data, rgba.cols, rgba.rows, int(rgba.step), QImage::Format_RGBA8888);
        return img.copy();
    }
    default: {
        cv::Mat bgr;
        mat.convertTo(bgr, CV_8U);
        if (bgr.channels() == 1) {
            cv::cvtColor(bgr, bgr, cv::COLOR_GRAY2BGR);
        }
        QImage img(bgr.data, bgr.cols, bgr.rows, int(bgr.step), QImage::Format_BGR888);
        return img.copy();
    }
    }
}

// 读取图片（支持中文路径：QFile 读字节 + imdecode）
inline cv::Mat imreadUnicode(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "打开文件失败:" << path << file.errorString();
        return cv::Mat();
    }
    const QByteArray bytes = file.readAll();
    file.close();
    if (bytes.isEmpty()) {
        return cv::Mat();
    }
    std::vector<uchar> buf(bytes.begin(), bytes.end());
    return cv::imdecode(buf, cv::IMREAD_COLOR);
}

// 保存图片（支持中文路径：imencode + QFile）
inline bool imwriteUnicode(const QString &path, const cv::Mat &mat)
{
    QString ext = QFileInfo(path).suffix().toLower();
    if (ext.isEmpty()) {
        ext = QStringLiteral("png");
    }
    std::vector<uchar> buf;
    if (!cv::imencode("." + ext.toStdString(), mat, buf)) {
        qWarning() << "编码失败:" << path;
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "写入失败:" << path << file.errorString();
        return false;
    }
    file.write(reinterpret_cast<const char *>(buf.data()), qint64(buf.size()));
    file.close();
    return true;
}

} // namespace cvutils

#endif // CVUTILS_H
