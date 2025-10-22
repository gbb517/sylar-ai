/**
 * @file test_bytearray.cc
 * @brief Bytearray类测试
 * @version 0.1
 * @date 2021-09-18
 */
#include <algorithm>
#include <sylar/sylar.h>

static Logger::ptr g_logger = SYLAR_LOG_ROOT();

static uint32_t EncodeZigzag32(const int32_t &v){
    if(v < 0){
        return ((uint32_t)(-v)) * 2 - 1;
    } else {
        return v * 2;
    }
}

static uint64_t EncodeZigzag64(const int64_t &v){
    if(v < 0){
        return ((uint64_t)(-v)) * 2 - 1;
        // return ((uint64_t)(v) << 1) ^ (v >> 63);  // 位运算统一处理
    } else {
        return v * 2;
    }
}    

static int32_t DecodeZigzag32(const uint32_t &v){
    return (v >> 1) ^ - (v & 1);
} 

static int64_t DecodeZigzag64(const uint64_t& v) {
    std::cout << "(v >> 1)" << (v >> 1) << std::endl;
    std::cout << "- (v & 1)" << - (v & 1) << std::endl;
    return (v >> 1) ^ - (v & 1);
}

void test() {
/* 
 * 测试用例设计：
 * 随机生成长度为len，类型为type的数组，调用write_fun将这个数组全部写入块大小为base_len的ByteArray对象中，
 * 再将ByteArray的当前操作位置重设为0，也就是从起点开始，用read_fun重复读取数据，并与写入的数据比较，
 * 当读取出的数据与写入的数据全部相等时，该测试用例通过
 */
#define XX(type, len, write_fun, read_fun, base_len)               \
    {                                                              \
        std::vector<type> vec;                                     \
        for (int i = 0; i < len; ++i) {                            \
            vec.push_back(rand());                                 \
        }                                                          \
        ByteArray::ptr ba(new ByteArray(base_len));  \
        for (auto &i : vec) {                                      \
            ba->write_fun(i);                                      \
        }                                                          \
        ba->setPosition(0);                                        \
        for (size_t i = 0; i < vec.size(); ++i) {                  \
            type v = ba->read_fun();                               \
            if(v != vec[i]) { std::cout << "v: " << v << " vec[" << i << "]: " << vec[i] << std::endl;} \
            SYLAR_ASSERT(v == vec[i]);                             \
        }                                                          \
        SYLAR_ASSERT(ba->getReadSize() == 0);                      \
        SYLAR_LOG_INFO(g_logger) << #write_fun "/" #read_fun       \
                                               " (" #type ") len=" \
                                 << len                            \
                                 << " base_len=" << base_len       \
                                 << " size=" << ba->getSize();     \
    }

    XX(int8_t, 100, writeFint8, readFint8, 1);
    XX(uint8_t, 100, writeFuint8, readFuint8, 1);
    XX(int16_t, 100, writeFint16, readFint16, 1);
    XX(uint16_t, 100, writeFuint16, readFuint16, 1);
    XX(int32_t, 100, writeFint32, readFint32, 1);
    XX(uint32_t, 100, writeFuint32, readFuint32, 1);
    XX(int64_t, 100, writeFint64, readFint64, 1);
    XX(uint64_t, 100, writeFuint64, readFuint64, 1);

    XX(int32_t, 100, writeInt32, readInt32, 1);
    XX(uint32_t, 100, writeUint32, readUint32, 1);
    XX(int64_t, 100, writeInt64, readInt64, 1);
    XX(uint64_t, 100, writeUint64, readUint64, 1);
#undef XX

/* 
 * 测试用例设计：
 * 在前面的测试用例基础上，增加文件序列化和反序列化操作，
 * 当写入文件的内容与从文件读取出的内容完全一致时，测试用例通过
 */
#define XX(type, len, write_fun, read_fun, base_len)                                  \
    {                                                                                 \
        std::vector<type> vec;                                                        \
        for (int i = 0; i < len; ++i) {                                               \
            vec.push_back(rand());                                                    \
        }                                                                             \
        ByteArray::ptr ba(new ByteArray(base_len));                     \
        for (auto &i : vec) {                                                         \
            ba->write_fun(i);                                                         \
        }                                                                             \
        ba->setPosition(0);                                                           \
        for (size_t i = 0; i < vec.size(); ++i) {                                     \
            type v = ba->read_fun();                                                  \
            SYLAR_ASSERT(v == vec[i]);                                                \
        }                                                                             \
        SYLAR_ASSERT(ba->getReadSize() == 0);                                         \
        SYLAR_LOG_INFO(g_logger) << #write_fun "/" #read_fun                          \
                                               " (" #type ") len="                    \
                                 << len                                               \
                                 << " base_len=" << base_len                          \
                                 << " size=" << ba->getSize();                        \
        ba->setPosition(0);                                                           \
        SYLAR_ASSERT(ba->writeToFile("/tmp/" #type "_" #len "-" #read_fun ".dat"));   \
        ByteArray::ptr ba2(new ByteArray(base_len * 2));                \
        SYLAR_ASSERT(ba2->readFromFile("/tmp/" #type "_" #len "-" #read_fun ".dat")); \
        ba2->setPosition(0);                                                          \
        SYLAR_ASSERT(ba->toString() == ba2->toString());                              \
        SYLAR_ASSERT(ba->getPosition() == 0);                                         \
        SYLAR_ASSERT(ba2->getPosition() == 0);                                        \
    }
    XX(int8_t, 100, writeFint8, readFint8, 1);
    XX(uint8_t, 100, writeFuint8, readFuint8, 1);
    XX(int16_t, 100, writeFint16, readFint16, 1);
    XX(uint16_t, 100, writeFuint16, readFuint16, 1);
    XX(int32_t, 100, writeFint32, readFint32, 1);
    XX(uint32_t, 100, writeFuint32, readFuint32, 1);
    XX(int64_t, 100, writeFint64, readFint64, 1);
    XX(uint64_t, 100, writeFuint64, readFuint64, 1);

    XX(int32_t, 100, writeInt32, readInt32, 1);
    XX(uint32_t, 100, writeUint32, readUint32, 1);
    XX(int64_t, 100, writeInt64, readInt64, 1);
    XX(uint64_t, 100, writeUint64, readUint64, 1);
#undef XX

/* 
 * 测试用例设计：
 * 在前面的测试基础上，增加对字符串序列化/反序列化的测试
 */
#define XX(len, write_fun, read_fun, base_len)                    \
    {                                                             \
        std::string s = "qwertyuiopasdfghjklzxcvbnm";             \
        std::vector<std::string> vec;                             \
        for (int i = 0; i < len; i++) {                           \
            random_shuffle(s.begin(), s.end());                   \
            vec.push_back(s);                                     \
        }                                                         \
        ByteArray::ptr ba(new ByteArray(base_len)); \
        for (auto &i : vec) {                                     \
            ba->write_fun(i);                                     \
        }                                                         \
        ba->setPosition(0);                                       \
        for (size_t i = 0; i < vec.size(); ++i) {                 \
            std::string v = ba->read_fun();                       \
            SYLAR_ASSERT(v == vec[i]);                            \
        }                                                         \
        SYLAR_ASSERT(ba->getReadSize() == 0);                     \
        SYLAR_LOG_INFO(g_logger) << #write_fun "/" #read_fun      \
                                               " ("               \
                                               "string"           \
                                               ") len="           \
                                 << len                           \
                                 << " base_len=" << base_len      \
                                 << " size=" << ba->getSize();    \
    }
    XX(100, writeStringF16, readStringF16, 10);
    XX(100, writeStringF32, readStringF32, 10);
    XX(100, writeStringF64, readStringF64, 10);
    XX(100, writeStringVint, readStringVint, 26);
#undef XX
}

int main(int argc, char *argv[]) {
    test();
    // std::vector<int64_t> vec;
    // for(int i = 0; i < 1; i++){
    //     vec.push_back(rand());
    // }
    // ByteArray::ptr ba(new ByteArray(1));
    // for(auto &v : vec){
    //     std::cout << "writer value: " << v << std::endl;
    //     std::cout << "EncodeZigzag64 value: " << EncodeZigzag64(v) << std::endl;
    //     std::cout << "DecodeZigzag64 value: " << DecodeZigzag64(EncodeZigzag64(v)) << std::endl;
    //     ba->writeInt64(v);

    // }
    // ba->setPosition(0);
    // for(int i = 0; i < 1; i++){
    //     int64_t v = ba->readInt64();
    //     std::cout << "read value: " << v << std::endl;
    // }

    return 0;
}