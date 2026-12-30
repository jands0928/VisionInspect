#include "measurepage.h"
#include "ui_measurepage.h"
#include "cvutils.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QImage>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QDebug>
#include <algorithm>
#include <cmath>

using cv::Mat;


MeasurePage::MeasurePage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::MeasurePage)
{
    ui->setupUi(this);

    // 结果表
    ui->tableResult->verticalHeader()->setVisible(false);
    ui->tableResult->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tableResult->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->tableResult->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    ui->tableResult->setFocusPolicy(Qt::StrongFocus);

    connect(ui->btnOpen,    &QPushButton::clicked, this, &MeasurePage::onOpenImage);
    connect(ui->sliderSeg,  &QSlider::valueChanged, this, &MeasurePage::onSegChanged);
    connect(ui->btnJudge,   &QPushButton::clicked, this, &MeasurePage::onJudgeClicked);

    reloadScale();
    updateTable();
}

MeasurePage::~MeasurePage()
{
    delete ui;
}

// ---------------------------------------------------------------------------
// 读取「图像与标定」页保存的 px/mm
// ---------------------------------------------------------------------------
void MeasurePage::reloadScale()
{
    QSettings st(QCoreApplication::applicationDirPath() + "/visioninspect.ini", QSettings::IniFormat);
    m_pxPerMm = st.value(QStringLiteral("scale/pxPerMm"), 0.0).toDouble();
    if (m_pxPerMm > 0.0) {
        ui->lblScaleInfo->setStyleSheet(QStringLiteral("color:#0f766e;"));
        ui->lblScaleInfo->setText(QStringLiteral("当前比例：1 mm = %1 px（1 px = %2 mm）")
                                      .arg(m_pxPerMm, 0, 'f', 3)
                                      .arg(1.0 / m_pxPerMm, 0, 'f', 4));
    } else {
        ui->lblScaleInfo->setStyleSheet(QStringLiteral("color:#b45309;"));
        ui->lblScaleInfo->setText(QStringLiteral("比例：未标定，请先到「图像与标定」页标定 px/mm"));
    }
}

// ---------------------------------------------------------------------------
// 背景分割（HSV 混合规则，针对黄色/彩色背景 + 白色/金属工件）：
//   1) 取图像四边像素的色相中位数 hbg 作为背景色相；
//   2) 背景判定：色相落在 hbg ± hueTol 内且（饱和度够高或不够暗）。
//      皮革的阴影/高光只改变明暗，色相不变 -> 仍判背景；
//      白/蓝卡片色相与黄色相差很大 -> 前景；
//      灰色硬币色相不稳，但饱和度低且偏暗 -> 前景。
//   滑块值 20~180（默认 85）同步调节 hueTol / 低饱和阈值 / 暗色阈值。
// ---------------------------------------------------------------------------
Mat MeasurePage::segmentForeground(const Mat &src) const
{
    if (src.empty()) {
        return Mat();
    }
    Mat hsv;
    cv::cvtColor(src, hsv, cv::COLOR_BGR2HSV);

    // 四边 4px 的色相中位数
    std::vector<int> hs;
    const int bw = 4;
    for (int y = 0; y < src.rows; y += 3) {
        for (int x = 0; x < std::min(bw, src.cols); ++x) {
            hs.push_back(hsv.at<cv::Vec3b>(y, x)[0]);
            hs.push_back(hsv.at<cv::Vec3b>(y, src.cols - 1 - x)[0]);
        }
    }
    for (int x = 0; x < src.cols; x += 3) {
        for (int y = 0; y < std::min(bw, src.rows); ++y) {
            hs.push_back(hsv.at<cv::Vec3b>(y, x)[0]);
            hs.push_back(hsv.at<cv::Vec3b>(src.rows - 1 - y, x)[0]);
        }
    }
    double hbg = 0.0;
    if (!hs.empty()) {
        const size_t n = hs.size() / 2;
        std::nth_element(hs.begin(), hs.begin() + n, hs.end());
        hbg = double(hs[n]);
    }

    // 滑块 -> 三个阈值
    const double v = double(m_segThresh);
    const double hueTol = std::max(8.0, v * 0.18);     // 85 -> 15.3
    const int sThresh = int(std::lround(40.0 + v * 0.60)); // 85 -> 91
    const int vThresh = int(std::lround(50.0 + v * 0.70)); // 85 -> 110

    Mat core(src.size(), CV_8UC1, cv::Scalar(0));
    Mat cand(src.size(), CV_8UC1, cv::Scalar(0)); // 低饱和候选（含金属高光边缘）
    for (int y = 0; y < src.rows; ++y) {
        const cv::Vec3b *ph = hsv.ptr<cv::Vec3b>(y);
        uchar *pc = core.ptr<uchar>(y);
        uchar *pq = cand.ptr<uchar>(y);
        for (int x = 0; x < src.cols; ++x) {
            const int h = ph[x][0], s = ph[x][1], val = ph[x][2];
            double dh = std::abs(double(h) - hbg);
            dh = std::min(dh, 180.0 - dh);
            pc[x] = ((dh > hueTol) || (s < sThresh && val < vThresh)) ? 255 : 0;
            pq[x] = (s < 100) ? 255 : 0;
        }
    }

    // 金属/白纸的高光边缘虽然是低饱和、却可能很亮（V 大），会被 core 漏掉。
    // 只允许「贴着已确认核心（膨胀 4px 内）」的低饱像素补进来，
    // 防止连到远处皮革高光区域。
    Mat dilCore;
    cv::dilate(core, dilCore, cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(9, 9)));
    Mat fg;
    cv::bitwise_and(cand, dilCore, fg);
    cv::bitwise_or(fg, core, fg);

    // 形态学去噪
    cv::Mat kOpen = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3));
    cv::morphologyEx(fg, fg, cv::MORPH_OPEN, kOpen);
    cv::Mat kClose = cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(7, 7));
    cv::morphologyEx(fg, fg, cv::MORPH_CLOSE, kClose);
    return fg;
}

// ---------------------------------------------------------------------------
// 测量
// ---------------------------------------------------------------------------
bool MeasurePage::measureImage(QString *message)
{
    auto setMsg = [message](const QString &m) { if (message) *message = m; };

    m_items.clear();
    if (m_src.empty()) {
        setMsg(QStringLiteral("请先打开图片"));
        updateTable();
        return false;
    }
    reloadScale();
    if (m_pxPerMm <= 0.0) {
        m_result = m_src.clone();
        showImage(m_result, QStringLiteral("未标定比例：请先到「图像与标定」页标定 px/mm"));
        ui->lblSummary->setStyleSheet(QStringLiteral("color:#b45309;"));
        ui->lblSummary->setText(QStringLiteral("未标定比例，无法换算毫米"));
        updateTable();
        setMsg(QStringLiteral("未标定比例"));
        return false;
    }

    QElapsedTimer timer;
    timer.start();

    const Mat fg = segmentForeground(m_src);
    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(fg, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_NONE);

    const double minArea = std::max(5000.0, 0.0025 * double(m_src.cols) * double(m_src.rows));
    const double maxArea = 0.45 * double(m_src.cols) * double(m_src.rows);

    for (const auto &c : contours) {
        const double area = cv::contourArea(c);
        if (area < minArea || area > maxArea) {
            continue;
        }
        const cv::Rect br = cv::boundingRect(c);
        // 贴边的轮廓（纸张边缘等）忽略
        if (br.x <= 1 || br.y <= 1 || br.x + br.width >= m_src.cols - 1 || br.y + br.height >= m_src.rows - 1) {
            continue;
        }
        // 底部 12% 是相机水印区（头像/文字），忽略
        if (br.y > int(0.88 * m_src.rows)) {
            continue;
        }

        // 被测工件按「凸形」处理：对轮廓取凸包，补掉因金属高光/边缘反光
        // 造成的细小缺口，避免圆/矩形尺寸被系统性量小（缺陷检测在另一页单独做）
        std::vector<cv::Point> hull;
        cv::convexHull(c, hull);
        if (hull.size() < 3) {
            continue;
        }
        const double hullArea = cv::contourArea(hull);

        const cv::RotatedRect rr = cv::minAreaRect(hull);
        const double longSide = std::max(rr.size.width, rr.size.height);
        const double shortSide = std::min(rr.size.width, rr.size.height);
        if (shortSide < 5.0) {
            continue;
        }
        const double aspect = longSide / shortSide;

        Measurement m;
        m.areaPx = hullArea;

        if (aspect < 1.20) {
            // 圆形：对凸包做椭圆拟合，取长短轴平均作直径
            if (hull.size() < 5) {
                continue;
            }
            cv::RotatedRect er = cv::fitEllipse(hull);
            const double a = std::max(er.size.width, er.size.height);
            const double b = std::min(er.size.width, er.size.height);
            m.isCircle = true;
            m.d1Px = (a + b) * 0.5;
            m.roundness = b / a;
            m.rect = er;
            m.center = er.center;
            m.d1Mm = m.d1Px / m_pxPerMm;
        } else {
            m.isCircle = false;
            m.d1Px = longSide;
            m.d2Px = shortSide;
            m.d1Mm = longSide / m_pxPerMm;
            m.d2Mm = shortSide / m_pxPerMm;
            m.aspect = aspect;
            m.rect = rr;
            m.center = rr.center;
            m.angleDeg = rr.angle;
        }
        m_items.push_back(m);
    }

    // 按面积从大到小排序并编号
    std::sort(m_items.begin(), m_items.end(),
              [](const Measurement &a, const Measurement &b) { return a.areaPx > b.areaPx; });
    for (size_t i = 0; i < m_items.size(); ++i) {
        m_items[i].index = int(i) + 1;
    }

    const qint64 ms = timer.elapsed();

    if (m_items.empty()) {
        m_result = m_src.clone();
        showImage(m_result, QStringLiteral("未检测到工件，请调整分割阈值"));
        ui->lblSummary->setStyleSheet(QStringLiteral("color:#b45309;"));
        ui->lblSummary->setText(QStringLiteral("未检测到工件（分割阈值 %1）").arg(m_segThresh));
        updateTable();
        setMsg(QStringLiteral("未检测到工件，可调整分割阈值"));
        return false;
    }

    annotate();
    updateTable();
    const QString summary = QStringLiteral("检测到 %1 个工件  |  比例 %2 px/mm  |  耗时 %3 ms")
                                .arg(m_items.size()).arg(m_pxPerMm, 0, 'f', 3).arg(ms);
    ui->lblSummary->setStyleSheet(QStringLiteral("color:#1f3a5f;"));
    ui->lblSummary->setText(summary);
    showImage(m_result, QStringLiteral("来源：%1  |  %2×%3  |  %4")
                             .arg(m_sourceName).arg(m_src.cols).arg(m_src.rows).arg(summary));
    setMsg(summary);
    qDebug() << "measure:" << m_items.size() << "objects," << m_pxPerMm << "px/mm," << ms << "ms";
    return true;
}

bool MeasurePage::judgeTarget(int index0, double nominalMm, double tolMm, QString *message)
{
    if (index0 < 0 || index0 >= int(m_items.size())) {
        if (message) *message = QStringLiteral("请先在结果表中选择一行");
        return false;
    }
    if (tolMm <= 0.0 || nominalMm <= 0.0) {
        if (message) *message = QStringLiteral("名义尺寸和公差必须大于 0");
        return false;
    }
    Measurement &m = m_items[size_t(index0)];
    const double err = m.d1Mm - nominalMm;
    m.judged = true;
    m.ok = (std::fabs(err) <= tolMm + 1e-9);

    annotate();
    updateTable();
    // 高亮当前行
    ui->tableResult->selectRow(index0);

    if (message) {
        *message = QStringLiteral("#%1 %2：主尺寸 %3 mm，名义 %4 ± %5 mm，误差 %6%7 mm → %8")
                       .arg(m.index)
                       .arg(m.isCircle ? QStringLiteral("圆形") : QStringLiteral("矩形"))
                       .arg(m.d1Mm, 0, 'f', 2)
                       .arg(nominalMm, 0, 'f', 2)
                       .arg(tolMm, 0, 'f', 2)
                       .arg(err >= 0 ? QStringLiteral("+") : QString())
                       .arg(err, 0, 'f', 2)
                       .arg(m.ok ? QStringLiteral("OK") : QStringLiteral("NG"));
    }
    return true;
}

// ---------------------------------------------------------------------------
// 绘制标注
// ---------------------------------------------------------------------------
void MeasurePage::annotate()
{
    m_result = m_src.clone();
    if (m_src.empty()) {
        return;
    }
    const int maxSide = std::max(m_src.cols, m_src.rows);
    const int thick = std::max(2, int(std::lround(maxSide / 500.0)));
    const double fontScale = std::max(0.55, maxSide / 2100.0);

    for (const Measurement &m : m_items) {
        cv::Scalar color(0, 180, 0); // BGR 绿
        if (m.judged) {
            color = m.ok ? cv::Scalar(0, 180, 0) : cv::Scalar(0, 0, 230);
        }

        if (m.isCircle) {
            cv::ellipse(m_result, m.rect, color, thick, cv::LINE_AA);
            cv::drawMarker(m_result, cv::Point(int(m.center.x), int(m.center.y)),
                           color, cv::MARKER_CROSS, thick * 5, thick);
        } else {
            cv::Point2f pts[4];
            m.rect.points(pts);
            for (int i = 0; i < 4; ++i) {
                cv::line(m_result, cv::Point(int(pts[i].x), int(pts[i].y)),
                         cv::Point(int(pts[(i + 1) % 4].x), int(pts[(i + 1) % 4].y)),
                         color, thick, cv::LINE_AA);
            }
            cv::drawMarker(m_result, cv::Point(int(m.center.x), int(m.center.y)),
                           color, cv::MARKER_CROSS, thick * 5, thick);
        }

        // 文字标签（cv::putText 只支持 ASCII）
        QString text = QStringLiteral("#%1 %2 %3 mm")
                           .arg(m.index)
                           .arg(m.isCircle ? QStringLiteral("CIR D=") : QStringLiteral("RECT "))
                           .arg(m.isCircle ? QString::number(m.d1Mm, 'f', 2)
                                           : QStringLiteral("%1x%2").arg(m.d1Mm, 0, 'f', 2).arg(m.d2Mm, 0, 'f', 2));
        if (m.judged) {
            text += m.ok ? QStringLiteral(" OK") : QStringLiteral(" NG");
        }

        const cv::Rect br = m.rect.boundingRect();
        const int x = std::max(4, std::min(br.x, m_src.cols - 10));
        int y = br.y - 10;
        if (y < 20) {
            y = br.y + br.height + int(fontScale * 26);
        }
        int base = 0;
        const cv::Size ts = cv::getTextSize(text.toStdString(), cv::FONT_HERSHEY_SIMPLEX,
                                            fontScale, thick, &base);
        cv::rectangle(m_result, cv::Point(x - 3, y - ts.height - 4),
                      cv::Point(x + ts.width + 4, y + base + 2), cv::Scalar(0, 0, 0), -1);
        cv::putText(m_result, text.toStdString(), cv::Point(x, y),
                    cv::FONT_HERSHEY_SIMPLEX, fontScale, color, thick, cv::LINE_AA);
    }
}

void MeasurePage::updateTable()
{
    ui->tableResult->setRowCount(int(m_items.size()));
    for (int i = 0; i < int(m_items.size()); ++i) {
        const Measurement &m = m_items[size_t(i)];
        auto setCell = [&](int col, const QString &text, const QColor &color = QColor("#1e293b")) {
            QTableWidgetItem *it = new QTableWidgetItem(text);
            it->setTextAlignment(Qt::AlignCenter);
            it->setForeground(color);
            ui->tableResult->setItem(i, col, it);
        };
        setCell(0, QString::number(m.index));
        setCell(1, m.isCircle ? QStringLiteral("圆形") : QStringLiteral("矩形"));
        setCell(2, QString::number(m.d1Mm, 'f', 2));
        setCell(3, m.isCircle ? QStringLiteral("—") : QString::number(m.d2Mm, 'f', 2));
        setCell(4, m.isCircle ? QString::number(m.roundness, 'f', 3)
                              : QString::number(m.aspect, 'f', 3));
        if (m.judged) {
            setCell(5, m.ok ? QStringLiteral("OK") : QStringLiteral("NG"),
                    m.ok ? QColor("#059669") : QColor("#dc2626"));
        } else {
            setCell(5, QStringLiteral("—"), QColor("#94a3b8"));
        }
    }
}

void MeasurePage::showImage(const Mat &mat, const QString &info)
{
    const QImage img = cvutils::matToQImage(mat);
    if (img.isNull()) {
        ui->imageLabel->setText(QStringLiteral("（无图像）"));
        ui->infoLabel->setText(info);
        return;
    }
    const QSize target = ui->imageLabel->size() - QSize(8, 8);
    ui->imageLabel->setPixmap(QPixmap::fromImage(img).scaled(
        target, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    ui->infoLabel->setText(info);
}

// ---------------------------------------------------------------------------
// UI 槽
// ---------------------------------------------------------------------------
void MeasurePage::onOpenImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择要测量的图片"), QDir::homePath(),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!loadImageFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), err);
    }
}

bool MeasurePage::loadImageFile(const QString &path, QString *error)
{
    Mat mat = cvutils::imreadUnicode(path);
    if (mat.empty()) {
        if (error) *error = QStringLiteral("无法读取该图片：\n%1").arg(path);
        return false;
    }
    m_src = mat;
    m_sourceName = QFileInfo(path).fileName();
    m_items.clear();
    QString msg;
    if (!measureImage(&msg)) {
        qDebug() << "measure after load:" << msg;
    }
    return true;
}

void MeasurePage::onSegChanged(int value)
{
    m_segThresh = value;
    ui->labelSegVal->setText(QString::number(value));
    if (!m_src.empty()) {
        measureImage();
    }
}

void MeasurePage::onJudgeClicked()
{
    int row = ui->tableResult->currentRow();
    if (row < 0 && !m_items.empty()) {
        row = 0;
    }
    QString msg;
    if (!judgeTarget(row, ui->spinNominal->value(), ui->spinTol->value(), &msg)) {
        ui->lblSummary->setStyleSheet(QStringLiteral("color:#b45309;"));
        ui->lblSummary->setText(msg);
        return;
    }
    const bool ok = m_items[size_t(row)].ok;
    ui->lblSummary->setStyleSheet(ok ? QStringLiteral("color:#059669;") : QStringLiteral("color:#dc2626;"));
    ui->lblSummary->setText(msg);
    qDebug().noquote() << "judge:" << msg;

    // 同步刷新左侧标注图
    const QString info = QStringLiteral("来源：%1  |  %2×%3  |  %4")
                             .arg(m_sourceName).arg(m_src.cols).arg(m_src.rows).arg(msg);
    showImage(m_result, info);
}
