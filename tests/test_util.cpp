
#include "sylar/sylar.h"

Logger::ptr g_logger = SYLAR_LOG_ROOT();

void test2() {
    std::cout << BacktraceToString() << std::endl;
}
void test1() {
    test2();
}

void test_backtrace() {
    test1();
}

int main() {
    SYLAR_LOG_INFO(g_logger) << GetCurrentMS();
    SYLAR_LOG_INFO(g_logger) << GetCurrentUS();
    SYLAR_LOG_INFO(g_logger) << ToUpper("hello");
    SYLAR_LOG_INFO(g_logger) << ToLower("HELLO");
    SYLAR_LOG_INFO(g_logger) << Time2Str();
    SYLAR_LOG_INFO(g_logger) << Str2Time("1970-01-01 00:00:00"); // -28800

    std::vector<std::string> files;
    FSUtil::ListAllFile(files, "./sylar", ".cpp");
    for (auto &i : files) {
        SYLAR_LOG_INFO(g_logger) << i;
    }

    // todo, more...

    test_backtrace();

    SYLAR_ASSERT2(false, "assert");
    // if (SYLAR_UNLIKELY(!(false))){
    //     std::cout << "false" << std::endl;
    //     assert(false); 
    // }
    // SYLAR_ASSERT(false);
    return 0;
}