#include "defectdetector.h"

#include <QDebug>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace cv;

namespace {

struct CompInfo {
    bool   valid = false;
    double areaRatio = 0.0;
    double elong = 0.0;
    double peak = 0.0;   // 暗缺陷: max(-resid)；亮缺陷: max(resid)
    double meanResid = 0.0;
    int    near = 0;
    Rect   box;          // 工作分辨率下的包围盒
};

struct Comp2 {
    double area;
    CompInfo info;
};

// 对二值掩膜求连通域，按面积降序返回前 2 个（过滤面积过小/过大）
std::vector<CompInfo> componentFeatures(const Mat &mask, double pieceArea, double minPx,
                                        const Mat &resid, bool isDark, const Mat &E2)
{
    std::vector<CompInfo> out;
    Mat lab, stats, cents;
    int n = connectedComponentsWithStats(mask, lab, stats, cents, 8, CV_32S);
    std::vector<Comp2> tmp;
    for (int i = 1; i < n; ++i) {
        const double a = stats.at<int>(i, CC_STAT_AREA);
        if (a < minPx || a > pieceArea * 0.15) {
            continue;
        }
        const int x = stats.at<int>(i, CC_STAT_LEFT);
        const int y = stats.at<int>(i, CC_STAT_TOP);
        const int w = stats.at<int>(i, CC_STAT_WIDTH);
        const int h = stats.at<int>(i, CC_STAT_HEIGHT);

        double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
        double peak = 0, sumR = 0;
        int cnt = 0;
        for (int yy = y; yy < y + h; ++yy) {
            const int *pl = lab.ptr<int>(yy);
            const float *pr = resid.ptr<float>(yy);
            for (int xx = x; xx < x + w; ++xx) {
                if (pl[xx] != i) {
                    continue;
                }
                sx += xx; sy += yy;
                sxx += double(xx) * xx; syy += double(yy) * yy; sxy += double(xx) * yy;
                ++cnt;
                const double r = pr[xx];
                sumR += r;
                peak = std::max(peak, isDark ? -r : r);
            }
        }
        if (cnt < 3) {
            continue;
        }
        const double mx = sx / cnt, my = sy / cnt;
        const double vx = sxx / cnt - mx * mx, vy = syy / cnt - my * my, vxy = sxy / cnt - mx * my;
        const double tr = vx + vy, det = vx * vy - vxy * vxy;
        const double disc = std::sqrt(std::max(0.0, tr * tr / 4 - det));
        const double l1 = tr / 2 + disc, l2 = tr / 2 - disc;
        const double elong = std::sqrt(std::max(l1, 1e-6) / std::max(l2, 1e-6));

        CompInfo ci;
        ci.valid = true;
        ci.areaRatio = a / pieceArea;
        ci.elong = elong;
        ci.peak = peak;
        ci.meanResid = sumR / cnt;
        ci.box = Rect(x, y, w, h);
        const int ix = std::min(std::max(0, int(std::lround(mx))), E2.cols - 1);
        const int iy = std::min(std::max(0, int(std::lround(my))), E2.rows - 1);
        ci.near = E2.at<uchar>(iy, ix) ? 0 : 1;
        tmp.push_back({a, ci});
    }
    std::sort(tmp.begin(), tmp.end(), [](const Comp2 &a, const Comp2 &b) { return a.area > b.area; });
    for (size_t i = 0; i < tmp.size() && i < 8; ++i) {
        out.push_back(tmp[i].info);
    }
    return out;
}

// 连通域最大者信息（mask 为单通道 8U）
CompInfo largestComp(const Mat &mask, double pieceArea, const Rect *search)
{
    CompInfo ci;
    Mat lab, stats, cents;
    int n = connectedComponentsWithStats(mask, lab, stats, cents, 8, CV_32S);
    double best = 0;
    for (int i = 1; i < n; ++i) {
        const double a = stats.at<int>(i, CC_STAT_AREA);
        if (a > best) {
            best = a;
            ci.valid = true;
            ci.areaRatio = a / pieceArea;
            ci.box = Rect(stats.at<int>(i, CC_STAT_LEFT), stats.at<int>(i, CC_STAT_TOP),
                          stats.at<int>(i, CC_STAT_WIDTH), stats.at<int>(i, CC_STAT_HEIGHT));
        }
    }
    Q_UNUSED(search);
    return ci;
}

} // namespace

QString DefectResult::toString() const
{
    QString s = QStringLiteral("类型=%1  缺陷处数=%2  面积比: 缺失=%3 暗=%4 亮=%5 边界暗块=%6  暗伸长=%7 暗峰值=%8")
        .arg(nameZh).arg(defectCount)
        .arg(missA, 0, 'f', 4).arg(darkA, 0, 'f', 4).arg(brightA, 0, 'f', 4).arg(bdA, 0, 'f', 4)
        .arg(darkEl, 0, 'f', 1).arg(darkPeak, 0, 'f', 1);
    return s;
}

DefectResult DefectDetector::analyze(const Mat &srcIn, Mat *annotated)
{
    DefectResult res;
    res.type = QStringLiteral("ok");
    res.nameZh = QStringLiteral("正常");

    if (srcIn.empty()) {
        return res;
    }

    Mat bgr;
    if (srcIn.channels() == 1) {
        cvtColor(srcIn, bgr, COLOR_GRAY2BGR);
    } else {
        bgr = srcIn;
    }
    const int origW = bgr.cols, origH = bgr.rows;

    // 工作分辨率：最长边 800（与离线评估特征提取一致，速度也快）
    double wscale = 1.0;
    Mat work = bgr;
    const int maxSide = std::max(origW, origH);
    if (maxSide > 800) {
        wscale = 800.0 / double(maxSide);
        resize(bgr, work, Size(), wscale, wscale, INTER_AREA);
    }
    Mat gray;
    cvtColor(work, gray, COLOR_BGR2GRAY);
    Mat g32;
    gray.convertTo(g32, CV_32F);
    const int H0 = g32.rows, W0 = g32.cols;

    // ---------- 1) 纹理能量掩膜定位工件 ----------
    Mat blur, hf, en;
    GaussianBlur(g32, blur, Size(0, 0), 3.0);
    absdiff(g32, blur, hf);
    boxFilter(hf, en, -1, Size(15, 15));
    Mat mask;
    threshold(en, mask, 3.0, 255, THRESH_BINARY);
    mask.convertTo(mask, CV_8U);
    morphologyEx(mask, mask, MORPH_OPEN, getStructuringElement(MORPH_ELLIPSE, Size(3, 3)), Point(-1, -1), 2);
    morphologyEx(mask, mask, MORPH_CLOSE, getStructuringElement(MORPH_ELLIPSE, Size(3, 3)), Point(-1, -1), 5);

    std::vector<std::vector<Point>> cs;
    findContours(mask, cs, RETR_EXTERNAL, CHAIN_APPROX_NONE);
    if (cs.empty()) {
        if (annotated) *annotated = bgr.clone();
        return res;
    }
    int bi = 0;
    for (size_t i = 1; i < cs.size(); ++i) {
        if (contourArea(cs[i]) > contourArea(cs[bi])) {
            bi = int(i);
        }
    }
    if (contourArea(cs[bi]) < 10000) {
        if (annotated) *annotated = bgr.clone();
        return res;
    }
    Mat Mmask(gray.size(), CV_8UC1, Scalar(0));
    drawContours(Mmask, cs, bi, Scalar(255), FILLED);
    std::vector<Point> hullPts;
    convexHull(cs[bi], hullPts);
    Mat Hmask(gray.size(), CV_8UC1, Scalar(0));
    drawContours(Hmask, std::vector<std::vector<Point>>{hullPts}, 0, Scalar(255), FILLED);
    const double pieceArea = contourArea(hullPts);
    const double pieceSize = std::sqrt(4.0 * pieceArea / CV_PI);
    res.pieceArea = pieceArea;
    if (pieceArea < 1000) {
        if (annotated) *annotated = bgr.clone();
        return res;
    }

    // ---------- 2) 轮廓缺失（缺角 / 破损） ----------
    Mat miss;
    bitwise_and(Hmask, ~Mmask, miss);
    const int k = std::max(2, int(std::lround(pieceSize * 0.008)));
    morphologyEx(miss, miss, MORPH_OPEN, getStructuringElement(MORPH_RECT, Size(k, k)));
    CompInfo missInfo = largestComp(miss, pieceArea, nullptr);
    if (missInfo.valid) {
        // 用最小外接矩形求伸长率
        std::vector<Point> pts;
        findNonZero(miss, pts);
        if (pts.size() >= 3) {
            RotatedRect rr = minAreaRect(pts);
            const double a1 = std::max(rr.size.width, rr.size.height);
            const double a2 = std::min(rr.size.width, rr.size.height);
            res.missEl = a1 / std::max(1.0, a2 * 2.5); // 用长宽比近似 PCA 伸长（阈值规则 0.015 基于面积，不受影响）
        }
        res.missA = missInfo.areaRatio;
    }
    // 用 bbox 长宽比更贴近离线特征的 PCA 伸长率（离线 missEl 用 PCA），这里直接用 bbox 长宽比即可
    if (missInfo.valid) {
        const double l = std::max(missInfo.box.width, missInfo.box.height);
        const double s = std::max(1, std::min(missInfo.box.width, missInfo.box.height));
        res.missEl = l / double(s);
    }

    // ---------- 3) 内部缺陷：二次曲面拟合去光照 ----------
    const int margin = std::max(4, int(pieceSize * 0.06));
    Mat E;
    erode(Hmask, E, getStructuringElement(MORPH_ELLIPSE, Size(2 * margin + 1, 2 * margin + 1)));

    std::vector<int> pxs, pys;
    std::vector<double> vals;
    for (int y = 0; y < H0; ++y) {
        const uchar *pe = E.ptr<uchar>(y);
        const float *pg = g32.ptr<float>(y);
        for (int x = 0; x < W0; ++x) {
            if (pe[x]) {
                pxs.push_back(x); pys.push_back(y); vals.push_back(pg[x]);
            }
        }
    }
    if (vals.size() < 50) {
        if (annotated) *annotated = bgr.clone();
        return res;
    }
    const int N = int(vals.size());
    std::vector<double> xv(N), yv(N);
    for (int i = 0; i < N; ++i) {
        xv[i] = (pxs[i] - W0 / 2.0) / (W0 / 2.0);
        yv[i] = (pys[i] - H0 / 2.0) / (H0 / 2.0);
    }
    std::vector<uchar> sel(N, 1);
    double coef[6] = {0};
    for (int iter = 0; iter < 4; ++iter) {
        double ATA[6][6] = {{0}}, ATb[6] = {0};
        for (int i = 0; i < N; ++i) {
            if (!sel[i]) continue;
            const double x = xv[i], y = yv[i];
            const double f[6] = {1, x, y, x * x, x * y, y * y};
            const double v = vals[i];
            for (int a = 0; a < 6; ++a) {
                ATb[a] += f[a] * v;
                for (int b = 0; b < 6; ++b) {
                    ATA[a][b] += f[a] * f[b];
                }
            }
        }
        Mat A(6, 6, CV_64F), b(6, 1, CV_64F);
        for (int a = 0; a < 6; ++a) {
            b.at<double>(a, 0) = ATb[a];
            for (int c2 = 0; c2 < 6; ++c2) {
                A.at<double>(a, c2) = ATA[a][c2];
            }
        }
        Mat sol;
        solve(A, b, sol, DECOMP_SVD);
        for (int a = 0; a < 6; ++a) coef[a] = sol.at<double>(a, 0);
        for (int i = 0; i < N; ++i) {
            const double x = xv[i], y = yv[i];
            const double fit = coef[0] + coef[1] * x + coef[2] * y + coef[3] * x * x + coef[4] * x * y + coef[5] * y * y;
            sel[i] = (vals[i] - fit > -12.0) ? 1 : 0;
        }
    }
    Mat resid(H0, W0, CV_32F, Scalar(0));
    // 先把凸包内所有像素的残差算出来（不只内部 E）：用于边界厚暗块（角部污点）检测
    for (int y = 0; y < H0; ++y) {
        const uchar *ph = Hmask.ptr<uchar>(y);
        const float *pg = g32.ptr<float>(y);
        float *pr = resid.ptr<float>(y);
        const double yn = (y - H0 / 2.0) / (H0 / 2.0);
        for (int x = 0; x < W0; ++x) {
            if (!ph[x]) continue;
            const double xn = (x - W0 / 2.0) / (W0 / 2.0);
            const double fit = coef[0] + coef[1] * xn + coef[2] * yn + coef[3] * xn * xn + coef[4] * xn * yn + coef[5] * yn * yn;
            pr[x] = float(pg[x] - fit);
        }
    }
    Mat dm, bm;
    threshold(resid, dm, -25.0f, 255, THRESH_BINARY_INV);
    threshold(resid, bm, 15.0f, 255, THRESH_BINARY);
    dm.convertTo(dm, CV_8U);
    bm.convertTo(bm, CV_8U);
    dm &= E;
    bm &= E;

    Mat E2;
    erode(Hmask, E2, getStructuringElement(MORPH_ELLIPSE, Size(2 * int(pieceSize * 0.10) + 1, 2 * int(pieceSize * 0.10) + 1)));
    const double minPx = std::max(8.0, pieceArea * 0.00003);
    const auto df = componentFeatures(dm, pieceArea, minPx, resid, true, E2);
    const auto bf = componentFeatures(bm, pieceArea, minPx, resid, false, E2);

    // 缺失区域的残差均值：缺角是纸被撕掉露白纸（残差为正），边缘墨渍则是暗墨（残差为负）
    if (missInfo.valid) {
        double sum = 0.0; int cnt = 0;
        for (int yy = 0; yy < H0; ++yy) {
            const uchar *pm = miss.ptr<uchar>(yy);
            const float *pr = resid.ptr<float>(yy);
            for (int xx = 0; xx < W0; ++xx) {
                if (pm[xx]) { sum += pr[xx]; ++cnt; }
            }
        }
        if (cnt > 0) res.missMeanRes = sum / cnt;
    }

    // 边界厚暗块：整个凸包内残差<-25 后，用较大核开运算去掉细黑印刷轮廓，
    // 剩下的厚块就是压在边缘/角部的污点或粗暗缺陷
    Mat darkH;
    threshold(resid, darkH, -25.0f, 255, THRESH_BINARY_INV);
    darkH.convertTo(darkH, CV_8U);
    darkH &= Hmask;
    const int kb2 = std::max(3, int(std::lround(pieceSize * 0.022)));
    Mat openedBd;
    morphologyEx(darkH, openedBd, MORPH_OPEN, getStructuringElement(MORPH_RECT, Size(kb2, kb2)));
    CompInfo bdInfo = largestComp(openedBd, pieceArea, nullptr);
    Rect bdBox;
    if (bdInfo.valid) {
        cv::Mat pts;
        // 用 bbox 的 PCA 不行，直接用包围盒长宽比近似伸长率
        const double l = std::max(bdInfo.box.width, bdInfo.box.height);
        const double s2 = std::max(1, std::min(bdInfo.box.width, bdInfo.box.height));
        res.bdEl = l / double(s2);
        // 峰值残差
        double peak = 0.0;
        for (int yy = bdInfo.box.y; yy < bdInfo.box.y + bdInfo.box.height; ++yy) {
            const uchar *po = openedBd.ptr<uchar>(yy);
            const float *pr = resid.ptr<float>(yy);
            for (int xx = bdInfo.box.x; xx < bdInfo.box.x + bdInfo.box.width; ++xx) {
                if (po[xx]) peak = std::max(peak, double(-pr[xx]));
            }
        }
        res.bdA = bdInfo.areaRatio;
        res.bdPeak = peak;
        bdBox = bdInfo.box;
    }

    CompInfo darkBest, brightBest;
    if (!df.empty()) {
        darkBest = df[0];
        res.darkA = darkBest.areaRatio;
        res.darkEl = darkBest.elong;
        res.darkPeak = darkBest.peak;
        res.darkNear = darkBest.near;
    }
    if (!bf.empty()) {
        brightBest = bf[0];
        res.brightA = brightBest.areaRatio;
        res.brightEl = brightBest.elong;
        res.brightPeak = brightBest.peak;
        res.brightNear = brightBest.near;
    }

    // ---------- 4) 规则分类 ----------
    const bool hole0 = (res.darkNear == 0 && res.darkA <= 0.0015 && res.darkEl < 4.0 &&
                        ((res.darkPeak > 60.0 && res.darkA > 0.00005) ||
                         (res.darkPeak > 40.0 && res.brightA > 0.0002)));
    const bool hole1 = (res.darkNear == 1 && res.missA < 0.001 &&
                        res.darkA > 0.00005 && res.darkA < 0.0008 && res.darkEl < 4.0 &&
                        res.darkPeak > 45.0 && res.darkPeak < 90.0);
    if (res.missA > 0.025) {
        res.type = "ng_tear"; res.nameZh = QStringLiteral("破损/裂纹");
    } else if (res.bdPeak > 80.0 && res.bdA > 0.0015 && res.darkEl < 4.0) {
        res.type = "ng_stain"; res.nameZh = QStringLiteral("污点/污渍");
    } else if (hole0 || hole1) {
        res.type = "ng_hole"; res.nameZh = QStringLiteral("小孔/麻点");
    } else if (res.missA > 0.0015) {
        if (res.missEl > 15.0 && res.brightA > 0.0008 && res.brightEl > 5.0) {
            res.type = "ng_tear"; res.nameZh = QStringLiteral("破损/裂纹");
        } else if (res.missA < 0.006 && res.darkEl >= 4.0 && res.darkEl <= 8.0 && res.darkPeak > 160.0) {
            res.type = "ng_tear"; res.nameZh = QStringLiteral("破损/裂纹");
        } else {
            res.type = "ng_chip"; res.nameZh = QStringLiteral("缺角");
        }
    } else if (res.darkPeak > 80.0 && res.darkA > 0.0015) {
        if (res.darkEl > 8.0) {
            res.type = "ng_scratch"; res.nameZh = QStringLiteral("划痕");
        } else {
            res.type = "ng_stain"; res.nameZh = QStringLiteral("污点/污渍");
        }
    } else if (res.brightA > 0.0002 && res.brightPeak > 20.0) {
        res.type = "ng_chip"; res.nameZh = QStringLiteral("缺角");
    } else {
        res.type = "ok"; res.nameZh = QStringLiteral("正常");
    }
    res.isNG = (res.type != "ok");

    // ---------- 4.5) 统计缺陷处数（与下方标注逻辑一致，无标注图时也生效） ----------
    if (res.isNG) {
        int cnt = 0;
        if (res.type == "ng_scratch" || res.type == "ng_stain" || res.type == "ng_hole") {
            if (!df.empty()) {
                for (const auto &c : df) {
                    if (c.areaRatio >= std::max(0.0002, df[0].areaRatio * 0.25)) ++cnt;
                }
                if (cnt == 0 && bdInfo.valid) cnt = 1;
                if (cnt == 0 && !bf.empty()) cnt = 1;
            } else if (bdInfo.valid) {
                cnt = 1;
            } else if (!bf.empty()) {
                cnt = 1;
            }
        } else if (res.type == "ng_tear" || res.type == "ng_chip") {
            if (missInfo.valid && res.missA > 0.0004) {
                Mat lm, sm, cm;
                int nm = connectedComponentsWithStats(miss, lm, sm, cm, 8, CV_32S);
                for (int i = 1; i < nm; ++i) {
                    if (sm.at<int>(i, CC_STAT_AREA) / pieceArea >= 0.0004) ++cnt;
                }
            }
            if (cnt == 0) cnt = int(bf.size());
            if (cnt == 0 && !df.empty()) cnt = 1;
        }
        res.defectCount = cnt;
    }

    // ---------- 5) 绘制标注（原图分辨率） ----------
    if (annotated) {
        Mat out = bgr.clone();
        const double s = 1.0 / wscale;
        const int maxSideO = std::max(origW, origH);
        const int thick = std::max(2, int(std::lround(maxSideO / 500.0)));
        const double fscale = std::max(0.55, maxSideO / 2100.0);

        if (res.isNG) {
            // 收集该类型对应的所有缺陷框（多缺陷全部标出）
            std::vector<Rect> boxes;
            if (res.type == "ng_scratch" || res.type == "ng_stain" || res.type == "ng_hole") {
                for (const auto &c : df) {
                    if (c.areaRatio >= std::max(0.0002, df[0].areaRatio * 0.25)) boxes.push_back(c.box);
                }
                if (boxes.empty() && bdInfo.valid) boxes.push_back(bdBox);
                if (boxes.empty() && !bf.empty()) boxes.push_back(bf[0].box);
            } else if (res.type == "ng_tear" || res.type == "ng_chip") {
                if (missInfo.valid && res.missA > 0.0004) {
                    // 所有达到阈值的缺失连通域
                    Mat lm, sm, cm;
                    int nm = connectedComponentsWithStats(miss, lm, sm, cm, 8, CV_32S);
                    for (int i = 1; i < nm; ++i) {
                        if (sm.at<int>(i, CC_STAT_AREA) / pieceArea >= 0.0004) {
                            boxes.push_back(Rect(sm.at<int>(i, CC_STAT_LEFT), sm.at<int>(i, CC_STAT_TOP),
                                                 sm.at<int>(i, CC_STAT_WIDTH), sm.at<int>(i, CC_STAT_HEIGHT)));
                        }
                    }
                }
                if (boxes.empty()) {
                    for (const auto &c : bf) boxes.push_back(c.box);
                }
                if (boxes.empty() && !df.empty()) boxes.push_back(df[0].box);
            }
            res.defectCount = int(boxes.size());
            bool first = true;
            for (const Rect &box : boxes) {
                Rect rb(int(box.x * s), int(box.y * s), int(box.width * s), int(box.height * s));
                rb = rb - Size(thick * 3, thick * 3);
                rb &= Rect(0, 0, origW, origH);
                rectangle(out, rb, Scalar(0, 0, 255), thick + 1);
                if (first) {
                    int base = 0;
                    QString t = "NG: " + res.type.mid(3).toUpper();
                    if (boxes.size() > 1) t += QStringLiteral(" x%1").arg(boxes.size());
                    const std::string tag = t.toStdString();
                    const Size ts = getTextSize(tag, FONT_HERSHEY_SIMPLEX, fscale, thick, &base);
                    int ty = rb.y - 10;
                    if (ty - ts.height < 0) ty = rb.y + rb.height + ts.height + 10;
                    rectangle(out, Point(rb.x, ty - ts.height - 4), Point(rb.x + ts.width + 6, ty + base + 2),
                              Scalar(0, 0, 0), -1);
                    putText(out, tag, Point(rb.x + 3, ty), FONT_HERSHEY_SIMPLEX, fscale,
                            Scalar(0, 0, 255), thick, LINE_AA);
                    first = false;
                }
            }
        } else {
        }
        // 画工件凸包（缩放回原图）
        std::vector<Point> hpScaled;
        hpScaled.reserve(hullPts.size());
        for (const Point &p : hullPts) {
            hpScaled.emplace_back(int(std::lround(p.x * s)), int(std::lround(p.y * s)));
        }
        polylines(out, hpScaled, true, res.isNG ? Scalar(0, 0, 255) : Scalar(0, 180, 0), thick, LINE_AA);
        *annotated = out;
    }

    qDebug() << "defect analyze:" << res.type << "missA" << res.missA << "darkA" << res.darkA
             << "darkPeak" << res.darkPeak << "brightA" << res.brightA;
    return res;
}
