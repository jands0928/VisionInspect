#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

// 主窗口：QTabWidget 装载各功能页
//   页 1 图像与标定（CalibPage，阶段一，已完成）
//   页 2 几何测量（占位，下一阶段）
//   页 3 缺陷检测（占位，下一阶段）
//   页 4 检测记录（占位，下一阶段）
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    Ui::MainWindow *ui;
};

#endif // MAINWINDOW_H
