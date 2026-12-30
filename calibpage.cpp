#include "calibpage.h"
#include "ui_calibpage.h"
#include "imagecanvas.h"
#include "cvutils.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <QVariant>
#include <QDebug>
#include <opencv2/calib3d.hpp>

using cv::Mat;

namespace {

QVariantList matToVariantList(const cv::Mat &m)
{
    QVariantList list;
    if (m.empty()) {
        return list;
    }
    cv::Mat d;
    m.convertTo(d, CV_64F);
    d = d.reshape(1, 1); // 单行
    for (int i = 0; i < d.cols; ++i) {
        list.append(d.at<double>(0, i));
    }
    return list;
}

cv::Mat variantListToMat(const QVariantList &list, int rows, int cols)
{
    if (list.size() != rows * cols) {
        return cv::Mat();
    }
    cv::Mat m(rows, cols, CV_64F);
    int k = 0;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            m.at<double>(r, c) = list.at(k++).toDouble();
        }
    }
    return m;
}

} // namespace

CalibPage::CalibPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::CalibPage)
{
    ui->setupUi(this);

    // 画布放进左侧容器
    m_canvas = new ImageCanvas(this);
    ui->canvasLayout->addWidget(m_canvas);
    connect(m_canvas, &ImageCanvas::lineChanged, this, &CalibPage::onLineChanged);

    // 参照物预设
    ui->comboPreset->addItem(QStringLiteral("自定义"), 0.0);
    ui->comboPreset->addItem(QStringLiteral("1 元硬币（直径 25.00 mm）"), 25.0);
    ui->comboPreset->addItem(QStringLiteral("5 角硬币（直径 20.50 mm）"), 20.5);
    ui->comboPreset->addItem(QStringLiteral("1 角硬币（直径 19.00 mm）"), 19.0);
    ui->comboPreset->addItem(QStringLiteral("身份证 / 银行卡 长边（85.60 mm）"), 85.60);
    ui->comboPreset->addItem(QStringLiteral("身份证 / 银行卡 短边（53.98 mm）"), 53.98);
    ui->comboPreset->addItem(QStringLiteral("A4 宽（210.00 mm）"), 210.0);
    ui->comboPreset->addItem(QStringLiteral("A4 高（297.00 mm）"), 297.0);
    ui->comboPreset->setCurrentIndex(1); // 默认 1 元硬币
    ui->spinKnownMm->setValue(25.0);

    m_cameraTimer = new QTimer(this);
    m_cameraTimer->setInterval(33);
    connect(m_cameraTimer, &QTimer::timeout, this, &CalibPage::onCameraTick);

    connect(ui->btnOpenImage,  &QPushButton::clicked, this, &CalibPage::onOpenImage);
    connect(ui->btnCamera,     &QPushButton::clicked, this, &CalibPage::onToggleCamera);
    connect(ui->comboPreset, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CalibPage::onPresetChanged);
    connect(ui->btnApplyScale, &QPushButton::clicked, this, &CalibPage::onApplyScaleClicked);
    connect(ui->btnAutoScale,  &QPushButton::clicked, this, &CalibPage::onAutoScaleClicked);
    connect(ui->btnAddCalib,   &QPushButton::clicked, this, &CalibPage::onAddCalibImages);
    connect(ui->btnClearCalib, &QPushButton::clicked, this, &CalibPage::onClearCalib);
    connect(ui->btnRunCalib,   &QPushButton::clicked, this, &CalibPage::onRunCalibClicked);
    connect(ui->chkUndistort,  &QCheckBox::toggled, this, &CalibPage::onUndistortToggled);

    ui->lblLineLen->setText(QStringLiteral("线段长度：-- px"));
    ui->lblCalibResult->setStyleSheet(QStringLiteral("color:#64748b;"));

    loadSettings();
    updateScaleLabel();
    updateCalibLabel();
    updateInfoLabel();
}

CalibPage::~CalibPage()
{
    stopCamera();
    delete ui;
}

QString CalibPage::settingsFilePath() const
{
    return QCoreApplication::applicationDirPath() + "/visioninspect.ini";
}

// ---------------------------------------------------------------------------
// 图像来源
// ---------------------------------------------------------------------------
void CalibPage::onOpenImage()
{
    stopCamera();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图像"), QDir::homePath(),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!loadImageFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), err);
    }
}

bool CalibPage::loadImageFile(const QString &path, QString *error)
{
    Mat mat = cvutils::imreadUnicode(path);
    if (mat.empty()) {
        if (error) *error = QStringLiteral("无法读取该图片：\n%1").arg(path);
        return false;
    }
    stopCamera();
    m_src = mat;
    m_sourceName = QFileInfo(path).fileName();
    updateDisplay();
    qDebug() << "calib page loaded:" << path << mat.cols << "x" << mat.rows;
    return true;
}

void CalibPage::onToggleCamera()
{
    if (m_cameraOn) {
        stopCamera();
        return;
    }
    m_cap.open(0, cv::CAP_DSHOW);
    if (!m_cap.isOpened()) {
        m_cap.open(0);
    }
    if (!m_cap.isOpened()) {
        QMessageBox::warning(this, QStringLiteral("摄像头"),
                             QStringLiteral("无法打开摄像头（索引 0）。"));
        stopCamera();
        return;
    }
    m_cap.set(cv::CAP_PROP_FRAME_WIDTH, 640);
    m_cap.set(cv::CAP_PROP_FRAME_HEIGHT, 480);

    m_cameraOn = true;
    m_sourceName = QStringLiteral("摄像头");
    ui->btnCamera->setText(QStringLiteral("关闭摄像头"));
    ui->btnCamera->setProperty("on", true);
    ui->btnCamera->style()->unpolish(ui->btnCamera);
    ui->btnCamera->style()->polish(ui->btnCamera);
    m_cameraTimer->start();
    qDebug() << "calib camera started";
}

void CalibPage::onCameraTick()
{
    Mat frame;
    if (!m_cap.read(frame) || frame.empty()) {
        stopCamera();
        return;
    }
    m_src = frame;
    updateDisplay();
}

void CalibPage::stopCamera()
{
    if (!m_cameraOn && !m_cap.isOpened()) {
        return;
    }
    if (m_cameraTimer) {
        m_cameraTimer->stop();
    }
    if (m_cap.isOpened()) {
        m_cap.release();
    }
    m_cameraOn = false;
    ui->btnCamera->setText(QStringLiteral("打开摄像头"));
    ui->btnCamera->setProperty("on", false);
    ui->btnCamera->style()->unpolish(ui->btnCamera);
    ui->btnCamera->style()->polish(ui->btnCamera);
    qDebug() << "calib camera stopped";
}

// ---------------------------------------------------------------------------
// 显示：默认原图；勾选「校正镜头畸变」且已标定时做 undistort
// ---------------------------------------------------------------------------
void CalibPage::updateDisplay()
{
    if (m_src.empty()) {
        m_canvas->clearImage();
        updateInfoLabel();
        return;
    }
    if (ui->chkUndistort->isChecked() && m_calibOk && !m_cameraMatrix.empty() && !m_distCoeffs.empty()) {
        // 注意：m_display 之前可能和 m_src 共享数据（浅拷贝），
        // cv::undistort 要求 dst 与 src 不是同一块内存，所以先输出到独立 Mat
        cv::Mat und;
        cv::undistort(m_src, und, m_cameraMatrix, m_distCoeffs);
        m_display = und;
    } else {
        m_display = m_src;
    }
    m_canvas->setImage(cvutils::matToQImage(m_display));
    updateInfoLabel();
}

void CalibPage::updateInfoLabel()
{
    if (m_src.empty()) {
        ui->lblImageInfo->setText(QStringLiteral("未加载图像"));
        return;
    }
    const QString mode = ui->chkUndistort->isChecked() && m_calibOk
                             ? QStringLiteral("畸变校正后")
                             : QStringLiteral("原图");
    ui->lblImageInfo->setText(
        QStringLiteral("来源：%1  |  %2×%3  |  显示：%4")
            .arg(m_sourceName).arg(m_display.cols).arg(m_display.rows).arg(mode));
}

// ---------------------------------------------------------------------------
// 像素当量标定
// ---------------------------------------------------------------------------
void CalibPage::onPresetChanged(int index)
{
    Q_UNUSED(index);
    const double v = ui->comboPreset->currentData().toDouble();
    if (v > 0.0) {
        ui->spinKnownMm->setValue(v);
    }
}

void CalibPage::onLineChanged(double pxLen)
{
    m_lastLinePx = pxLen;
    if (pxLen > 0.0) {
        ui->lblLineLen->setText(QStringLiteral("线段长度：%1 px").arg(pxLen, 0, 'f', 2));
    } else {
        ui->lblLineLen->setText(QStringLiteral("线段长度：-- px"));
    }
}

bool CalibPage::applyScale(double pxLen, double knownMm, QString *error)
{
    if (pxLen < 1.0) {
        if (error) *error = QStringLiteral("请先在图像上拖一条线段");
        return false;
    }
    if (knownMm <= 0.0) {
        if (error) *error = QStringLiteral("已知长度必须大于 0");
        return false;
    }
    m_pxPerMm = pxLen / knownMm;
    saveSettings();
    updateScaleLabel();
    qDebug() << "scale set: pxLen=" << pxLen << "knownMm=" << knownMm << "-> px/mm" << m_pxPerMm;
    return true;
}

void CalibPage::onApplyScaleClicked()
{
    if (m_src.empty()) {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#dc2626;"));
        ui->lblScale->setText(QStringLiteral("请先打开图片或摄像头画面"));
        return;
    }
    // 防呆：按当前参照算出的 px/mm 明显超出常见拍摄范围时，提醒确认参照物是否选对
    // （例如把整张身份证长边 85.60mm 当成 1 元硬币 25mm，会得到 3 倍多的错误比例）
    const double knownMm = ui->spinKnownMm->value();
    const double candidate = (knownMm > 0) ? (m_lastLinePx / knownMm) : 0.0;
    if (candidate > 30.0 || (candidate > 0 && candidate < 3.0)) {
        const QString preset = ui->comboPreset->currentText();
        const auto ans = QMessageBox::question(
            this, QStringLiteral("比例异常，请确认参照物"),
            QStringLiteral("当前线段 %1 px ÷ 参照长度 %2 mm，算得 1 mm = %3 px。\n"
                           "当前参照物：%4\n\n"
                           "请确认拖线的物体与所选参照物是同一样东西（如量身份证长边应选 85.60 mm，"
                           "而不是 25 mm 硬币）。\n仍要保存这个比例吗？")
                .arg(m_lastLinePx, 0, 'f', 1)
                .arg(knownMm, 0, 'f', 2)
                .arg(candidate, 0, 'f', 2)
                .arg(preset),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes) {
            ui->lblScale->setStyleSheet(QStringLiteral("color:#b45309;"));
            ui->lblScale->setText(QStringLiteral("未保存：请核对参照物与拖线长度后重试"));
            return;
        }
    }

    QString err;
    if (!applyScale(m_lastLinePx, knownMm, &err)) {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#dc2626;"));
        ui->lblScale->setText(err);
        return;
    }
}

void CalibPage::onAutoScaleClicked()
{
    if (m_src.empty()) {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#dc2626;"));
        ui->lblScale->setText(QStringLiteral("请先打开含参照物的图片"));
        return;
    }
    QString msg;
    if (!autoScaleFromReference(ui->spinKnownMm->value(), &msg)) {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#dc2626;"));
        ui->lblScale->setText(msg);
        return;
    }
    ui->lblScale->setStyleSheet(QStringLiteral("color:#0f766e;"));
    ui->lblScale->setText(msg);
    ui->lblLineLen->setText(QStringLiteral("自动标定：已从轮廓计算（不依赖手动画线）"));
}

// 自动识别当前图像中的参照物：
//   - 参照长度是硬币（25 / 20.5 / 19mm）→ 找最大的圆形轮廓，用 fitEllipse 平均直径
//   - 参照长度是身份证长边(85.60)/A4高(297) → 找最大的矩形轮廓，取长边
//   - 参照长度是身份证短边(53.98)/A4宽(210) → 找最大的矩形轮廓，取短边
// 这样避免手动画线端点偏差（手拖 952px vs 真实 1003px，会差 5%）
bool CalibPage::autoScaleFromReference(double knownMm, QString *message)
{
    auto fail = [message](const QString &msg) {
        if (message) *message = msg;
        return false;
    };
    if (m_src.empty()) {
        return fail(QStringLiteral("请先打开含参照物的图片"));
    }
    if (knownMm <= 0.0) {
        return fail(QStringLiteral("请选择/填写参照物长度"));
    }

    // 参照物类型判定
    auto nearVal = [](double a, double b) { return std::abs(a - b) < 0.02; };
    const bool isCoin = nearVal(knownMm, 25.00) || nearVal(knownMm, 20.50) || nearVal(knownMm, 19.00);
    bool useLong = true;
    if (!isCoin) {
        if (nearVal(knownMm, 53.98) || nearVal(knownMm, 210.00)) {
            useLong = false; // 卡片短边 / A4 宽（短边）
        } else {
            useLong = true;  // 85.60 / 297
        }
    }

    Mat hsv;
    cv::cvtColor(m_src, hsv, cv::COLOR_BGR2HSV);
    // 四边色相中位数作为背景色相
    std::vector<int> hs;
    const int bw = 4;
    for (int y = 0; y < m_src.rows; y += 3) {
        for (int x = 0; x < std::min(bw, m_src.cols); ++x) {
            hs.push_back(hsv.at<cv::Vec3b>(y, x)[0]);
            hs.push_back(hsv.at<cv::Vec3b>(y, m_src.cols - 1 - x)[0]);
        }
    }
    for (int x = 0; x < m_src.cols; x += 3) {
        for (int y = 0; y < std::min(bw, m_src.rows); ++y) {
            hs.push_back(hsv.at<cv::Vec3b>(y, x)[0]);
            hs.push_back(hsv.at<cv::Vec3b>(m_src.rows - 1 - y, x)[0]);
        }
    }
    if (hs.empty()) {
        return fail(QStringLiteral("图像过小，无法估计背景色"));
    }
    std::nth_element(hs.begin(), hs.begin() + hs.size() / 2, hs.end());
    const double hbg = double(hs[hs.size() / 2]);

    const double hueTol = 15.3;
    const int sThresh = 91, vThresh = 110;
    Mat core(m_src.size(), CV_8UC1, cv::Scalar(0));
    Mat cand(m_src.size(), CV_8UC1, cv::Scalar(0));
    for (int y = 0; y < m_src.rows; ++y) {
        const cv::Vec3b *ph = hsv.ptr<cv::Vec3b>(y);
        uchar *pc = core.ptr<uchar>(y);
        uchar *pq = cand.ptr<uchar>(y);
        for (int x = 0; x < m_src.cols; ++x) {
            const int h = ph[x][0], s = ph[x][1], val = ph[x][2];
            double dh = std::abs(double(h) - hbg);
            dh = std::min(dh, 180.0 - dh);
            pc[x] = ((dh > hueTol) || (s < sThresh && val < vThresh)) ? 255 : 0;
            pq[x] = (s < 100) ? 255 : 0;
        }
    }
    Mat dilCore, fg;
    cv::dilate(core, dilCore, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(9, 9)));
    cv::bitwise_and(cand, dilCore, fg);
    cv::bitwise_or(fg, core, fg);
    cv::morphologyEx(fg, fg, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
    cv::morphologyEx(fg, fg, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(7, 7)));

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(fg, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_NONE);
    const double minArea = std::max(5000.0, 0.0025 * double(m_src.cols) * double(m_src.rows));
    const double maxArea = 0.45 * double(m_src.cols) * double(m_src.rows);

    double bestCirclePx = 0.0, bestRectLong = 0.0, bestRectShort = 0.0;
    double bestCircleArea = -1, bestRectArea = -1;
    for (const auto &c : contours) {
        const double area = cv::contourArea(c);
        if (area < minArea || area > maxArea) {
            continue;
        }
        const cv::Rect br = cv::boundingRect(c);
        if (br.x <= 1 || br.y <= 1 || br.x + br.width >= m_src.cols - 1 || br.y + br.height >= m_src.rows - 1) {
            continue;
        }
        if (br.y > int(0.88 * m_src.rows)) {
            continue; // 水印区
        }
        std::vector<cv::Point> hullPts;
        cv::convexHull(c, hullPts);
        if (hullPts.size() < 5) {
            continue;
        }
        const cv::RotatedRect rr = cv::minAreaRect(hullPts);
        const double longSide = std::max(rr.size.width, rr.size.height);
        const double shortSide = std::min(rr.size.width, rr.size.height);
        if (shortSide < 5.0) {
            continue;
        }
        const double aspect = longSide / shortSide;
        if (aspect < 1.20) {
            if (area > bestCircleArea) {
                const cv::RotatedRect er = cv::fitEllipse(hullPts);
                const double a = std::max(er.size.width, er.size.height);
                const double b = std::min(er.size.width, er.size.height);
                bestCircleArea = area;
                bestCirclePx = (a + b) * 0.5;
            }
        } else {
            if (area > bestRectArea) {
                bestRectArea = area;
                bestRectLong = longSide;
                bestRectShort = shortSide;
            }
        }
    }

    double pxLen = 0.0;
    QString what;
    if (isCoin) {
        if (bestCirclePx <= 0) {
            return fail(QStringLiteral("未找到圆形参照物（硬币），可调整背景/拍摄后重试"));
        }
        pxLen = bestCirclePx;
        what = QStringLiteral("硬币直径 %1 px").arg(pxLen, 0, 'f', 1);
    } else {
        if (bestRectArea < 0) {
            return fail(QStringLiteral("未找到矩形参照物（身份证/银行卡/A4），可调整拍摄后重试"));
        }
        pxLen = useLong ? bestRectLong : bestRectShort;
        what = QStringLiteral("矩形%1 %2 px（矩形 %3×%4 px）")
                   .arg(useLong ? QStringLiteral("长边") : QStringLiteral("短边"))
                   .arg(pxLen, 0, 'f', 1)
                   .arg(bestRectLong, 0, 'f', 1)
                   .arg(bestRectShort, 0, 'f', 1);
    }

    QString err;
    if (!applyScale(pxLen, knownMm, &err)) {
        return fail(err);
    }
    const double mmPerPx = 1.0 / m_pxPerMm;
    if (message) {
        *message = QStringLiteral("自动标定：%1 ÷ %2 mm → 1 mm = %3 px（1 px = %4 mm）")
                       .arg(what).arg(knownMm, 0, 'f', 2)
                       .arg(m_pxPerMm, 0, 'f', 3)
                       .arg(mmPerPx, 0, 'f', 4);
    }
    qDebug().noquote() << "auto scale:" << (message ? *message : QString());
    return true;
}

void CalibPage::updateScaleLabel()
{
    if (m_pxPerMm > 0.0) {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#0f766e;"));
        ui->lblScale->setText(QStringLiteral("比例：1 mm = %1 px（1 px = %2 mm）")
                                  .arg(m_pxPerMm, 0, 'f', 3)
                                  .arg(1.0 / m_pxPerMm, 0, 'f', 4));
    } else {
        ui->lblScale->setStyleSheet(QStringLiteral("color:#64748b;"));
        ui->lblScale->setText(QStringLiteral("比例：未标定"));
    }
}

// ---------------------------------------------------------------------------
// 相机标定（棋盘格）
// ---------------------------------------------------------------------------
void CalibPage::onAddCalibImages()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("选择棋盘格照片（可多选）"),
        QDir::homePath() + "/../../Qt-project/VisionInspect/samples/calib",
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp);;所有文件 (*.*)"));
    if (files.isEmpty()) {
        return;
    }
    for (const QString &f : files) {
        if (!m_calibFiles.contains(f)) {
            m_calibFiles.append(f);
            ui->listCalib->addItem(QFileInfo(f).fileName());
        }
    }
    ui->lblCalibResult->setStyleSheet(QStringLiteral("color:#475569;"));
    ui->lblCalibResult->setText(QStringLiteral("已添加 %1 张照片，点击「执行标定」开始").arg(m_calibFiles.size()));
}

void CalibPage::onClearCalib()
{
    m_calibFiles.clear();
    ui->listCalib->clear();
    ui->lblCalibResult->setStyleSheet(QStringLiteral("color:#64748b;"));
    ui->lblCalibResult->setText(QStringLiteral("标定状态：未标定（列表已清空）"));
}

void CalibPage::onRunCalibClicked()
{
    QString msg;
    const bool ok = runCalibration(m_calibFiles, &msg);
    ui->lblCalibResult->setStyleSheet(ok ? QStringLiteral("color:#059669;") : QStringLiteral("color:#dc2626;"));
    ui->lblCalibResult->setText(msg);
}

bool CalibPage::runCalibration(const QStringList &files, QString *message)
{
    auto setMsg = [message](const QString &m) { if (message) *message = m; };

    const int validMin = 3;
    if (files.size() < validMin) {
        setMsg(QStringLiteral("至少需要 %1 张棋盘格照片（当前 %2 张）").arg(validMin).arg(files.size()));
        return false;
    }

    // 内角点：方格数 - 1
    const cv::Size pattern(kBoardCols - 1, kBoardRows - 1);

    // 每张照片统一缩到最长边 1600 再检测（手机原图 4000px 太慢）
    // 标定完成后把内参矩阵按比例缩放回原图分辨率，undistort 原图时才对得上
    const int kMaxDetectSide = 1600;

    std::vector<std::vector<cv::Point3f>> objPoints;
    std::vector<std::vector<cv::Point2f>> imgPoints;
    cv::Size origSize;
    double calibScale = 1.0; // 原图 -> 检测图 的缩放
    QStringList failed;

    std::vector<cv::Point3f> objp;
    for (int r = 0; r < pattern.height; ++r) {
        for (int c = 0; c < pattern.width; ++c) {
            objp.emplace_back(float(c) * float(kSquareMm), float(r) * float(kSquareMm), 0.0f);
        }
    }

    QElapsedTimer timer;
    timer.start();

    int firstIdx = 0;
    for (const QString &path : files) {
        Mat img = cvutils::imreadUnicode(path);
        if (img.empty()) {
            failed << QFileInfo(path).fileName() + QStringLiteral("(读图失败)");
            continue;
        }
        if (img.cols < 200 || img.rows < 200) {
            failed << QFileInfo(path).fileName();
            continue;
        }

        if (firstIdx == 0) {
            origSize = img.size();
            const int maxSide = std::max(origSize.width, origSize.height);
            calibScale = (maxSide > kMaxDetectSide) ? double(kMaxDetectSide) / double(maxSide) : 1.0;
            firstIdx = 1;
        } else if (img.size() != origSize) {
            failed << QFileInfo(path).fileName() + QStringLiteral("(分辨率不一致)");
            continue;
        }

        Mat work;
        if (calibScale < 1.0) {
            cv::resize(img, work, cv::Size(), calibScale, calibScale, cv::INTER_AREA);
        } else {
            work = img;
        }
        Mat gray;
        cv::cvtColor(work, gray, cv::COLOR_BGR2GRAY);

        std::vector<cv::Point2f> corners;
        bool found = false;
        try {
            found = cv::findChessboardCornersSB(gray, pattern, corners, cv::CALIB_CB_NORMALIZE_IMAGE);
            if (!found) {
                found = cv::findChessboardCorners(
                    gray, pattern, corners,
                    cv::CALIB_CB_ADAPTIVE_THRESH | cv::CALIB_CB_NORMALIZE_IMAGE);
                if (found) {
                    cv::cornerSubPix(gray, corners, cv::Size(5, 5), cv::Size(-1, -1),
                                     cv::TermCriteria(cv::TermCriteria::EPS + cv::TermCriteria::COUNT, 40, 0.001));
                }
            }
        } catch (const cv::Exception &e) {
            qWarning() << "findChessboardCorners exception:" << e.what();
            found = false;
        }

        if (!found || int(corners.size()) != pattern.area()) {
            failed << QFileInfo(path).fileName();
            continue;
        }

        // 方向统一：内角点 9×13 两维都是奇数，棋盘旋转 180° 后完全相同，
        // 检测结果首尾角点可能上下颠倒。统一把 y 较小的角点放在第一个，
        // 保证不同照片的角点顺序和物点 (0,0) 对应一致，否则重投影误差会异常偏大。
        if (corners.front().y > corners.back().y) {
            std::reverse(corners.begin(), corners.end());
        }

        imgPoints.push_back(corners);
        objPoints.push_back(objp);
    }

    const int valid = int(imgPoints.size());
    if (valid < validMin) {
        setMsg(QStringLiteral("有效棋盘格照片不足：%1/%2（至少 %3 张）。未识别：%4")
                   .arg(valid).arg(files.size()).arg(validMin)
                   .arg(failed.join(QStringLiteral("、"))));
        return false;
    }

    Mat cameraMatrix, distCoeffs;
    std::vector<Mat> rvecs, tvecs;
    double rms = 0.0;
    try {
        rms = cv::calibrateCamera(objPoints, imgPoints,
                                  cv::Size(cvRound(origSize.width * calibScale),
                                           cvRound(origSize.height * calibScale)),
                                  cameraMatrix, distCoeffs, rvecs, tvecs);
    } catch (const cv::Exception &e) {
        setMsg(QStringLiteral("calibrateCamera 失败：%1").arg(QString::fromStdString(e.what())));
        return false;
    }

    // 把内参缩回原图分辨率（检测图是原图乘 calibScale）
    if (calibScale < 1.0 && !cameraMatrix.empty()) {
        const double inv = 1.0 / calibScale;
        cameraMatrix.at<double>(0, 0) *= inv; // fx
        cameraMatrix.at<double>(1, 1) *= inv; // fy
        cameraMatrix.at<double>(0, 2) *= inv; // cx
        cameraMatrix.at<double>(1, 2) *= inv; // cy
    }

    m_cameraMatrix = cameraMatrix;
    m_distCoeffs = distCoeffs;
    m_calibOk = true;
    m_calibRms = rms;
    saveSettings();
    updateCalibLabel();

    if (ui->chkUndistort->isChecked()) {
        updateDisplay();
    }

    const QString msg =
        QStringLiteral("标定成功：有效图像 %1/%2 张，重投影误差 RMS = %3 px")
            .arg(valid).arg(files.size()).arg(rms, 0, 'f', 3)
        + (failed.isEmpty() ? QString()
                            : QStringLiteral("（未识别：%1）").arg(failed.join(QStringLiteral("、"))))
        + QStringLiteral("，耗时 %1 ms").arg(timer.elapsed());
    setMsg(msg);
    qDebug() << "calibration done: valid" << valid << "/" << files.size() << "rms" << rms
             << "scale" << calibScale;
    return true;
}

void CalibPage::updateCalibLabel()
{
    if (m_calibOk) {
        ui->lblCalibResult->setStyleSheet(QStringLiteral("color:#059669;"));
        ui->lblCalibResult->setText(
            QStringLiteral("标定状态：已完成   |   重投影误差 RMS = %1 px").arg(m_calibRms, 0, 'f', 3));
    } else {
        ui->lblCalibResult->setStyleSheet(QStringLiteral("color:#64748b;"));
        ui->lblCalibResult->setText(QStringLiteral("标定状态：未标定"));
    }
}

void CalibPage::onUndistortToggled(bool checked)
{
    if (checked && !m_calibOk) {
        QMessageBox::information(this, QStringLiteral("未完成标定"),
                                 QStringLiteral("请先完成相机标定，再开启畸变校正预览。"));
        QSignalBlocker blocker(ui->chkUndistort);
        ui->chkUndistort->setChecked(false);
        return;
    }
    updateDisplay();
}

// ---------------------------------------------------------------------------
// 设置读写（exe 同目录 visioninspect.ini）
// ---------------------------------------------------------------------------
void CalibPage::saveSettings()
{
    QSettings st(settingsFilePath(), QSettings::IniFormat);
    st.setValue(QStringLiteral("scale/pxPerMm"), m_pxPerMm);
    if (m_calibOk && !m_cameraMatrix.empty() && !m_distCoeffs.empty()) {
        st.setValue(QStringLiteral("calib/ok"), true);
        st.setValue(QStringLiteral("calib/rms"), m_calibRms);
        st.setValue(QStringLiteral("calib/cameraMatrix"), matToVariantList(m_cameraMatrix));
        st.setValue(QStringLiteral("calib/distCoeffs"), matToVariantList(m_distCoeffs));
    } else {
        st.setValue(QStringLiteral("calib/ok"), false);
    }
    st.sync();
}

void CalibPage::loadSettings()
{
    QSettings st(settingsFilePath(), QSettings::IniFormat);
    m_pxPerMm = st.value(QStringLiteral("scale/pxPerMm"), 0.0).toDouble();
    if (m_pxPerMm < 0.0) {
        m_pxPerMm = 0.0;
    }

    m_calibOk = st.value(QStringLiteral("calib/ok"), false).toBool();
    m_calibRms = st.value(QStringLiteral("calib/rms"), 0.0).toDouble();
    if (m_calibOk) {
        const QVariantList cam = st.value(QStringLiteral("calib/cameraMatrix")).toList();
        const QVariantList dist = st.value(QStringLiteral("calib/distCoeffs")).toList();
        cv::Mat K = variantListToMat(cam, 3, 3);
        cv::Mat D;
        if (dist.size() >= 4) {
            D = cv::Mat(1, dist.size(), CV_64F);
            for (int i = 0; i < dist.size(); ++i) {
                D.at<double>(0, i) = dist.at(i).toDouble();
            }
        }
        if (!K.empty() && !D.empty()) {
            m_cameraMatrix = K;
            m_distCoeffs = D;
        } else {
            m_calibOk = false;
        }
    }
    if (m_calibOk) {
        qDebug() << "loaded saved calibration, rms" << m_calibRms << "pxPerMm" << m_pxPerMm;
    }
}
