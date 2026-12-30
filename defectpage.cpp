#include "defectpage.h"
#include "ui_defectpage.h"
#include "cvutils.h"
#include "inspectiondb.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QDebug>

using cv::Mat;

DefectPage::DefectPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::DefectPage)
{
    ui->setupUi(this);
    connect(ui->btnOpen,  &QPushButton::clicked, this, &DefectPage::onOpenImage);
    connect(ui->btnBatch, &QPushButton::clicked, this, &DefectPage::onBatchEval);
}

DefectPage::~DefectPage()
{
    delete ui;
}

void DefectPage::showImage(const Mat &mat, const QString &info)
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

DefectResult DefectPage::detectCurrent()
{
    m_annotated.release();
    m_last = DefectDetector::analyze(m_src, &m_annotated);
    if (!m_annotated.empty()) {
        showImage(m_annotated,
                  QStringLiteral("来源：%1  |  %2×%3  |  检测结果：%4")
                      .arg(m_sourceName).arg(m_src.cols).arg(m_src.rows).arg(m_last.nameZh));
    }
    if (m_last.isNG) {
        ui->lblResult->setStyleSheet(QStringLiteral("color:#dc2626;"));
        ui->lblResult->setText(QStringLiteral("NG：%1").arg(m_last.nameZh));
    } else {
        ui->lblResult->setStyleSheet(QStringLiteral("color:#059669;"));
        ui->lblResult->setText(QStringLiteral("OK：正常"));
    }
    ui->lblDetail->setText(m_last.toString());

    // 单张检测自动写入 SQLite 历史（批量评测不经过这里，不会写记录）
    QString dbErr;
    if (!InspectionDb::instance().addRecord(m_sourceName, m_last.type, m_last.nameZh,
                                            m_last.isNG, m_last.missA, m_last.darkA, m_last.brightA, &dbErr)) {
        qWarning() << "写入检测记录失败:" << dbErr;
    }
    return m_last;
}

bool DefectPage::loadImageFile(const QString &path, QString *error)
{
    Mat img = cvutils::imreadUnicode(path);
    if (img.empty()) {
        if (error) *error = QStringLiteral("无法读取该图片：\n%1").arg(path);
        return false;
    }
    m_src = img;
    m_sourceName = QFileInfo(path).fileName();
    detectCurrent();
    return true;
}

void DefectPage::onOpenImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择缺陷样本图片"), QDir::homePath(),
        QStringLiteral("图片文件 (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (!loadImageFile(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("打开失败"), err);
    }
}

QString DefectPage::findSamplesDir() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList cands = {
        appDir + "/../../../samples",
        QDir::currentPath() + "/samples",
        QDir::currentPath() + "/../samples",
        QStringLiteral("D:/study/Qt-project/VisionInspect/samples")
    };
    for (const QString &c : cands) {
        if (QDir(c).exists()) {
            return QDir(c).absolutePath();
        }
    }
    return QString();
}

QString DefectPage::runBatchEvaluation(QString *summary)
{
    const QString root = findSamplesDir();
    if (root.isEmpty()) {
        const QString msg = QStringLiteral("未找到 samples 数据集目录");
        if (summary) *summary = msg;
        return msg;
    }

    struct Cat { QString dir; QString label; QString name; };
    const QVector<Cat> cats = {
        {"ok", "ok", QStringLiteral("OK 正常")},
        {"ng_scratch", "ng_scratch", QStringLiteral("划痕")},
        {"ng_stain", "ng_stain", QStringLiteral("污点")},
        {"ng_chip", "ng_chip", QStringLiteral("缺角")},
        {"ng_hole", "ng_hole", QStringLiteral("小孔")},
        {"ng_tear", "ng_tear", QStringLiteral("破损")}
    };

    int total = 0, okTotal = 0, okFP = 0;
    int ngTotal = 0, ngDetected = 0, ngCorrectType = 0;
    QStringList typeLines;
    QElapsedTimer timer;
    timer.start();

    for (const Cat &cat : cats) {
        const QString dirPath = root + "/" + cat.dir;
        const QDir dir(dirPath);
        const QStringList files = dir.entryList(QStringList{"*.jpg", "*.jpeg", "*.png", "*.bmp"}, QDir::Files, QDir::Name);
        int catTotal = 0, catHit = 0;
        for (const QString &fn : files) {
            if (cat.dir == "ok" && fn.startsWith("ok_sheet_01.jpg")) {
                continue; // 整页 12 件合影，不属于单件样本
            }
            const QString path = dirPath + "/" + fn;
            Mat img = cvutils::imreadUnicode(path);
            if (img.empty()) {
                continue;
            }
            const DefectResult r = DefectDetector::analyze(img, nullptr);
            ++total;
            ++catTotal;
            if (cat.label == "ok") {
                ++okTotal;
                if (r.isNG) ++okFP;
                if (!r.isNG) ++catHit;
            } else {
                ++ngTotal;
                if (r.isNG) ++ngDetected;
                if (r.type == cat.label) {
                    ++ngCorrectType;
                    ++catHit;
                }
            }
        }
        if (cat.label != "ok") {
            typeLines << QStringLiteral("%1 %2/%3").arg(cat.name).arg(catHit).arg(catTotal);
        }
    }
    const qint64 ms = timer.elapsed();

    const QString text = QStringLiteral(
        "数据目录：%1\n"
        "共 %2 张（OK %3 张 / NG %4 张），总耗时 %5 ms（平均 %6 ms/张）\n"
        "缺陷有无判定：OK 误检 %7/%3，NG 检出 %8/%4\n"
        "缺陷类型识别正确：%9/%4 张（类别明细：%10）")
        .arg(root)
        .arg(total).arg(okTotal).arg(ngTotal).arg(ms)
        .arg(total > 0 ? double(ms) / total : 0.0, 0, 'f', 1)
        .arg(okFP).arg(ngDetected)
        .arg(ngCorrectType)
        .arg(typeLines.join(QStringLiteral("、")));

    ui->lblBatch->setText(text);
    if (summary) *summary = text;
    qDebug().noquote() << "batch eval:\n" << text;
    return text;
}

void DefectPage::onBatchEval()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    runBatchEvaluation();
    QApplication::restoreOverrideCursor();
}
