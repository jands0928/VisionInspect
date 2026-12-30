#ifndef MEASUREPAGE_H
#define MEASUREPAGE_H

#include <QWidget>
#include <QString>
#include <opencv2/opencv.hpp>

QT_BEGIN_NAMESPACE
namespace Ui { class MeasurePage; }
QT_END_NAMESPACE

class QTimer;

// 阶段二：几何测量页
//   1) 读入图像，按背景色（HSV）分割前景工件（灵敏度可调）
//   2) 轮廓分类：长宽比接近 1 -> 圆形（fitEllipse 取平均直径）；
//      否则 -> 矩形（minAreaRect 取长边/短边/倾角）
//   3) 用 image-calib 页保存的 px/mm 换算成毫米，列表显示，图上标注
//   4) 选行 + 名义尺寸/公差 -> OK / NG 判定
class MeasurePage : public QWidget
{
    Q_OBJECT
public:
    struct Measurement {
        int         index = 0;          // 显示序号 1..N
        bool        isCircle = false;
        double      d1Px = 0.0, d2Px = 0.0; // 圆: d1Px=直径, d2Px 不用; 矩形: 长边/短边
        double      d1Mm = 0.0, d2Mm = 0.0;
        double      roundness = 0.0;    // 圆: 短轴/长轴
        double      aspect = 0.0;       // 矩形: 长/短
        double      angleDeg = 0.0;     // 矩形倾角
        double      areaPx = 0.0;
        cv::Point2f center;
        cv::RotatedRect rect;
        bool        judged = false;
        bool        ok = false;
    };

    explicit MeasurePage(QWidget *parent = nullptr);
    ~MeasurePage();

    // 供 UI 槽与测试调用
    bool loadImageFile(const QString &path, QString *error = nullptr);
    void reloadScale();                       // 从 visioninspect.ini 读取 px/mm
    bool measureImage(QString *message = nullptr);   // 分割 + 测量 + 刷新
    bool judgeTarget(int index0, double nominalMm, double tolMm, QString *message = nullptr);

    double pxPerMm() const { return m_pxPerMm; }
    const std::vector<Measurement> &measurements() const { return m_items; }

private slots:
    void onOpenImage();
    void onSegChanged(int value);
    void onJudgeClicked();

private:
    cv::Mat segmentForeground(const cv::Mat &src) const;
    void annotate();
    void updateTable();
    void updateInfo(const QString &extra = QString());
    void showImage(const cv::Mat &mat, const QString &info);

    Ui::MeasurePage *ui;

    cv::Mat m_src;       // 原图
    cv::Mat m_result;    // 标注图
    QString m_sourceName;
    double  m_pxPerMm = 0.0;
    int     m_segThresh = 85;      // 灵敏度阈值（HSV 距离）
    std::vector<Measurement> m_items;
};

#endif // MEASUREPAGE_H
