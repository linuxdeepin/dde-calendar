// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: LGPL-3.0-or-later

// dbmanager/ddatabase.h 内联层单测：SqlTransactionLocker（多连接事务协调、
// 提交/回滚/部分提交）、SqliteQuery（加锁执行与事务语义）、SqliteMutex 锁序、
// 以及 DDataBase 基础工具（createUuid/路径往返/文件存在与删除）。
// 一律使用 QTemporaryDir + 真实 QSQLITE 文件，离屏安全。

#include "ddatabase.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <gtest/gtest.h>

namespace {

// 建立一个指向临时 sqlite 文件的独立连接，返回连接名
// （辅助函数非 void，不能用 ASSERT_* 宏，失败用 ADD_FAILURE 记录）
QString makeConnection(const QString &name, const QString &dbFile)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(dbFile);
    if (!db.open()) {
        ADD_FAILURE() << "failed to open " << name.toStdString() << ": "
                      << db.lastError().text().toStdString();
    }
    return name;
}

void dropAndClose(const QString &name)
{
    {
        QSqlDatabase db = QSqlDatabase::database(name, false);
        if (db.isOpen()) {
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(name);
}

int countRows(const QString &connection, const QString &table)
{
    SqliteQuery q(connection);
    EXPECT_TRUE(q.exec(QString("SELECT COUNT(*) FROM %1").arg(table)));
    if (q.next()) {
        return q.value(0).toInt();
    }
    return -1;
}

} // namespace

// ==================== SqliteQuery 基础 ====================

TEST(DDatabaseTransactions, SqliteQuery_ExecCreateInsertSelect)
{
    QTemporaryDir dir;
    const QString conn = makeConnection("ut_sq_1", dir.filePath("a.db"));
    SqliteQuery q(conn);
    ASSERT_TRUE(q.exec("CREATE TABLE IF NOT EXISTS t (id INTEGER PRIMARY KEY, v TEXT)"));
    ASSERT_TRUE(q.exec("INSERT INTO t (v) VALUES ('x')"));
    EXPECT_EQ(1, countRows(conn, "t"));
    dropAndClose(conn);
}

TEST(DDatabaseTransactions, SqliteQuery_TransactionCommitPersists)
{
    QTemporaryDir dir;
    const QString conn = makeConnection("ut_sq_2", dir.filePath("b.db"));
    SqliteQuery q(conn);
    ASSERT_TRUE(q.exec("CREATE TABLE IF NOT EXISTS t (id INTEGER PRIMARY KEY)"));
    ASSERT_TRUE(q.transaction());
    ASSERT_TRUE(q.exec("INSERT INTO t VALUES (1)"));
    ASSERT_TRUE(q.commit());
    EXPECT_EQ(1, countRows(conn, "t"));
    dropAndClose(conn);
}

TEST(DDatabaseTransactions, SqliteQuery_TransactionRollbackDiscards)
{
    QTemporaryDir dir;
    const QString conn = makeConnection("ut_sq_3", dir.filePath("c.db"));
    SqliteQuery q(conn);
    ASSERT_TRUE(q.exec("CREATE TABLE IF NOT EXISTS t (id INTEGER PRIMARY KEY)"));
    ASSERT_TRUE(q.transaction());
    ASSERT_TRUE(q.exec("INSERT INTO t VALUES (1)"));
    q.rollback();
    EXPECT_EQ(0, countRows(conn, "t"));
    dropAndClose(conn);
}

// ==================== SqlTransactionLocker ====================

TEST(DDatabaseTransactions, Locker_CommitAllConnections_PersistsData)
{
    QTemporaryDir dir;
    const QString c1 = makeConnection("ut_lk_1", dir.filePath("d1.db"));
    const QString c2 = makeConnection("ut_lk_2", dir.filePath("d2.db"));
    SqliteQuery(c1).exec("CREATE TABLE t (id INTEGER)");
    SqliteQuery(c2).exec("CREATE TABLE t (id INTEGER)");

    {
        SqlTransactionLocker locker({c1, c2});
        ASSERT_TRUE(locker.isValid());
        SqliteQuery(c1).exec("INSERT INTO t VALUES (1)");
        SqliteQuery(c2).exec("INSERT INTO t VALUES (2)");
        EXPECT_TRUE(locker.commit());
        EXPECT_EQ(2, locker.committedConnectionNames().size());
        EXPECT_FALSE(locker.hasPartialCommit());
    }
    EXPECT_EQ(1, countRows(c1, "t"));
    EXPECT_EQ(1, countRows(c2, "t"));
    dropAndClose(c1);
    dropAndClose(c2);
}

TEST(DDatabaseTransactions, Locker_DestructorWithoutCommit_RollsBack)
{
    QTemporaryDir dir;
    const QString c1 = makeConnection("ut_lk_3", dir.filePath("e1.db"));
    SqliteQuery(c1).exec("CREATE TABLE t (id INTEGER)");

    {
        SqlTransactionLocker locker({c1});
        ASSERT_TRUE(locker.isValid());
        SqliteQuery(c1).exec("INSERT INTO t VALUES (1)");
        // 不调用 commit，作用域结束析构回滚
    }
    EXPECT_EQ(0, countRows(c1, "t"));
    dropAndClose(c1);
}

TEST(DDatabaseTransactions, Locker_ExplicitRollback_DiscardsAll)
{
    QTemporaryDir dir;
    const QString c1 = makeConnection("ut_lk_4", dir.filePath("f1.db"));
    SqliteQuery(c1).exec("CREATE TABLE t (id INTEGER)");

    SqlTransactionLocker locker({c1});
    ASSERT_TRUE(locker.isValid());
    SqliteQuery(c1).exec("INSERT INTO t VALUES (1)");
    locker.rollback();
    EXPECT_EQ(0, countRows(c1, "t"));
    // 回滚后 commit 短路（m_committed=true 直接返回 m_valid），已提交连接列表仍为空
    EXPECT_TRUE(locker.commit());
    EXPECT_EQ(0, locker.committedConnectionNames().size());
    EXPECT_EQ(0, countRows(c1, "t"));
    dropAndClose(c1);
}

TEST(DDatabaseTransactions, Locker_BadConnectionName_IsInvalidAndSafe)
{
    SqlTransactionLocker locker({QStringLiteral("ut_nonexistent_conn")});
    EXPECT_FALSE(locker.isValid());
    EXPECT_FALSE(locker.commit());
    // commit 后再 commit 仍返回 false 且不崩溃
    EXPECT_FALSE(locker.commit());
}

TEST(DDatabaseTransactions, Locker_SecondConnectionClosed_PartialCommitReported)
{
    QTemporaryDir dir;
    const QString c1 = makeConnection("ut_lk_5", dir.filePath("g1.db"));
    const QString c2 = makeConnection("ut_lk_6", dir.filePath("g2.db"));
    SqliteQuery(c1).exec("CREATE TABLE t (id INTEGER)");
    SqliteQuery(c2).exec("CREATE TABLE t (id INTEGER)");

    SqlTransactionLocker locker({c1, c2});
    ASSERT_TRUE(locker.isValid());
    // 关闭第二个连接使 commit 失败，模拟部分提交
    QSqlDatabase::database(c2).close();
    SqliteQuery(c1).exec("INSERT INTO t VALUES (1)");
    EXPECT_FALSE(locker.commit());
    EXPECT_TRUE(locker.hasPartialCommit());
    // 第一个连接已提交、第二个被回滚
    EXPECT_EQ(1, countRows(c1, "t"));
    EXPECT_EQ(1, locker.committedConnectionNames().size());
    dropAndClose(c1);
    dropAndClose(c2);
}

// ==================== SqliteMutex ====================

TEST(DDatabaseMutex, LockUnlock_SequenceIsReentrant)
{
    SqliteMutex m;
    m.lock();
    m.unlock();
    m.transactionLock();
    m.transactionUnlock();
    // 同一线程重复事务加锁/解锁序列不崩溃、不死锁
    m.transactionLock();
    m.transactionUnlock();
    SUCCEED();
}

// ==================== DDataBase 基础工具 ====================

TEST(DDataBaseUtils, CreateUuid_UniqueAndFormatted)
{
    const QString a = DDataBase::createUuid();
    const QString b = DDataBase::createUuid();
    EXPECT_NE(a, b);
    EXPECT_EQ(36, a.size());
    EXPECT_EQ(4, a.count('-'));
}

// DDataBase 为抽象基类（createDB 纯虚），测试用最小具体子类
class TestableDDataBase : public DDataBase
{
public:
    using DDataBase::DDataBase;

protected:
    void createDB() override {}
};

TEST(DDataBaseUtils, SetGetDBPath_RoundTrip)
{
    TestableDDataBase db;
    db.setDBPath(QStringLiteral("/tmp/ut_calendar/x.db"));
    EXPECT_EQ(QStringLiteral("/tmp/ut_calendar/x.db"), db.getDBPath());
}

TEST(DDataBaseUtils, DbFileExistsAndRemove_WithRealFile)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("real.db");
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();

    TestableDDataBase db;
    db.setDBPath(path);
    EXPECT_TRUE(db.dbFileExists());
    EXPECT_TRUE(db.removeDB());
    EXPECT_FALSE(db.dbFileExists());
}
