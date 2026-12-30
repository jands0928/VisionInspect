#ifndef IMAGECANVAS_H
#define IMAGECANVAS_H

#include <QWidget>
#include <QImage>
#include <QPointF>

// 图像画布：
//   - 等比缩放显示一张 QImage（居中、留 4px 边）
//   - 鼠标在图上按下-拖动-抬起画一条线段，坐标以「图像像素」保存，可换算回物理长度
//   - 绘制线段、端点、像素长度标签
// 后续几何测量/缺陷 ROI 也复用这个画布。
class ImageCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit ImageCanvas(QWidget *parent = nullptr);

    void setImage(const QImage &img);
    void clearImage();
    QImage image() const { return m_image; }

    // 直接设置/清除线段（图像坐标系）
    void setLine(const QPointF &p1, const QPointF &p2);
    void clearLine();
    bool hasLine() const { return m_hasLine; }
    double lineLengthPx() const;

signals:
    void lineChanged(double lengthPx);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateLayout();                               // 计算显示区域与缩放
    QPointF widgetToImage(const QPointF &wp) const;    // 控件坐标 -> 图像坐标
    QPointF imageToWidget(const QPointF &ip) const;    // 图像坐标 -> 控件坐标
    bool insideImage(const QPointF &ip) const;

    QImage  m_image;
    QRectF  m_imgRect;      // 图像在控件中的显示矩形
    double  m_scale = 1.0;  // 图像像素 -> 控件像素

    bool    m_hasLine = false;
    bool    m_dragging = false;
    QPointF m_p1, m_p2;     // 图像坐标系
};

#endif // IMAGECANVAS_H
