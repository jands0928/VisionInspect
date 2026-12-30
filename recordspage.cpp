#include "recordspage.h"
#include "ui_recordspage.h"
#include "inspectiondb.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QMap>
#include <QDebug>

RecordsPage::RecordsPage(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::RecordsPage)
{
    ui->setupUi(this);
    ui->tableRecords->verticalHeader()->setVisible(false);
    ui->tableRecords->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tableRecords->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->tableRecords->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);

    connect(ui->btnRefresh, &QPushButton::clicked, this, &RecordsPage::onRefresh);
    connect(ui->btnExport,  &QPushButton::clicked, this, &RecordsPage::onExport);
    connect(ui->btnClear,   &QPushButton::clicked, this, &RecordsPage::onClear);

    refresh();
}

RecordsPage::~RecordsPage()
{
    delete ui;
}

void RecordsPage::refresh()
{
    const QList<InspectionDb::Record> recs = InspectionDb::instance().recentRecords(200);

    int ngCount = 0;
    QMap<QString, int> typeCount;
    for (const auto &r : recs) {
        if (r.isNG) {
            ++ngCount;
            typeCount[r.nameZh] += 1;
        }
    }
    const int total = recs.size();
    const int okCount = total - ngCount;
    const double rate = total > 0 ? 100.0 * okCount / total : 0.0;

    QStringList typeParts;
    for (auto it = typeCount.begin(); it != typeCount.end(); ++it) {
        typeParts << QStringLiteral("%1 %2").arg(it.key()).arg(it.value());
    }
    ui->lblSummary->setText(
        QStringLiteral("历史记录（最近 %1 条）：OK %2 条，NG %3 条，合格率 %4%  |  缺陷分布：%5")
            .arg(total).arg(okCount).arg(ngCount)
            .arg(rate, 0, 'f', 1)
            .arg(typeParts.isEmpty() ? QStringLiteral("无") : typeParts.join(QStringLiteral("、"))));

    ui->tableRecords->setRowCount(total);
    for (int i = 0; i < total; ++i) {
        const auto &r = recs[i];
        auto setCell = [&](int col, const QString &text, const QColor &color = QColor("#1e293b")) {
            QTableWidgetItem *it = new QTableWidgetItem(text);
            it->setTextAlignment(Qt::AlignCenter);
            it->setForeground(color);
            ui->tableRecords->setItem(i, col, it);
        };
        setCell(0, r.time);
        setCell(1, r.image);
        setCell(2, r.isNG ? r.nameZh : QStringLiteral("—"));
        setCell(3, r.isNG ? QStringLiteral("NG") : QStringLiteral("OK"),
                r.isNG ? QColor("#dc2626") : QColor("#059669"));
        setCell(4, QString::number(r.missA, 'f', 4));
        setCell(5, QString::number(r.darkA, 'f', 4));
        setCell(6, QString::number(r.brightA, 'f', 4));
    }
}

bool RecordsPage::exportCsv(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);
    out << QChar(0xFEFF); // UTF-8 BOM，Excel 打开不乱码
    out << "时间,图片,类型代码,缺陷类型,判定,缺失面积比,暗缺陷面积比,亮缺陷面积比\n";
    const auto recs = InspectionDb::instance().recentRecords(10000);
    for (const auto &r : recs) {
        out << r.time << ',' << r.image << ',' << r.type << ',' << r.nameZh << ','
            << (r.isNG ? "NG" : "OK") << ','
            << QString::number(r.missA, 'f', 5) << ','
            << QString::number(r.darkA, 'f', 5) << ','
            << QString::number(r.brightA, 'f', 5) << '\n';
    }
    f.close();
    return true;
}

void RecordsPage::onRefresh()
{
    refresh();
}

void RecordsPage::onExport()
{
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出检测记录 CSV"),
        QDir::home().filePath(QStringLiteral("inspection_records.csv")),
        QStringLiteral("CSV 文件 (*.csv)"));
    if (path.isEmpty()) {
        return;
    }
    if (!path.endsWith(".csv", Qt::CaseInsensitive)) {
        path += ".csv";
    }
    QString err;
    if (!exportCsv(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), err);
        return;
    }
    QMessageBox::information(this, QStringLiteral("导出成功"), QStringLiteral("已导出到：\n%1").arg(path));
}

void RecordsPage::onClear()
{
    const auto ans = QMessageBox::question(
        this, QStringLiteral("清空记录"), QStringLiteral("确定清空全部检测记录吗？（不可恢复）"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ans != QMessageBox::Yes) {
        return;
    }
    QString err;
    if (!InspectionDb::instance().clearRecords(&err)) {
        QMessageBox::warning(this, QStringLiteral("清空失败"), err);
        return;
    }
    refresh();
}
