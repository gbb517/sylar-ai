#include "mysql.h"
#include "sylar/log.h"
#include "sylar/config.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
static ConfigVar<std::map<std::string, std::map<std::string, std::string>>>::ptr g_mysql_dbs =
        Config::Lookup("mysql.dbs", std::map<std::string, std::map<std::string, std::string>>(), "mysql dbs");

bool mysql_time_to_time_t(const MYSQL_TIME& mt, time_t& ts){
    struct tm tm;
    ts = 0;
    // 使用ts初始化tm
    localtime_r(&ts, &tm);
    tm.tm_year = mt.year - 1900;
    tm.tm_mon = mt.month - 1;
    tm.tm_mday = mt.day;
    tm.tm_hour = mt.hour;
    tm.tm_min = mt.minute;
    tm.tm_sec = mt.second;
    // 将tm转为时间戳
    ts = mktime(&tm);
    if(ts < 0) ts = 0;
    return true;
}

bool time_t_to_mysql_time(const time_t& ts, MYSQL_TIME& mt){
    struct tm tm;
    localtime_r(&ts, &tm);
    mt.year = tm.tm_year + 1900;
    mt.month = tm.tm_mon + 1;
    mt.day = tm.tm_mday;
    mt.hour = tm.tm_min;
    mt.minute = tm.tm_min;
    mt.second = tm.tm_sec;
    return true;
}

namespace {
    struct MySQLThreadIniter{
        MySQLThreadIniter(){
            mysql_thread_init();
        }
        ~MySQLThreadIniter(){
            mysql_thread_end();
        }
    };
}

// 用于初始化和连接一个MYSQL句柄
static MYSQL*  mysql_init(std::map<std::string, std::string>& params, const int& timeout){
    // 每个线程第一次调用时，会自动初始化MySQL线程环境
    static thread_local MySQLThreadIniter s_thread_initer; 

    MYSQL* mysql = ::mysql_init(nullptr);
    if(mysql == nullptr){
        SYLAR_LOG_ERROR(g_logger) << "mysql_init error";
    }

    if(timeout > 0){
        mysql_options(mysql, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
    }
    bool close = false;
    mysql_options(mysql, MYSQL_OPT_RECONNECT, &close);
    mysql_options(mysql, MYSQL_SET_CHARSET_NAME, "utf8mb4");
    
    // 从参数map中提取连接信息
    int port = GetParamValue(params, "port", 0);
    std::string host = GetParamValue<std::string>(params, "host");
    std::string user = GetParamValue<std::string>(params, "user");
    std::string passwd = GetParamValue<std::string>(params, "passwd");
    std::string dbname = GetParamValue<std::string>(params, "dbname");

    if(mysql_real_connect(mysql, host.c_str(), user.c_str(), 
            passwd.c_str(), dbname.c_str(), port, NULL, 0) == nullptr){
        // 连接失败
        SYLAR_LOG_ERROR(g_logger) << "mysql_real_connect(" << host
        << ", " << port << ", " << dbname
        << ") error: " << mysql_error(mysql);
        mysql_close(mysql);
        return nullptr;
    }
    return mysql;
}

MySQL::MySQL(const std::map<std::string, std::string>& args)
    : m_params(args)
    , m_lastUsedTime(0)
    , m_hasError(false)
    , m_poolsize(10){
}

bool MySQL::connect(){
    if(m_mysql && !m_hasError){
        return true;
    }

    MYSQL* m = mysql_init(m_params, 0);
    if(!m){
        m_hasError = true;
        return false;
    }
    m_hasError = false;
    m_poolsize = GetParamValue(m_params, "pool", 5);
    m_mysql.reset(m, mysql_close); // 定义 删除器 mysql_close
    return true;
}

bool MySQL::ping(){
    if(!m_mysql){
        return false;
    }
    // 连接有效: 0; 无效: 1
    if(mysql_ping(m_mysql.get())){
        m_hasError = true;
        return false;
    }
    m_hasError = false;
    return true;
}

// auto stmt = db->prepare("SELECT * FROM users WHERE id = ?");
IStmt::ptr MySQL::prepare(const std::string& sql){
    return MySQLStmt::Create(shared_from_this(), sql);
}

ITransaction::ptr MySQL::openTransaction(bool auto_commit){
    return MySQLTransaction::Create(shared_from_this(), auto_commit);
}

int64_t MySQL::getLastInsertID(){
    return mysql_insert_id(m_mysql.get());
}

bool MySQL::isNeedCheck(){
    if(time(0) - m_lastUsedTime < 5 && !m_hasError){
        return false;
    }
    return true;
}

// 支持 printf 风格的 SQL 执行函数   
// mysql.execute("INSERT INTO users(name, age) VALUES('%s', %d)", "Tom", 18);
int MySQL::execute(const char* format...){
    va_list ap;
    va_start(ap, format);
    int rt = execute(format, ap);
    va_end(ap);
    return rt;
}

int MySQL::execute(const char* format, va_list ap){
    m_cmd = StringUtil::Formatv(format, ap);
    int r = ::mysql_query(m_mysql.get(), m_cmd.c_str());
    if(r){
        SYLAR_LOG_ERROR(g_logger) << "cmd= " << cmd() << "error=" << getErrStr();
        m_hasError = true;
    }else{
        m_hasError = false;
    }
    return r;
}

int MySQL::execute(const std::string& sql){
    m_cmd = sql;
    int r = ::mysql_query(m_mysql.get(), m_cmd.c_str());
    if(r){
        SYLAR_LOG_ERROR(g_logger) << "cmd= " << cmd() << "error=" << getErrStr();
        m_hasError = true;
    }else{
        m_hasError = false;
    }
    return r;
}

/*
    这是为了在不拥有资源所有权时，安全地构造一个 shared_ptr，但又 避免重复析构或 delete this 的风险。
    也就是说：MySQL::getMySQL() 返回的是一个指向自己的 shared_ptr；
    但它不能也不应该销毁自己，因为这个对象可能由外部管理（比如连接池）；
    所以要让 shared_ptr 的析构器啥都不干（用 nop 函数）
*/
MySQL::ptr MySQL::getMySQL(){
    return MySQL::ptr(this, nop<MySQL>);
}

std::shared_ptr<MYSQL> MySQL::getRaw(){
    return m_mysql;
}

uint64_t MySQL::getAffectedRows(){
    if(!m_mysql){
        return 0;
    }
    return mysql_affected_rows(m_mysql.get());
}

static MYSQL_RES* my_mysql_query(MYSQL* mysql, const char* sql){
    if(mysql == nullptr){
        SYLAR_LOG_ERROR(g_logger) << "mysql_query mysql is null";
        return nullptr;
    }
    if(sql == nullptr){
        SYLAR_LOG_ERROR(g_logger) << "mysql_query sql is null";
        return nullptr;
    } 
    if(::mysql_query(mysql, sql)){
        SYLAR_LOG_ERROR(g_logger) << "mysql_query(" << sql << ") error:"
            << mysql_error(mysql);
        return nullptr;
    }

    MYSQL_RES* res = mysql_store_result(mysql);
    if(res == nullptr){
        SYLAR_LOG_ERROR(g_logger) << "mysql_store_result() error:"
            << mysql_error(mysql);
    }
    return res;
}

ISQLData::ptr MySQL::query(const char* format, ...){
    va_list ap;
    va_start(ap, format);
    auto rt = query(format, ap);
    va_end(ap);
    return rt;
}

ISQLData::ptr MySQL::query(const char* format, va_list ap){
    m_cmd = StringUtil::Formatv(format, ap);
    MYSQL_RES* res = my_mysql_query(m_mysql.get(), m_cmd.c_str());
    if(!res){
        m_hasError = true;
        return nullptr;
    }
    m_hasError = false;
    ISQLData::ptr rt(new MySQLRes(res, mysql_errno(m_mysql.get()), mysql_error(m_mysql.get())));
    return rt;
}

ISQLData::ptr MySQL::query(const std::string& sql){
    m_cmd = sql;
    MYSQL_RES* res = my_mysql_query(m_mysql.get(), m_cmd.c_str());
    if(!res){
        m_hasError = true;
        return nullptr;
    }
    m_hasError = false;
    ISQLData::ptr rt(new MySQLRes(res, mysql_errno(m_mysql.get()), mysql_error(m_mysql.get())));
    return rt;
}

const char* MySQL::cmd(){
    return m_cmd.c_str();
}

bool MySQL::use(const std::string& dbname){
    if(!m_mysql){
        return false;
    }
    if(dbname == m_dbname){
        return true;
    }
    if(mysql_select_db(m_mysql.get(), dbname.c_str()) == 0){
        m_dbname = dbname;
        m_hasError = false;
        return true;
    }else{
        m_dbname = "";
        m_hasError = true;
        return false;
    }
    return false;
}

std::string MySQL::getErrStr() {
    if(!m_mysql) {
        return "mysql is null";
    }
    const char* str = mysql_error(m_mysql.get());
    if(str) {
        return str;
    }
    return "";
}
 
int MySQL::getErrno() {
    if(!m_mysql) {
        return -1;
    }
    return mysql_errno(m_mysql.get());
}
 
uint64_t MySQL::getInsertID() {
    if(m_mysql) {
        return mysql_insert_id(m_mysql.get());
    }
    return 0;
}

MySQLTransaction::ptr MySQLTransaction::Create(MySQL::ptr mysql, bool auto_commit){
    MySQLTransaction::ptr rt(new MySQLTransaction(mysql, auto_commit));
    if(rt->begin()){
        return rt;
    }
    return nullptr;
}

MySQLTransaction::~MySQLTransaction(){
    if(m_autoCommit){
        commit();
    }else{
        rollback();
    }
}

int64_t MySQLTransaction::getLastInsertID(){
    return m_mysql->getLastInsertID();
}

bool MySQLTransaction::begin(){
    int rt = execute("BEGIN");
    return rt == 0;
}

bool MySQLTransaction::commit(){
    if(m_isFinished || m_hasError){
        return !m_hasError;
    }
    int rt = execute("COMMIT");
    if(rt == 0) {
        m_isFinished = true;
    } else {
        m_hasError = true;
    }
    return rt == 0;   
}

bool MySQLTransaction::rollback(){
    if (m_isFinished) {
        return true;
    }
    int rt = execute("ROLLBACK");
    if (rt == 0) {
        m_isFinished = true;
    } else {
        m_hasError = true;
    }
    return rt == 0;
}

int MySQLTransaction::execute(const char* format, ...){
    /*
        va_start(ap, format) 告诉编译器：ap 从 format 后面一个参数开始读取。
        format = "%d %s", 42, "hello" -- 三个参数
        va_start(ap, format) 的作用是让 ap 指向 第二个参数 42 的位置，即 format 后面的第一个“可变参数”
    */
    va_list ap;
    va_start(ap, format);
    return execute(format, ap);
}

int MySQLTransaction::execute(const char* format, va_list ap){
    if(m_isFinished){
        SYLAR_LOG_ERROR(g_logger) << "transaction is finished, format=" << format;
        return -1;
    }
    int rt = m_mysql->execute(format, ap);
    if(rt){
        m_hasError = true;
    }
    return rt;
}

int MySQLTransaction::execute(const std::string& sql){
    if(m_isFinished){
        SYLAR_LOG_ERROR(g_logger) << "transaction is finished, sql=" << sql;
        return -1;
    }
    int rt = m_mysql->execute(sql);
    if(rt){
        m_hasError = true;
    }
    return rt;
}

std::shared_ptr<MySQL> MySQLTransaction::getMySQL(){
    return m_mysql;
}

MySQLTransaction::MySQLTransaction(MySQL::ptr mysql, bool auto_commit)
    : m_mysql(mysql)
    , m_autoCommit(auto_commit)
    , m_isFinished(false)
    , m_hasError(false) {
}

MySQLStmt::ptr MySQLStmt::Create(MySQL::ptr db, const std::string& stmt){
    auto st = mysql_stmt_init(db->getRaw().get());
    if(!st){
        return nullptr;
    }
    // 准备SQL语句
    if(mysql_stmt_prepare(st, stmt.c_str(), stmt.size())){
        SYLAR_LOG_ERROR(g_logger) << "stmt=" << stmt
            << " errno=" << mysql_stmt_errno(st)
            << " errstr=" << mysql_stmt_error(st);
        mysql_stmt_close(st);
        return nullptr;
    }
    // 获取参数占位符'?'的数量
    int count = mysql_stmt_param_count(st);
    MySQLStmt::ptr rt(new MySQLStmt(db, st));
    // 调整绑定参数的vector大小
    rt->m_binds.resize(count);
    memset(&rt->m_binds[0], 0, sizeof(rt->m_binds[0]) * count);
    return rt;
}

MySQLStmt::MySQLStmt(MySQL::ptr db, MYSQL_STMT* stmt)
    :m_mysql(db)
    ,m_stmt(stmt) {
}

MySQLStmt::~MySQLStmt(){
    if(m_stmt){
        mysql_stmt_close(m_stmt);
    }
    // 释放为绑定参数分配的内存
    for(auto& i : m_binds){
        if(i.buffer){
            free(i.buffer);
        }
    }
}

// bind 系列函数的实现
int MySQLStmt::bind(int idx, const int8_t& value) {
    return bindInt8(idx, value);
}
 
int MySQLStmt::bind(int idx, const uint8_t& value) {
    return bindUint8(idx, value);
}
 
int MySQLStmt::bind(int idx, const int16_t& value) {
    return bindInt16(idx, value);
}
 
int MySQLStmt::bind(int idx, const uint16_t& value) {
    return bindUint16(idx, value);
}
 
int MySQLStmt::bind(int idx, const int32_t& value) {
    return bindInt32(idx, value);
}
 
int MySQLStmt::bind(int idx, const uint32_t& value) {
    return bindUint32(idx, value);
}
 
int MySQLStmt::bind(int idx, const int64_t& value) {
    return bindInt64(idx, value);
}
 
int MySQLStmt::bind(int idx, const uint64_t& value) {
    return bindUint64(idx, value);
}
 
int MySQLStmt::bind(int idx, const float& value) {
    return bindFloat(idx, value);
}
 
int MySQLStmt::bind(int idx, const double& value) {
    return bindDouble(idx, value);
}
 
int MySQLStmt::bind(int idx, const std::string& value) {
    return bindString(idx, value);
}
 
int MySQLStmt::bind(int idx, const char* value) {
    return bindString(idx, value);
}
 
int MySQLStmt::bind(int idx, const void* value, int len) {
    return bindBlob(idx, value, len);
}

int MySQLStmt::bind(int idx) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_NULL;
    return 0;
}

int MySQLStmt::getErrno(){
    return mysql_stmt_errno(m_stmt);
}

std::string MySQLStmt::getErrStr() {
    const char* e = mysql_stmt_error(m_stmt);
    if(e) {
        return e;
    }
    return "";
}

int MySQLStmt::bindNull(int idx){
    return bind(idx);
}

int MySQLStmt::bindInt8(int idx, const int8_t& value){
    idx = -1; // 输入 idx: 表示第idx个参数, 这里转换为下标
    // 设置缓冲区类型
    m_binds[idx].buffer_type = MYSQL_TYPE_TINY;

#define BIND_COPY(ptr, size)                    \
    if(m_binds[idx].buffer == nullptr){         \
        m_binds[idx].buffer = malloc(size);     \
    }   \
    memcpy(m_binds[idx].buffer, ptr, size);     

    // 设置内容
    BIND_COPY(&value, sizeof(value));
    // 其他属性
    m_binds[idx].is_unsigned = false;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}


int MySQLStmt::bindUint8(int idx, const uint8_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_TINY;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = true;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindInt16(int idx, const int16_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_SHORT;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = false;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindUint16(int idx, const uint16_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_SHORT;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = true;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindInt32(int idx, const int32_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_LONG;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = false;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindUint32(int idx, const uint32_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_LONG;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = true;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindInt64(int idx, const int64_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_LONGLONG;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = false;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindUint64(int idx, const uint64_t& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_LONGLONG;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].is_unsigned = true;
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindFloat(int idx, const float& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_FLOAT;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}
 
int MySQLStmt::bindDouble(int idx, const double& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_DOUBLE;
    BIND_COPY(&value, sizeof(value));
    m_binds[idx].buffer_length = sizeof(value);
    return 0;
}

int MySQLStmt::bindString(int idx, const char* value){
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_STRING;
    // 设置缓存区内容和长度
#define BIND_COPY_LEN(ptr, size)                    \
    if(m_binds[idx].buffer == nullptr){             \
        m_binds[idx].buffer = malloc(size);         \
    } else if(m_binds[idx].buffer_length < (size_t)size){   \
        free(m_binds[idx].buffer);                  \
        m_binds[idx].buffer = malloc(size);         \
    }   \
    memcpy(m_binds[idx].buffer, ptr, size);         \
    m_binds[idx].buffer_length = size;              

    BIND_COPY_LEN(value, strlen(value));
    return 0;
}

int MySQLStmt::bindString(int idx, const std::string& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_STRING;
    BIND_COPY_LEN(value.c_str(), value.size());
    return 0;
}
 
int MySQLStmt::bindBlob(int idx, const void* value, int64_t size) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_BLOB;
    BIND_COPY_LEN(value, size);
    return 0;
}
 
int MySQLStmt::bindBlob(int idx, const std::string& value) {
    idx -= 1;
    m_binds[idx].buffer_type = MYSQL_TYPE_BLOB;
    BIND_COPY_LEN(value.c_str(), value.size());
    return 0;
}
 
int MySQLStmt::bindTime(int idx, const time_t& value) {
    return bindString(idx, Time2Str(value));
}

// 零成功。如果发生错误，则非零。
int MySQLStmt::execute(){
    mysql_stmt_bind_param(m_stmt, &m_binds[0]);
    return mysql_stmt_execute(m_stmt);
}

int64_t MySQLStmt::getLastInsertID(){
    return mysql_stmt_insert_id(m_stmt);
}

ISQLData::ptr MySQLStmt::query(){
    mysql_stmt_bind_param(m_stmt, &m_binds[0]);
    return MySQLStmtRes::Create(shared_from_this());
}

MySQLRes::MySQLRes(MYSQL_RES* res, int eno, const char* estr)
    : m_errno(eno)
    , m_errstr(estr)
    , m_cur(nullptr)
    , m_curLength(nullptr) {
    if(res){
        m_data.reset(res, mysql_free_result);
    }
}

bool MySQLRes::foreach(data_cb cb){
    MYSQL_ROW row;
    uint64_t fields = getColumnCount();
    int i = 0;
    // mysql_fetch_row 是 MySQL C API 的函数，用来从结果集中依次获取下一行数据
    while((row = mysql_fetch_row(m_data.get()))){
        if(!cb(row, fields, i++)){
            break;
        }
    }
    return true;
}

int MySQLRes::getDataCount(){
    return mysql_num_rows(m_data.get());
}

int MySQLRes::getColumnCount(){
    return mysql_num_fields(m_data.get());
}

int MySQLRes::getColumnBytes(int idx){
    return m_curLength[idx];
}

int MySQLRes::getColumnType(int idx){
    return 0;
}

std::string MySQLRes::getColumnName(int idx){
    return "";
}

bool MySQLRes::isNull(int idx){
    if(m_cur[idx] == nullptr){
        return true;
    }
    return false;
}


int8_t MySQLRes::getInt8(int idx) {
    return getInt64(idx);
}
 
uint8_t MySQLRes::getUint8(int idx) {
    return getInt64(idx);
}
 
int16_t MySQLRes::getInt16(int idx) {
    return getInt64(idx);
}
 
uint16_t MySQLRes::getUint16(int idx) {
    return getInt64(idx);
}
 
int32_t MySQLRes::getInt32(int idx) {
    return getInt64(idx);
}
 
uint32_t MySQLRes::getUint32(int idx) {
    return getInt64(idx);
}
 
int64_t MySQLRes::getInt64(int idx) {
    return TypeUtil::Atoi(m_cur[idx]);
}

uint64_t MySQLRes::getUint64(int idx) {
    return getInt64(idx);
}
 
float MySQLRes::getFloat(int idx) {
    return getDouble(idx);
}
 
double MySQLRes::getDouble(int idx) {
    return TypeUtil::Atof(m_cur[idx]);
}
 
std::string MySQLRes::getString(int idx) {
    return std::string(m_cur[idx], m_curLength[idx]);
}
 
std::string MySQLRes::getBlob(int idx) {
    return std::string(m_cur[idx], m_curLength[idx]);
}

time_t MySQLRes::getTime(int idx){
    if(!m_cur[idx]){
        return 0;
    }
    return Str2Time(m_cur[idx]);
}

bool MySQLRes::next(){
    // 每次调用：MYSQL_ROW row = mysql_fetch_row(res);
    // MySQL 内部就会：把当前行的数据取出；自动把当前行指针向下一行移动
    m_cur = mysql_fetch_row(m_data.get());
    m_curLength = mysql_fetch_lengths(m_data.get());
    return m_cur;
}

/*
    函数名                               所属模块	返回类型	      作用说明
    mysql_stmt_errno(stmt)	            预处理语句	unsigned int	 返回最近一次与 stmt 相关操作的错误码（错误号）。
    mysql_stmt_error(stmt)	            预处理语句	const char*	     返回最近一次错误的描述字符串（错误信息）。
    mysql_stmt_result_metadata(stmt)	预处理语句	MYSQL_RES*	     获取语句执行后的字段元数据（字段名、类型等）。
    mysql_num_fields(res)	            结果元数据	unsigned int	 返回结果集中字段（列）的数量。
    mysql_fetch_fields(res)	            结果元数据	MYSQL_FIELD*	 返回包含所有字段描述信息的数组指针。
    mysql_stmt_bind_result(stmt, binds)	预处理语句	int（0 表示成功） 绑定结果缓冲区，将查询结果绑定到内存结构中供取出。
    mysql_stmt_execute(stmt)	        预处理语句	int	             执行预处理语句。
    mysql_stmt_store_result(stmt)	    预处理语句	int	             将结果集从服务器读取到客户端缓冲区中（支持多次读取）。
*/
MySQLStmtRes::ptr MySQLStmtRes::Create(std::shared_ptr<MySQLStmt> stmt){
    // 获取语句的错误码与错误信息（即使没有错误也调用）
    int eno = mysql_stmt_errno(stmt->getRaw());
    const char* errstr = mysql_stmt_error(stmt->getRaw());

    // 创建一个 MySQLStmtRes 实例，先填入当前状态
    MySQLStmtRes::ptr rt(new MySQLStmtRes(stmt, eno, errstr));

    // 如果已有错误，直接返回错误信息封装的结果对象
    if (eno) {
        return rt;
    }

    // 获取结果集的元数据（字段信息）
    MYSQL_RES* res = mysql_stmt_result_metadata(stmt->getRaw());
    if(!res){
        // 获取失败，说明语句不返回结果（如 INSERT），返回错误对象
        return MySQLStmtRes::ptr(new MySQLStmtRes(stmt, stmt->getErrno(), stmt->getErrStr()));
    }

    // 获取字段数量和字段信息
    int num = mysql_num_fields(res);
    MYSQL_FIELD* fields = mysql_fetch_field(res);

    // 为绑定数组和数据缓存数组分配空间
    rt->m_binds.resize(num);
    memset(&rt->m_binds[0], 0, sizeof(rt->m_binds[0]) * num);
    rt->m_datas.resize(num);
    for(int i = 0; i < num; i++){
        // 设置字段类型
        rt->m_datas[i].type = fields[i].type;
        switch(fields[i].type){
#define XX(m, t)    \
            case m: \
                rt->m_datas[i].alloc(sizeof(t));    \
                break;                              
            XX(MYSQL_TYPE_TINY, int8_t);
            XX(MYSQL_TYPE_SHORT, int16_t);
            XX(MYSQL_TYPE_LONG, int32_t);
            XX(MYSQL_TYPE_LONGLONG, int64_t);
            XX(MYSQL_TYPE_FLOAT, float);
            XX(MYSQL_TYPE_DOUBLE, double);
            XX(MYSQL_TYPE_TIMESTAMP, MYSQL_TIME);
            XX(MYSQL_TYPE_DATETIME, MYSQL_TIME);
            XX(MYSQL_TYPE_DATE, MYSQL_TIME);
            XX(MYSQL_TYPE_TIME, MYSQL_TIME);
#undef XX
            default:
                rt->m_datas[i].alloc(fields[i].length);
                break;
        }
        // 填充MYSQL_BIND结构，为接收数据做准备
        rt->m_binds[i].buffer_type = rt->m_datas[i].type;
        rt->m_binds[i].buffer = rt->m_datas[i].data; // 指明存放数据地址
        rt->m_binds[i].buffer_length = rt->m_datas[i].data_length;
        rt->m_binds[i].length = &rt->m_datas[i].length;
        rt->m_binds[i].is_null = &rt->m_datas[i].is_null;
        rt->m_binds[i].error = &rt->m_datas[i].error;
    }
    // 绑定结果字段到客户端缓存
    if(mysql_stmt_bind_result(stmt->getRaw(), &rt->m_binds[0])){
        return MySQLStmtRes::ptr(new MySQLStmtRes(stmt, stmt->getErrno(), stmt->getErrStr()));
    }
    // 执行语句
    stmt->execute();

    // 把所有结果缓存到客户端（便于后续读取)--到达datas
    if(mysql_stmt_store_result(stmt->getRaw())){
        return MySQLStmtRes::ptr(new MySQLStmtRes(stmt, stmt->getErrno(), stmt->getErrStr()));
    }
    // 返回封装好字段绑定与数据结构的结果对象
    return rt;
}

int MySQLStmtRes::getDataCount() {
    return mysql_stmt_num_rows(m_stmt->getRaw());
}
 
int MySQLStmtRes::getColumnCount() {
    return mysql_stmt_field_count(m_stmt->getRaw());
}
 
int MySQLStmtRes::getColumnBytes(int idx) {
    return m_datas[idx].length;
}
 
int MySQLStmtRes::getColumnType(int idx) {
    return m_datas[idx].type;
}
 
std::string MySQLStmtRes::getColumnName(int idx) {
    return "";
}
 
bool MySQLStmtRes::isNull(int idx) {
    return m_datas[idx].is_null;
}

/*
    m_datas[idx].data	是一个 char* 指针，指向从数据库中读取的某一列的原始字节数据。
    (type*)...	把 char* 转换成 type*，即转换成你想要读取的数据类型的指针（如 int32_t*）。
    *(type*)...	对这个转换后的指针进行 解引用，也就是取出它所指向的数据值。
*/
#define XX(type) return *(type*)m_datas[idx].data

int8_t MySQLStmtRes::getInt8(int idx) {
    XX(int8_t);
}
 
uint8_t MySQLStmtRes::getUint8(int idx) {
    XX(uint8_t);
}
 
int16_t MySQLStmtRes::getInt16(int idx) {
    XX(int16_t);
}
 
uint16_t MySQLStmtRes::getUint16(int idx) {
    XX(uint16_t);
}
 
int32_t MySQLStmtRes::getInt32(int idx) {
    XX(int32_t);
}
 
uint32_t MySQLStmtRes::getUint32(int idx) {
    XX(uint32_t);
}
 
int64_t MySQLStmtRes::getInt64(int idx) {
    XX(int64_t);
}
 
uint64_t MySQLStmtRes::getUint64(int idx) {
    XX(uint64_t);
}
 
float MySQLStmtRes::getFloat(int idx) {
    XX(float);
}
 
double MySQLStmtRes::getDouble(int idx) {
    XX(double);
}
#undef XX

std::string MySQLStmtRes::getString(int idx) {
    return std::string(m_datas[idx].data, m_datas[idx].length);
}
 
std::string MySQLStmtRes::getBlob(int idx) {
    return std::string(m_datas[idx].data, m_datas[idx].length);
}
 
time_t MySQLStmtRes::getTime(int idx) {
    MYSQL_TIME* v = (MYSQL_TIME*)m_datas[idx].data;
    time_t ts = 0;
    mysql_time_to_time_t(*v, ts);
    return ts;
}

bool MySQLStmtRes::next(){
    return !mysql_stmt_fetch(m_stmt->getRaw());
}

MySQLStmtRes::Data::Data()
    : is_null(0)
    , error(0)
    , type()
    , length(0)
    , data_length(0)
    , data(nullptr){
}

MySQLStmtRes::Data::~Data(){
    if(data){
        delete[] data;
    }
}

void MySQLStmtRes::Data::alloc(size_t size){
    if(data){
        delete[] data;
    }
    data = new char[size]();
    length = size;
    data_length = size;
}

MySQLStmtRes::MySQLStmtRes(std::shared_ptr<MySQLStmt> stmt, int eno, const std::string& estr)
    : m_errno(eno)
    , m_errstr(estr)
    , m_stmt(stmt){
}

MySQLStmtRes::~MySQLStmtRes(){
    if(!m_errno){
        mysql_stmt_free_result(m_stmt->getRaw());
    }
}

MySQLManager::MySQLManager()
    : m_maxConn(10){
    mysql_library_init(0, nullptr, nullptr);
}

MySQLManager::~MySQLManager(){
    mysql_library_end();
    for(auto& i : m_conns){
        for(auto& conn : i.second){
            delete conn;
        }
    }
}

MySQL::ptr MySQLManager::get(const std::string& name){
    MutexType::Lock lock(m_mutex);
    auto it = m_conns.find(name);
    if(it != m_conns.end()){
        if(!it->second.empty()){
            // 该数据库有连接对象
            // 取出第一个连接对象
            MySQL* rt = it->second.front();
            it->second.pop_front();
            lock.unlock();
            if(!rt->isNeedCheck()){
                // 更新使用时间
                rt->m_lastUsedTime = time(0);
                // 绑定删除器函数, std::placeholders::_1占位符回自动填入自身原始指针
                return MySQL::ptr(rt, std::bind(&MySQLManager::freeMySQL, this, name, std::placeholders::_1));
            }
            if(rt->ping()){
                rt->m_lastUsedTime = time(0);
                return MySQL::ptr(rt, std::bind(&MySQLManager::freeMySQL, this, name, std::placeholders::_1));
            }else if(rt->connect()){
                // 重新连接
                rt->m_lastUsedTime = time(0);
                return MySQL::ptr(rt, std::bind(&MySQLManager::freeMySQL, this, name, std::placeholders::_1));
            }else{
                // 无法连接
                return nullptr;
            }
        }
    }
    // 连接池为空,根据配置重新创建新连接
    auto config = g_mysql_dbs->getValue();
    auto sit = config.find(name);
    std::map<std::string, std::string> args;
    if(sit != config.end()){
        // 有对应数据库的配置文件
        args = sit->second;
    } else{
        // 如果配置中找不到，再检查 m_dbDefines 中是否有定义
        sit = m_dbDefines.find(name);
        if(sit != m_dbDefines.end()){
            args = sit->second;
        }else{
            return nullptr;
        }
    }
    lock.unlock();

    // 创建新连接
    MySQL* rt = new MySQL(args);
    if(rt->connect()){
        rt->m_lastUsedTime = time(0);
        return MySQL::ptr(rt, std::bind(&MySQLManager::freeMySQL, this, name, std::placeholders::_1));
    }else{
        delete rt;
        return nullptr;
    }
}   

void MySQLManager::registerMySQL(const std::string& name, const std::map<std::string, std::string>& m_paras){
    MutexType::Lock lock(m_mutex);
    m_dbDefines[name] = m_paras;
}

void MySQLManager::checkConnection(int sec){
    time_t now = time(0);
    std::vector<MySQL*> conns;
    MutexType::Lock lock(m_mutex);
    for(auto& i : m_conns){
        // 每个数据库的连接池
        for(auto it = i.second.begin(); it != i.second.end();){
            if((int)(now - (*it)->m_lastUsedTime) >= sec){
                // 过期
                auto tmp = *it;
                i.second.erase(it++);
                conns.push_back(tmp);
            }else{
                it++;
            }
        }
    }
    lock.unlock();
    for(auto& i : conns){
        delete i;
    }
}

int MySQLManager::execute(const std::string& name, const char* format, ...){
    va_list ap;
    va_start(ap, format);
    int rt = execute(name, format, ap);
    va_end(ap);
    return rt;
}

int MySQLManager::execute(const std::string& name, const char* format, va_list ap){
    auto conn = get(name);
    if(!conn){
        SYLAR_LOG_ERROR(g_logger) << "MySQLManager::execute, get(" << name
            << ") fail, format=" << format; 
        return -1;
    }
    return conn->execute(format, ap);
}

int MySQLManager::execute(const std::string& name, const std::string& sql){
    auto conn = get(name);
    if(!conn) {
        SYLAR_LOG_ERROR(g_logger) << "MySQLManager::execute, get(" << name
            << ") fail, sql=" << sql;
        return -1;
    }
    return conn->execute(sql);
}

ISQLData::ptr MySQLManager::query(const std::string& name, const char* format, ...){
    va_list ap;
    va_start(ap, format);
    auto res = query(name, format, ap);
    va_end(ap);
    return res;
}

ISQLData::ptr MySQLManager::query(const std::string& name, const char* format, va_list ap){
    auto conn = get(name);
    if(!conn) {
        SYLAR_LOG_ERROR(g_logger) << "MySQLManager::query, get(" << name
            << ") fail, format=" << format;
        return nullptr;
    }
    return conn->query(format, ap);
}

ISQLData::ptr MySQLManager::query(const std::string& name, const std::string& sql){
    auto conn = get(name);
    if(!conn) {
        SYLAR_LOG_ERROR(g_logger) << "MySQLManager::query, get(" << name
            << ") fail, sql=" << sql;
        return nullptr;
    }
    return conn->query(sql);
}

MySQLTransaction::ptr MySQLManager::openTransaction(const std::string& name, bool auto_commit){
    auto conn = get(name);
    if(!conn){
        SYLAR_LOG_ERROR(g_logger) << "MySQLManager::openTransaction, get(" << name
            << ") fail";
        return nullptr;
    }
    MySQLTransaction::ptr trans(MySQLTransaction::Create(conn, auto_commit));
    return trans;
}

void MySQLManager::freeMySQL(const std::string& name, MySQL* m){
    if(m->m_mysql){
        // 连接对象有效
        MutexType::Lock lock(m_mutex);
        if(m_conns[name].size() < (size_t)m->m_poolsize){
            // 连接池未满, 回收利用
            m_conns[name].push_back(m);
            return;
        }
    }
    delete m;
}


ISQLData::ptr MySQLUtil::Query(const std::string& name, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    auto rpy = Query(name, format, ap);
    va_end(ap);
    return rpy;
}
 
ISQLData::ptr MySQLUtil::Query(const std::string& name, const char* format,va_list ap) {
    auto m = MySQLMgr::GetInstance()->get(name);
    if(!m) {
        return nullptr;
    }
    return m->query(format, ap);
}
 
ISQLData::ptr MySQLUtil::Query(const std::string& name, const std::string& sql) {
    auto m = MySQLMgr::GetInstance()->get(name);
    if(!m) {
        return nullptr;
    }
    return m->query(sql);
}


ISQLData::ptr MySQLUtil::TryQuery(const std::string& name, uint32_t count, const char* format, ...) {
    for(uint32_t i = 0; i < count; ++i) {
        va_list ap;
        va_start(ap, format);
        auto rpy = Query(name, format, ap);
        va_end(ap);
        if(rpy) {
            return rpy;
        }
    }
    return nullptr;
}
 
ISQLData::ptr MySQLUtil::TryQuery(const std::string& name, uint32_t count, const std::string& sql) {
    for(uint32_t i = 0; i < count; ++i) {
        auto rpy = Query(name, sql);
        if(rpy) {
            return rpy;
        }
    }
    return nullptr;
 
}

int MySQLUtil::Execute(const std::string& name, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    auto rpy = Execute(name, format, ap);
    va_end(ap);
    return rpy;
}

int MySQLUtil::Execute(const std::string& name, const char* format, va_list ap) {
    auto m = MySQLMgr::GetInstance()->get(name);
    if(!m) {
        return -1;
    }
    return m->execute(format, ap);
}
 
int MySQLUtil::Execute(const std::string& name, const std::string& sql) {
    auto m = MySQLMgr::GetInstance()->get(name);
    if(!m) {
        return -1;
    }
    return m->execute(sql);
 
}
 
int MySQLUtil::TryExecute(const std::string& name, uint32_t count, const char* format, ...) {
    int rpy = 0;
    for(uint32_t i = 0; i < count; ++i) {
        va_list ap;
        va_start(ap, format);
        rpy = Execute(name, format, ap);
        va_end(ap);
        if(!rpy) {
            return rpy;
        }
    }
    return rpy;
}
 
int MySQLUtil::TryExecute(const std::string& name, uint32_t count, const std::string& sql) {
    int rpy = 0;
    for(uint32_t i = 0; i < count; ++i) {
        rpy = Execute(name, sql);
        if(!rpy) {
            return rpy;
        }
    }
    return rpy;
}
