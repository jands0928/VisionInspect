#ifndef INSPECTIONDB_H
#define INSPECTIONDB_H

#include <QList>
#include <QString>
#include <QSqlDatabase>

// 检测记录库（SQLite 单例，exe 同目录 visioninspect.db）
//   records: 每次单张缺陷检测写入一条（时间、图片、类型、判定、关键特征）
class InspectionDb
{
public:
    struct Record {
        int     id = 0;
        QString time;
        QString image;
        QString type;      // ok / ng_scratch ...
        QString nameZh;    // 正常 / 划痕 ...
        bool    isNG = false;
        double  missA = 0.0;
        double  darkA = 0.0;
        double  brightA = 0.0;
    };

    static InspectionDb &instance();

    bool addRecord(const QString &image, const QString &type, const QString &nameZh,
                   bool isNG, double missA, double darkA, double brightA, QString *error = nullptr);
    QList<Record> recentRecords(int limit = 200) const;
    int totalCount() const;
    bool clearRecords(QString *error = nullptr);
    void closeDatabase();

private:
    InspectionDb();
    ~InspectionDb();
    InspectionDb(const InspectionDb &) = delete;
    InspectionDb &operator=(const InspectionDb &) = delete;

    bool openDatabase();
    bool createTables();

    QSqlDatabase m_db;
    QString      m_dbPath;
};

#endif // INSPECTIONDB_H
