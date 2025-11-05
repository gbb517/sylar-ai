#include <iostream>
#include "sylar/db/mysql.h"
#include "sylar/iomanager.h"
#include "sylar/sylar.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

void run() {
    do {
        std::map<std::string, std::string> params;
        params["host"] = "127.0.0.1";
        params["user"] = "gbk";
        params["passwd"] = "gbk";
        params["dbname"] = "db1";

        MySQL::ptr mysql(new MySQL(params));
        if(!mysql->connect()) {
            std::cout << "connect fail" << std::endl;
            return;
        }

        //auto stmt = mysql_stmt_init(mysql->getRaw());
        //std::string sql = "select * from sylar where status >= ?";
        //mysql_stmt_prepare(stmt, sql.c_str(), sql.size());
        //MYSQL_BIND b;
        //int a = 0;
        //b.buffer_type = MYSQL_TYPE_LONG;
        //b.buffer = &a;
        //mysql_stmt_bind_param(m_

        MySQLStmt::ptr stmt = MySQLStmt::Create(mysql, "update users set update_time = ? where id = 1");
        stmt->bindString(1, "2025-01-01 10:10:10");
        int rt = stmt->execute();
        std::cout << "rt=" << rt << std::endl;

        //MYSQL_TIME mt;
        //time_t_to_mysql_time(time(0), mt);

        //int a = 0;
        ////auto stmt = mysql->prepare("select * from sylar where status >= ?");
        ////stmt->bind(0, a);
        ////auto res = std::dynamic_pointer_cast<MySQLStmtRes>(stmt->query());

        //auto res = std::dynamic_pointer_cast<MySQLStmtRes>
        //    //(mysql->queryStmt("select * from sylar"));
        //    (mysql->queryStmt("select *, 'hello' as xx from user where status >= ? and status <= ?"
        //                      , a, a));
        //    //(mysql->queryStmt("select id,name, keyword, creator as aa, last_update_time from sylar "
        //    //                  " where last_update_time > ?", (time_t)0));
        ////auto res = std::dynamic_pointer_cast<MySQLRes>
        ////    (mysql->query("select * from search_brand"));
        //if(!res) {
        //    std::cout << "invalid" << std::endl;
        //    return;
        //}
        //if(res->getErrno()) {
        //    std::cout << "errno=" << res->getErrno()
        //        << " errstr=" << res->getErrStr() << std::endl;
        //    return;
        //}

        //int i = 0;
        //while(res->next()) {
        //    ++i;
        //    std::cout << res->getInt64(0)
        //        << " - " << res->getInt64(1) << std::endl;
        //}
        //std::cout << "===" << i << std::endl;
    } while(false);
    std::cout << "over" << std::endl;
}

void run_basic_operations() {
    // 数据库名称，对应配置文件中的 'test_db'
    // std::map<std::string, std::string> params;
    // params["host"] = "127.0.0.1";
    // params["user"] = "gbk";
    // params["passwd"] = "gbk";
    // params["dbname"] = "db1";
    std::string dbname = "db1"; // 数据库名称

    // MySQL::ptr mysql(new MySQL(params));
    // if(!mysql->connect()) {
    //     std::cout << "connect fail" << std::endl;
    //     return;
    // }
    /*
        CREATE TABLE `users` (
        `id` int NOT NULL AUTO_INCREMENT,
        `username` varchar(50) NOT NULL,
        `update_time` date DEFAULT NULL,
        `is_active` tinyint(1) DEFAULT '1',
        PRIMARY KEY (`id`)
        )
    */
    int rt = 0;
    // 清空数据
    // rt = MySQLUtil::Execute(dbname, "truncate users;");
    // if (rt != 0) {
    //     SYLAR_LOG_ERROR(g_logger) << "truncate failed";
    // } else {
    //     SYLAR_LOG_INFO(g_logger) << "truncate successful";
    // }
    // --- 1. 执行 INSERT 语句 (Execute) ---
    rt = MySQLUtil::Execute(dbname, "INSERT INTO users (username, update_time) VALUES ('Alice', '1998-10-23')");
    if (rt != 0) {
        SYLAR_LOG_ERROR(g_logger) << "INSERT failed";
    } else {
        SYLAR_LOG_INFO(g_logger) << "INSERT successful";
    }

    rt = MySQLUtil::Execute(dbname, "INSERT INTO users (username, update_time) VALUES ('Bob', '1999-10-22')");
    if (rt != 0) {
        SYLAR_LOG_ERROR(g_logger) << "INSERT failed";
    } else {
        SYLAR_LOG_INFO(g_logger) << "INSERT successful";
    }

    // --- 2. 执行 SELECT 语句 (Query) ---
    auto res = MySQLUtil::Query(dbname, "SELECT id, username, update_time FROM users");

    if (!res) {
        SYLAR_LOG_ERROR(g_logger) << "SELECT failed";
        return;
    }

    SYLAR_LOG_INFO(g_logger) << "Query successful, " << res->getDataCount() << " rows found.";

    // --- 3. 遍历结果集 ---
    while (res->next()) {
        int id = res->getInt32(0);         // 按列索引获取 (从0开始)
        std::string username = res->getString(1);
        std::string update_time = res->getString(2);
        SYLAR_LOG_INFO(g_logger) << "User -> id: " << id << ", username: " << username << ", update_time: " << update_time;
    }

    // --- 4. 执行 UPDATE 语句 ---
    rt = MySQLUtil::Execute(dbname, "UPDATE users SET update_time = '2020-10-22' WHERE username = 'Bob'");
    if (rt != 0) {
        SYLAR_LOG_ERROR(g_logger) << "UPDATE failed";
    } else {
        SYLAR_LOG_INFO(g_logger) << "UPDATE successful";
    }


}

void run_prepared_statements() {
    const std::string db_name = "db1";

    // 从连接池获取一个数据库连接对象
    auto db = MySQLMgr::GetInstance()->get(db_name);
    if (!db) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to get MySQL connection from pool";
        return;
    }

    // --- 1. 执行预处理 INSERT 语句 (execStmt) ---
    std::string username = "Charlie";
    std::string update_time = "2025-12-10";
    // execStmt 使用模板元编程自动绑定参数
    int rt = db->execStmt("INSERT INTO users (username, update_time) VALUES (?, ?)", username, update_time);
    if (rt != 0) {
        SYLAR_LOG_ERROR(g_logger) << "execStmt INSERT failed: " << db->getErrStr();
    } else {
        SYLAR_LOG_INFO(g_logger) << "execStmt INSERT successful, last insert id: " << db->getLastInsertID();
    }

    // --- 2. 执行预处理 SELECT 语句 (queryStmt) ---
    std::string search_update_time = "2020-12-10";
    // queryStmt 同样自动绑定参数
    // auto res = db->queryStmt("SELECT * FROM users WHERE update_time < ?", search_update_time);
    auto res = db->queryStmt("SELECT id, username, update_time FROM users");
        
    if (!res) {
        SYLAR_LOG_ERROR(g_logger) << "queryStmt SELECT failed: " << db->getErrStr();
        return;
    }else{
        SYLAR_LOG_INFO(g_logger) << "queryStmt successful, " << res->getDataCount() << " rows found.";
    }

    // --- 3. 遍历结果集 ---
    while (res->next()) {
        int id = res->getInt32(0);         // 按列索引获取 (从0开始)
        std::string username = res->getString(1);
        time_t ts = res->getTime(2); 
        std::string update_time = Time2Str(ts, "%Y-%m-%d");
        SYLAR_LOG_INFO(g_logger) << "User -> id: " << id << ", username: " << username << ", update_time: " << update_time;
    }

    // db 对象离开作用域后，其智能指针的自定义删除器会自动将连接归还到连接池
}

void run_transaction() {
    const std::string db_name = "db1";

    // --- 1. 开启事务 (自动提交) ---
    // MySQLTransaction::Create 会自动执行 "BEGIN"
    // auto_commit = true 表示如果事务对象成功析构（没有提前返回或抛异常），则自动 commit
    auto trans = MySQLMgr::GetInstance()->openTransaction(db_name, true);

    if (!trans) {
        SYLAR_LOG_ERROR(g_logger) << "Failed to begin transaction";
        return;
    }

    SYLAR_LOG_INFO(g_logger) << "Transaction started.";

    // --- 2. 在事务中执行多个操作 ---
    int rt1 = trans->execute("UPDATE users SET update_time = update_time + 1 WHERE username = 'Alice'");
    int rt2 = trans->execute("INSERT INTO users (username, update_time) VALUES ('David', '2021-10-21')");

    if (rt1 != 0 || rt2 != 0) {
        SYLAR_LOG_ERROR(g_logger) << "Error occurred during transaction, it will be rolled back.";
        // 如果出错，可以提前返回。RAII 机制会确保 ~MySQLTransaction 被调用，
        // 但因为 m_hasError 标志被设置，析构函数内部的 commit 会失败，
        // 或者我们可以手动调用 rollback() 然后返回。
        // 在这个库的实现中，析构时如果 m_hasError 为 true，commit会直接返回 false。
        // 最安全的做法是显式回滚。
        trans->rollback();
        return;
    }

    SYLAR_LOG_INFO(g_logger) << "Operations within transaction successful.";
    
    // --- 3. 事务结束 ---
    // 当 trans 离开作用域时，它的析构函数会被调用。
    // 因为我们设置了 auto_commit = true 且没有发生错误，
    // 析构函数会自动执行 "COMMIT"。
    // 如果在上面手动调用了 trans->commit() 或 trans->rollback()，
    // 析构函数会因为 m_isFinished 标志而什么都不做。
}

int main(int argc, char** argv) {

    EnvMgr::GetInstance()->init(argc, argv);
    Config::LoadFromConfDir("conf");

    IOManager iom(1);
    //iom.schedule(run);
    iom.addTimer(1000, run_basic_operations, false);
    iom.addTimer(1000, run_prepared_statements, false);
    iom.addTimer(1000, run_transaction, false);
    
    return 0;
}