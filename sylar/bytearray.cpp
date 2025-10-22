
#include <fstream>
#include <sstream>
#include <string.h>
#include <iomanip>
#include <cmath>

#include "bytearray.h"
#include "endian.h"
#include "log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

ByteArray::Node::Node(size_t s)
    : ptr(new char[s])
    , next(nullptr)
    , size(s){
}

ByteArray::Node::Node()
    : ptr(nullptr)
    , next(nullptr)
    , size(0){
}

ByteArray::Node::~Node(){
    if(ptr){
        delete[] ptr;
    }
}

ByteArray::ByteArray(size_t base_size)
    : m_baseSize(base_size)
    , m_position(0)
    , m_capacity(base_size)
    , m_size(0)
    , m_endian(SYLAR_BIG_ENDIAN)
    , m_root(new Node(base_size))
    , m_cur(m_root){
}

ByteArray::~ByteArray(){
    Node* tmp = m_root;
    while(tmp){
        m_cur = tmp;
        tmp = tmp->next;
        delete m_cur;
    }
}

bool ByteArray::isLittleEndian() const {
    return m_endian == SYLAR_LITTLE_ENDIAN;
}

void ByteArray::setIsLittleEndian(bool val){
    if(val){
        m_endian = SYLAR_LITTLE_ENDIAN;
    } else {
        m_endian = SYLAR_BIG_ENDIAN;
    }
}

// 写入原始数据类型
void ByteArray::writeFint8(int8_t value){
    write(&value, sizeof(value));
}
void ByteArray::writeFuint8(uint8_t value){
    write(&value, sizeof(value));
}
void ByteArray::writeFint16(int16_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}
void ByteArray::writeFuint16(uint16_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}
void ByteArray::writeFint32(int32_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}
void ByteArray::writeFuint32(uint32_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}
void ByteArray::writeFint64(int64_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}
void ByteArray::writeFuint64(uint64_t value){
    if(m_endian != SYLAR_BYTE_ORDER){
        value = byteswap(value);
    }
    write(&value, sizeof(value));
}

// Zigzag
/*
编码：
    正数​​：ZigZag(n) = 2 * n（左移1位）
    ​负数​​：ZigZag(n) = 2 * |n| - 1（绝对值左移1位后减1）
解码：
    ​​右移一位​​（n >> 1）：恢复原始数值的绝对值部分（去掉 ZigZag 编码时左移的1位）。
    ​符号位处理​​（-(n & 1)）：根据最低位判断符号（0为正，1为负），通过异或操作还原补码形式的负数。
*/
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
    } else {
        return v * 2;
    }
}    

static int32_t DecodeZigzag32(const uint32_t &v){
    return (v >> 1) ^ (- (v & 1));
} 

static int64_t DecodeZigzag64(const uint64_t& v) {
    return (v >> 1) ^ (-(v & 1));
}

void ByteArray::writeInt32(int32_t value){
    writeUint32(EncodeZigzag32(value));
}

void ByteArray::writeUint32(uint32_t value){
    uint8_t tmp[5];     // 1~5字节
    uint8_t i = 0;
    while(value >= 0x80){   // 1000 0000 大于说明需要超过8位来存剩下的数，继续
        tmp[i++] = (value & 0x7f) | 0x80;   // ((value & 0111 1111) | 1000 0000)
        value >>= 7;
    }
    tmp[i++] = value;
    write(tmp, i);
}

void ByteArray::writeInt64(int64_t value){
    writeUint64(EncodeZigzag64(value));
}

void ByteArray::writeUint64(uint64_t value){
    uint8_t tmp[10];    // 1~10字节
    uint8_t i = 0;
    while(value >= 0x80){
        tmp[i++] = (value & 0x7f) | 0x80;
        value >>= 7;
    }
    tmp[i++] = value;
    write(tmp, i);
}


void ByteArray::writeFloat(float value){
    uint32_t v;
    memcpy(&v, &value, sizeof(value));
    writeFuint32(v);
}

void ByteArray::writeDouble(double value){
    uint64_t v;
    memcpy(&v, &value, sizeof(value));
    writeFuint64(v);
}

void ByteArray::writeStringF16(const std::string& value){
    writeFuint16(value.size());
    write(value.c_str(), value.size());
}

void ByteArray::writeStringF32(const std::string& value){
    writeFuint32(value.size());
    write(value.c_str(), value.size());
}

void ByteArray::writeStringF64(const std::string& value){
    writeFuint64(value.size());
    write(value.c_str(), value.size());
}

void ByteArray::writeStringVint(const std::string& value){
    writeUint64(value.size());      // 直接写入varint
    write(value.c_str(), value.size());
}

void ByteArray::writeStringWithoutLength(const std::string& value){
    write(value.c_str(), value.size());
}

int8_t ByteArray::readFint8(){
    int8_t v;
    read(&v, sizeof(v));
    return v;
}

uint8_t ByteArray::readFuint8(){
    uint8_t v;
    read(&v, sizeof(v));
    return v;
}

#define XX(type)                        \
    type v;                             \
    read(&v, sizeof(v));                \
    if(m_endian == SYLAR_BYTE_ORDER){   \
        return v;                       \
    } else {                            \
        return byteswap(v);             \
    }

int16_t ByteArray::readFint16(){
    XX(int16_t);
}
uint16_t ByteArray::readFuint16(){
    XX(uint16_t);
}
int32_t ByteArray::readFint32(){
    XX(int32_t);
}
uint32_t ByteArray::readFuint32(){
    XX(uint32_t);
}
int64_t ByteArray::readFint64(){
    XX(int64_t);
}
uint64_t ByteArray::readFuint64(){
    XX(uint64_t);
}

#undef XX

int32_t ByteArray::readInt32(){
    return DecodeZigzag32(readUint32());
}

uint32_t ByteArray::readUint32(){
    // varint32 -> uint32
    uint32_t result = 0;
    for(int i = 0; i < 32; i += 7){
        uint8_t b = readFuint8();   // 读出8位 —— 32位数据的低8位
        // (<< i) 确保在原来位置
        if(b < 0x80){
            // 后续无数据
            result |= ((uint32_t)b) << i;
            break;
        } else {
            result |= (((uint32_t)(b & 0x7f)) << i);
        }
    }
    return result;
}

int64_t ByteArray::readInt64(){
    return DecodeZigzag64(readUint64());
}

uint64_t ByteArray::readUint64(){
    uint64_t result = 0;
    for(int i = 0; i < 64; i += 7){
        uint8_t b = readFuint8();
        if(b < 0x80){
            result |= ((uint64_t)b)  << i;
            break;
        } else {
            result |= (((uint64_t)(b & 0x7f)) << i);
        }
    }
    return result;
}



float ByteArray::readFloat(){
    uint32_t v = readFint32();
    float value;
    memcpy(&value, &v, sizeof(v));
    return value;
}

double ByteArray::readDouble(){
    uint64_t v = readFint64();
    double value;
    memcpy(&value, &v, sizeof(v));
    return value;
}

std::string ByteArray::readStringF16(){
    uint16_t len = readFuint16();    // 长度
    std::string buff;
    buff.resize(len);
    read(&buff[0], len);
    return buff;
}

std::string ByteArray::readStringF32() {
    uint32_t len = readFuint32();
    std::string buff;
    buff.resize(len);
    read(&buff[0], len);
    return buff;
}

std::string ByteArray::readStringF64(){
    uint64_t len = readFuint64();
    std::string buff;
    buff.resize(len);
    read(&buff[0], len);
    return buff;
}

std::string ByteArray::readStringVint(){
    uint64_t len = readUint64();
    std::string buff;
    buff.resize(len);
    read(&buff[0], len);
    return buff;
}

void ByteArray::clear(){
    m_position = m_size = 0;
    m_capacity = m_baseSize;
    Node *tmp = m_root->next;
    while(tmp){
        m_cur = tmp;
        tmp = tmp->next;
        delete m_cur;
    }
    m_cur = m_root;
    m_root->next = NULL;
}

void ByteArray::write(const void* buf, size_t size){
    if(size == 0){
        return;
    }

    addCapacity(size);

    size_t npos = m_position % m_baseSize;  // 当前块内的偏移量
    size_t ncap = m_cur->size - npos;       // 当前块剩余容量
    size_t bpos = 0;                        // 缓冲区偏移量

    while(size > 0){
        if(ncap >= size){
            // 足够存入
            memcpy(m_cur->ptr + npos, (const char*)buf + bpos, size);
            if(m_cur->size == (npos + size)){
                // 当前块刚好使用完
                m_cur = m_cur->next;
            }
            // 偏移更新
            m_position += size;
            bpos += size;
            size = 0;
        } else {
            // 不够
            memcpy(m_cur->ptr + npos, (const char*)buf + bpos, ncap);
            m_position += ncap;
            bpos += ncap;
            size -= ncap;
            m_cur = m_cur->next;
            ncap = m_cur->size;
            npos = 0;
            // 继续插入剩余内容
        }
    }
    if(m_position > m_size){
        // 更新size
        m_size = m_position;
    }
}

void ByteArray::read(void* buf, size_t size){
    if(size > getReadSize()){
        // 不够读取
        throw std::out_of_range("not enough len");
    }

    // 需要配合 重置读取位置 setPosition(0)
    size_t npos = m_position % m_baseSize;  // 当前块内的偏移量
    size_t ncap = m_cur->size - npos;       // 当前块剩余可读字节数
    size_t bpos = 0;                        // 目标缓冲区的写入偏移

    while(size > 0){
        if(ncap >= size){
            memcpy((char*)buf + bpos, m_cur->ptr + npos, size);
            if(m_cur->size == (npos + size)){
                m_cur = m_cur->next;
            }
            m_position += size;
            bpos += size;
            size = 0;
        } else {
            memcpy((char*)buf + bpos, m_cur->ptr + npos, ncap);
            m_position += ncap;
            bpos += ncap;
            size -= ncap;
            m_cur = m_cur->next; 
            ncap = m_cur->size;
            npos = 0;
        }
    }
}

void ByteArray::read(void* buf, size_t size, size_t position) const{
    if(size > (m_size - position)){
        throw std::out_of_range("not enough len");
    }

    size_t npos = position % m_baseSize;
    size_t ncap = m_cur->size - npos;
    size_t bpos = 0;
    Node* cur = m_cur;
    while(size > 0){
        if(ncap >= size){
            memcpy((char*)buf + bpos, cur->ptr + npos, size);
            if(cur->size == (npos + size)){
                cur = cur->next;
            }
            position += size;
            bpos += size;
            size = 0;
        } else { 
            memcpy((char*)buf + bpos, cur->ptr + npos, ncap);
            position += ncap;
            bpos += ncap;
            size -= ncap;
            cur = cur->next;
            ncap = cur->size;
            npos = 0;
        }
    }   
}

void ByteArray::setPosition(size_t v){
    if(v > m_position){
        throw std::out_of_range("set_position out of range");
    }
    m_position = v;
    if(m_position > m_size){
        m_size = m_position;
    }
    m_cur = m_root;
    while(v > m_cur->size){
        // 找到对应的块
        v -= m_cur->size;
        m_cur = m_cur->next;
    }
    if(v == m_cur->size){
        m_cur = m_cur->next;
    }
}

bool ByteArray::writeToFile(const std::string& name) const{
    std::ofstream ofs;
    // ​​覆盖写入 | 二进制
    ofs.open(name, std::ios::trunc | std::ios::binary);
    if(!ofs){
        SYLAR_LOG_ERROR(g_logger) << "writeToFile name=" << name
            << " error , errno=" << errno << " errstr=" << strerror(errno);
        return false;
    }

    int64_t read_size = getReadSize();
    int64_t pos = m_position;
    Node* cur = m_cur;

    while(read_size > 0){
        int diff = pos % m_baseSize;
        // 当前是否满足一块
        int64_t len = (read_size > (int64_t)m_baseSize ? m_baseSize : read_size) - diff;
        ofs.write(cur->ptr + diff, len);
        cur = cur->next;
        pos += len;
        read_size -= len;
    }
    return true;
}

bool ByteArray::readFromFile(const std::string& name){
    std::ifstream ifs;
    ifs.open(name, std::ios::binary);
    if(!ifs) {
        SYLAR_LOG_ERROR(g_logger) << "readFromFile name=" << name
            << " error, errno=" << errno << " errstr=" << strerror(errno);
        return false;
    }

    std::shared_ptr<char> buff(new char[m_baseSize], [](char* ptr){ delete[] ptr;});
    while(!ifs.eof()){
        ifs.read(buff.get(), m_baseSize);
        // 写入本地ByteArray块
        write(buff.get(), ifs.gcount());
    }
    return true;
}

void ByteArray::addCapacity(size_t size){
    if(size == 0){
        return;
    }
    size_t old_cap = getCapacity();
    if(old_cap >= size){
        return;
    }

    // 需要扩容大小
    size = size - old_cap;
    size_t count = ceil(1.0 * size / m_baseSize);
    Node* tmp = m_root;
    while(tmp->next){
        // 到最后一块
        tmp = tmp->next;
    }

    Node* first = NULL;
    for(size_t i = 0; i < count; i++){
        // 创建count块
        tmp->next = new Node(m_baseSize);
        if(first == NULL){
            // 指向新创建的第一块
            first = tmp->next;
        }
        tmp = tmp->next;
        m_capacity += m_baseSize;
    }

    if(old_cap == 0){
        m_cur = first;  // 初始化m_cur
    }
}

std::string ByteArray::toString() const{
    std::string str;
    str.resize(getReadSize());
    if(str.empty()){
        return str;
    }
    read(&str[0], str.size(), m_position);
    return str;
}

std::string ByteArray::toHexString() const{
    std::string str = toString();
    std::stringstream ss;

    for(size_t i = 0; i < str.size(); i++){
        if(i > 0 && i % 32 == 0){
            // 32个 一行
            ss << std::endl;
        }
        ss  << std::setw(2) << std::setfill('0') << std::hex
            << (int)(uint8_t)str[i] << " "; // 8位一起输出   
    }

    return ss.str();
}

uint64_t ByteArray::getReadBuffers(std::vector<iovec>& buffers, uint64_t len) const{
    len = len > getReadSize() ? getReadSize() : len;
    if(len == 0){
        return 0;
    }

    uint64_t size = len;
    size_t npos = m_position % m_baseSize;
    size_t ncap = m_cur->size - npos;
    struct iovec iov;       // 依次将数据存入iovec中
    Node* cur = m_cur;

    while(len > 0){
        if(ncap >= len){
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = len;
            len = 0;
        } else {
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = ncap;
            len -= ncap;
            cur = cur->next;
            ncap = cur->size;
            npos = 0;
        }
        buffers.push_back(iov);
    }
    return size;
}

uint64_t ByteArray::getReadBuffers(std::vector<iovec>& buffers, uint64_t len, uint64_t position) const{
    len = len > getReadSize() ? getReadSize() : len;
    if(len == 0){
        return 0;
    }

    uint64_t size = len;
    size_t npos = position % m_baseSize;
    size_t count = position / m_baseSize;
    Node* cur = m_root;
    while(count > 0){
        cur = cur->next;
        count--;
    }

    size_t ncap = cur->size - npos;
    struct iovec iov;
    while(len > 0){
        if(ncap >= len){
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = len;
            len = 0;
        } else {
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = ncap;
            len -= ncap;
            cur = cur->next;
            ncap = cur->size;
            npos = 0;
        }
        buffers.push_back(iov);
    }
    return size;
}

uint64_t ByteArray::getWriteBuffers(std::vector<iovec>& buffers, uint64_t len){
    // 获取待写入缓冲区，批量写入
    if(len == 0){
        return 0;
    }

    addCapacity(len);
    uint64_t size = len;

    size_t npos = m_position % m_baseSize;
    size_t ncap = m_cur->size - npos;
    struct iovec iov;
    Node* cur = m_cur;
    while(len > 0){
        if(ncap > len){
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = len;
            len = 0;
        } else {
            iov.iov_base = cur->ptr + npos;
            iov.iov_len = ncap;
            len -= ncap;
            cur = cur->next;
            ncap = cur->size;
            npos = 0;
        }
        buffers.push_back(iov);
    }
    return size;
}