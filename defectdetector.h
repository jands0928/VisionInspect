#ifndef DEFECTDETECTOR_H
#define DEFECTDETECTOR_H

#include <QString>
#include <opencv2/opencv.hpp>

// 缺陷检测结果
struct DefectResult {
    QString type;      // ok / ng_scratch / ng_stain / ng_chip / ng_hole / ng_tear
    QString nameZh;    // 正常 / 划痕 / 污点 / 缺角 / 小孔 / 破损
    bool    isNG = false;
    int     defectCount = 0;   // 检测到的缺陷处数

    // 特征（用于界面展示与调试）
    double pieceArea = 0.0;
    double missA = 0.0, missEl = 0.0, missMeanRes = 0.0; // 轮廓缺失（缺角/破损），missMeanRes: 缺失区平均残差（>0 露白纸，<0 墨渍）
    double darkA = 0.0, darkEl = 0.0, darkPeak = 0.0, darkNear = 0.0;
    double brightA = 0.0, brightEl = 0.0, brightPeak = 0.0, brightNear = 0.0;
    double bdA = 0.0, bdEl = 0.0, bdPeak = 0.0; // 含边界带的厚暗块（角部污点等）

    QString toString() const;
};

// 规则版缺陷检测器（纯 OpenCV，不依赖模型）：
//   1) 纹理能量掩膜定位印刷工件（印刷网点高频能量 > 纸面）
//   2) 工件凸包 - 掩膜 = 轮廓缺失 -> 缺角 / 破损
//   3) 工件内部二次曲面拟合去光照/阴影，残差提取暗缺陷（划痕/污点/小孔）与亮缺陷
//   4) 形状特征（面积比例、PCA 伸长率、残差峰值、是否贴边）按规则分类
class DefectDetector
{
public:
    static DefectResult analyze(const cv::Mat &src, cv::Mat *annotated = nullptr);
};

#endif // DEFECTDETECTOR_H
