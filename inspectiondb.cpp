#include "inspectiondb.h"

#include <QCoreApplication>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QDebug>

InspectionDb &InspectionDb::instance()
{
    static InspectionDb *s_instance = new InspectionDb();
    return *s_instance;
}

InspectionDb::InspectionDb()
{
    m_dbPath = QCoreApplication::applicationDirPath() + "/visioninspect.db";
    if (!openDatabase() || !createTables()) {
        qWarning() << "InspectionDb 初始化失败:" << m_dbPath;
        return;
    }
    qDebug() << "InspectionDb 就绪:" << m_dbPath;
    if (QCoreApplication::instance()) {
        QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
                         []() { InspectionDb::instance().closeDatabase(); });
    }
}

InspectionDb::~InspectionDb()
{
    closeDatabase();
}

bool InspectionDb::openDatabase()
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        qWarning() << "缺少 QSQLITE 驱动";
        return false;
    }
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("vision_conn"));
    m_db.setDatabaseName(m_dbPath);
    if (!m_db.open()) {
        qWarning() << "打开数据库失败:" << m_db.lastError().text();
        return false;
    }
    return true;
}

bool InspectionDb::createTables()
{
    QSqlQuery q(m_db);
    const QString sql = QStringLiteral(
        "CREATE TABLE IF NOT EXISTS records("
        " id INTEGER PRIMARY KEY AUTOINCREMENT,"
        " created_at TEXT NOT NULL DEFAULT (datetime('now','localtime')),"
        " image TEXT NOT NULL,"
        " type TEXT NOT NULL,"
        " name_zh TEXT NOT NULL,"
        " is_ng INTEGER NOT NULL,"
        " miss_a REAL NOT NULL DEFAULT 0,"
        " dark_a REAL NOT NULL DEFAULT 0,"
        " bright_a REAL NOT NULL DEFAULT 0)");
    if (!q.exec(sql)) {
        qWarning() << "建表失败:" << q.lastError().text();
        return false;
    }
    return true;
}

void InspectionDb::closeDatabase()
{
    if (!m_db.isValid()) {
        return;
    }
    const QString connName = m_db.connectionName();
    if (m_db.isOpen()) {
        m_db.close();
        qDebug() << "InspectionDb 连接已关闭";
    }
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(connName)) {
        QSqlDatabase::removeDatabase(connName);
    }
}

bool InspectionDb::addRecord(const QString &image, const QString &type, const QString &nameZh,
                             bool isNG, double missA, double darkA, double brightA, QString *error)
{
    if (!m_db.isOpen()) {
        if (error) *error = QStringLiteral("数据库未打开");
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "INSERT INTO records(image, type, name_zh, is_ng, miss_a, dark_a, bright_a) VALUES(?,?,?,?,?,?,?)"));
    q.bindValue(0, image);
    q.bindValue(1, type);
    q.bindValue(2, nameZh);
    q.bindValue(3, isNG ? 1 : 0);
    q.bindValue(4, missA);
    q.bindValue(5, darkA);
    q.bindValue(6, brightA);
    if (!q.exec()) {
        if (error) *error = q.lastError().text();
        return false;
    }
    return true;
}

QList<InspectionDb::Record> InspectionDb::recentRecords(int limit) const
{
    QList<Record> out;
    if (!m_db.isOpen()) {
        return out;
    }
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
        "SELECT id, created_at, image, type, name_zh, is_ng, miss_a, dark_a, bright_a "
        "FROM records ORDER BY id DESC LIMIT ?"));
    q.bindValue(0, limit);
    if (!q.exec()) {
        qWarning() << "查询检测记录失败:" << q.lastError().text();
        return out;
    }
    while (q.next()) {
        Record r;
        r.id = q.value(0).toInt();
        r.time = q.value(1).toString();
        r.image = q.value(2).toString();
        r.type = q.value(3).toString();
        r.nameZh = q.value(4).toString();
        r.isNG = q.value(5).toInt() != 0;
        r.missA = q.value(6).toDouble();
        r.darkA = q.value(7).toDouble();
        r.brightA = q.value(8).toDouble();
        out.append(r);
    }
    return out;
}

int InspectionDb::totalCount() const
{
    if (!m_db.isOpen()) {
        return 0;
    }
    QSqlQuery q(m_db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM records")) && q.next()) {
        return q.value(0).toInt();
    }
    return 0;
}

bool InspectionDb::clearRecords(QString *error)
{
    if (!m_db.isOpen()) {
        if (error) *error = QStringLiteral("数据库未打开");
        return false;
    }
    QSqlQuery q(m_db);
    if (!q.exec(QStringLiteral("DELETE FROM records"))) {
        if (error) *error = q.lastError().text();
        return false;
    }
    return true;
}
