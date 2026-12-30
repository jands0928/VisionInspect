#include "imagecanvas.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QLineF>
#include <algorithm>
#include <cmath>

ImageCanvas::ImageCanvas(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(480, 420);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(false);
    setCursor(Qt::CrossCursor);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

void ImageCanvas::setImage(const QImage &img)
{
    m_image = img;
    m_hasLine = false;
    m_dragging = false;
    emit lineChanged(0.0);
    update();
}

void ImageCanvas::clearImage()
{
    m_image = QImage();
    m_hasLine = false;
    m_dragging = false;
    emit lineChanged(0.0);
    update();
}

void ImageCanvas::setLine(const QPointF &p1, const QPointF &p2)
{
    m_p1 = p1;
    m_p2 = p2;
    m_hasLine = true;
    update();
    emit lineChanged(lineLengthPx());
}

void ImageCanvas::clearLine()
{
    m_hasLine = false;
    m_dragging = false;
    update();
    emit lineChanged(0.0);
}

double ImageCanvas::lineLengthPx() const
{
    if (!m_hasLine) {
        return 0.0;
    }
    return QLineF(m_p1, m_p2).length();
}

void ImageCanvas::updateLayout()
{
    m_imgRect = QRectF(4, 4, std::max(1, width() - 8), std::max(1, height() - 8));
    if (m_image.isNull()) {
        m_scale = 1.0;
        return;
    }
    const double sw = m_imgRect.width() / double(m_image.width());
    const double sh = m_imgRect.height() / double(m_image.height());
    m_scale = std::min(sw, sh);
    const double dw = m_image.width() * m_scale;
    const double dh = m_image.height() * m_scale;
    m_imgRect = QRectF(m_imgRect.center().x() - dw / 2.0,
                       m_imgRect.center().y() - dh / 2.0, dw, dh);
}

QPointF ImageCanvas::widgetToImage(const QPointF &wp) const
{
    if (m_scale <= 0.0) {
        return QPointF();
    }
    return QPointF((wp.x() - m_imgRect.x()) / m_scale,
                   (wp.y() - m_imgRect.y()) / m_scale);
}

QPointF ImageCanvas::imageToWidget(const QPointF &ip) const
{
    return QPointF(m_imgRect.x() + ip.x() * m_scale,
                   m_imgRect.y() + ip.y() * m_scale);
}

bool ImageCanvas::insideImage(const QPointF &ip) const
{
    if (m_image.isNull()) {
        return false;
    }
    return ip.x() >= 0 && ip.y() >= 0 && ip.x() <= m_image.width() && ip.y() <= m_image.height();
}

void ImageCanvas::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // 背景与边框
    p.fillRect(rect(), QColor("#ffffff"));
    p.setPen(QPen(QColor("#cbd5e1"), 1));
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 8, 8);

    updateLayout();

    if (m_image.isNull()) {
        p.setPen(QColor("#94a3b8"));
        QFont f(QStringLiteral("Microsoft YaHei UI"));
        f.setPointSize(11);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap,
                   QStringLiteral("点击右侧「打开图片」或「打开摄像头」\n"
                                  "加载含参照物的图片后，在图上沿已知长度拖一条线完成比例标定"));
        return;
    }

    p.drawImage(m_imgRect, m_image);

    if (!m_hasLine) {
        return;
    }

    const QPointF w1 = imageToWidget(m_p1);
    const QPointF w2 = imageToWidget(m_p2);

    // 先画深色描边，再画亮黄线，任何背景上都看得清
    p.setPen(QPen(QColor(0, 0, 0, 180), 5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(w1, w2);
    p.setPen(QPen(QColor("#facc15"), 2.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(w1, w2);

    for (const QPointF &pt : {w1, w2}) {
        p.setPen(QPen(Qt::white, 1.5));
        p.setBrush(QColor("#dc2626"));
        p.drawEllipse(pt, 5, 5);
    }

    // 沿线中点显示像素长度
    const QPointF mid = (w1 + w2) / 2.0;
    const QString text = QStringLiteral("%1 px").arg(lineLengthPx(), 0, 'f', 1);
    QFont f(QStringLiteral("Microsoft YaHei UI"));
    f.setPointSize(9);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    const QSize ts = fm.size(0, text);
    const QRectF box(mid.x() - ts.width() / 2.0 - 7, mid.y() - ts.height() / 2.0 - 4,
                     ts.width() + 14, ts.height() + 8);
    QPainterPath path;
    path.addRoundedRect(box, 4, 4);
    p.fillPath(path, QColor(0, 0, 0, 190));
    p.setPen(Qt::white);
    p.drawText(box, Qt::AlignCenter, text);
}

void ImageCanvas::mousePressEvent(QMouseEvent *event)
{
    if (m_image.isNull() || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    const QPointF ip = widgetToImage(event->position());
    if (!insideImage(ip)) {
        return;
    }
    m_dragging = true;
    m_hasLine = true;
    m_p1 = m_p2 = ip;
    update();
    emit lineChanged(lineLengthPx());
}

void ImageCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    QPointF ip = widgetToImage(event->position());
    // 拖出图像边界时钳到图像范围内
    ip.setX(std::clamp(ip.x(), 0.0, double(m_image.width())));
    ip.setY(std::clamp(ip.y(), 0.0, double(m_image.height())));
    m_p2 = ip;
    update();
    emit lineChanged(lineLengthPx());
}

void ImageCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_dragging) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    m_dragging = false;
    if (event->button() == Qt::LeftButton) {
        QPointF ip = widgetToImage(event->position());
        ip.setX(std::clamp(ip.x(), 0.0, double(m_image.width())));
        ip.setY(std::clamp(ip.y(), 0.0, double(m_image.height())));
        m_p2 = ip;
        update();
        emit lineChanged(lineLengthPx());
    }
}
