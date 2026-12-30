#ifndef DEFECTPAGE_H
#define DEFECTPAGE_H

#include <QWidget>
#include <QStringList>
#include "defectdetector.h"

QT_BEGIN_NAMESPACE
namespace Ui { class DefectPage; }
QT_END_NAMESPACE

// 阶段三：缺陷检测页
class DefectPage : public QWidget
{
    Q_OBJECT
public:
    explicit DefectPage(QWidget *parent = nullptr);
    ~DefectPage();

    bool loadImageFile(const QString &path, QString *error = nullptr);
    DefectResult detectCurrent();
    QString runBatchEvaluation(QString *summary = nullptr);
    const DefectResult &currentResult() const { return m_last; }

private slots:
    void onOpenImage();
    void onBatchEval();

private:
    void showImage(const cv::Mat &mat, const QString &info);
    QString findSamplesDir() const;

    Ui::DefectPage *ui;
    cv::Mat m_src;
    cv::Mat m_annotated;
    QString m_sourceName;
    DefectResult m_last;
};

#endif // DEFECTPAGE_H
