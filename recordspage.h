#ifndef RECORDSPAGE_H
#define RECORDSPAGE_H

#include <QWidget>

QT_BEGIN_NAMESPACE
namespace Ui { class RecordsPage; }
QT_END_NAMESPACE

// 阶段四：检测记录页（SQLite 历史 + 统计 + CSV 导出）
class RecordsPage : public QWidget
{
    Q_OBJECT
public:
    explicit RecordsPage(QWidget *parent = nullptr);
    ~RecordsPage();

    void refresh();
    bool exportCsv(const QString &path, QString *error = nullptr);

private slots:
    void onRefresh();
    void onExport();
    void onClear();

private:
    Ui::RecordsPage *ui;
};

#endif // RECORDSPAGE_H
