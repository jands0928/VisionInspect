#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "calibpage.h"
#include "measurepage.h"
#include "defectpage.h"
#include "recordspage.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->tabWidget->addTab(new CalibPage(this), QStringLiteral("图像与标定"));
    auto *measure = new MeasurePage(this);
    ui->tabWidget->addTab(measure, QStringLiteral("几何测量"));
    connect(ui->tabWidget, &QTabWidget::currentChanged, this,
            [measure](int index) { if (index == 1) measure->reloadScale(); });
    ui->tabWidget->addTab(new DefectPage(this), QStringLiteral("缺陷检测"));
    auto *records = new RecordsPage(this);
    ui->tabWidget->addTab(records, QStringLiteral("检测记录"));
    connect(ui->tabWidget, &QTabWidget::currentChanged, this,
            [records](int index) { if (index == 3) records->refresh(); });
}

MainWindow::~MainWindow()
{
    delete ui;
}
