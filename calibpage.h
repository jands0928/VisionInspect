#ifndef CALIBPAGE_H
#define CALIBPAGE_H

#include <QWidget>
#include <QStringList>
#include <opencv2/opencv.hpp>

QT_BEGIN_NAMESPACE
namespace Ui { class CalibPage; }
QT_END_NAMESPACE

class ImageCanvas;
class QTimer;

// 阶段一：图像与标定页
//   1) 图像来源：打开图片 / 摄像头预览
//   2) 像素当量标定：在图上沿参照物拖一条线 + 输入已知毫米长度 -> px/mm
//   3) 相机标定：多张棋盘格照片 -> 内参矩阵/畸变系数/重投影误差 + 预览去畸变
// 结果保存在 exe 同目录 visioninspect.ini，供后续几何测量页读取
class CalibPage : public QWidget
{
    Q_OBJECT
public:
    // 棋盘格参数（与打印模板一致）
    static constexpr int    kBoardCols   = 10;   // 方格列数
    static constexpr int    kBoardRows   = 14;   // 方格行数
    static constexpr double kSquareMm    = 19.0; // 每格边长 mm

    explicit CalibPage(QWidget *parent = nullptr);
    ~CalibPage();

    // 以下公有方法供 UI 槽调用，也方便自动化测试
    bool loadImageFile(const QString &path, QString *error = nullptr);
    bool applyScale(double pxLen, double knownMm, QString *error = nullptr);
    bool runCalibration(const QStringList &files, QString *message = nullptr);
    // 自动从当前图像的分割轮廓中识别参照物并计算 px/mm（按当前参照长度 knownMm 判定圆/矩形长边/短边）
    bool autoScaleFromReference(double knownMm, QString *message = nullptr);

    double pxPerMm() const { return m_pxPerMm; }
    double lastLinePx() const { return m_lastLinePx; }
    bool calibOk() const { return m_calibOk; }
    double calibRms() const { return m_calibRms; }
    ImageCanvas *canvas() const { return m_canvas; }

private slots:
    void onOpenImage();
    void onToggleCamera();
    void onCameraTick();
    void onPresetChanged(int index);
    void onApplyScaleClicked();
    void onAutoScaleClicked();
    void onLineChanged(double pxLen);
    void onAddCalibImages();
    void onClearCalib();
    void onRunCalibClicked();
    void onUndistortToggled(bool checked);

private:
    void updateDisplay();
    void updateInfoLabel();
    void updateScaleLabel();
    void updateCalibLabel();
    void stopCamera();
    void loadSettings();
    void saveSettings();

    QString settingsFilePath() const;

    Ui::CalibPage *ui;
    ImageCanvas   *m_canvas = nullptr;

    cv::Mat m_src;       // 原始图像（摄像头帧或图片）
    cv::Mat m_display;   // 实际显示的图像（可能经过 undistort）
    QString m_sourceName;

    bool    m_cameraOn = false;
    QTimer *m_cameraTimer = nullptr;
    cv::VideoCapture m_cap;

    QStringList m_calibFiles;

    double m_pxPerMm = 0.0;       // 像素当量：1 mm 对应多少 px
    double m_lastLinePx = 0.0;    // 最近一次画的线段像素长度

    bool     m_calibOk = false;
    double   m_calibRms = 0.0;
    cv::Mat  m_cameraMatrix;      // 3x3 CV_64F
    cv::Mat  m_distCoeffs;        // 1xN CV_64F
};

#endif // CALIBPAGE_H
