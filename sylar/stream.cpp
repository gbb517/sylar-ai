#include "stream.h"

int Stream::readFixSize(void* buffer, size_t length){
    // 读入length长度的内容--内部可以分多几次读取
    size_t offset = 0;
    int64_t left = length;
    while(left > 0){
        int64_t len = read((char*)buffer + offset, left);
        if(len <= 0){
            // 返回error或关闭信号
            return len;
        }
        left -= len;
        offset += len;
    }
    return length;    // 结束
}

int Stream::readFixSize(ByteArray::ptr ba, size_t length){
    int64_t left = length;
    while(left > 0){
        int64_t len = read(ba, left);
        if(len <= 0){
            return len;
        }
        left -= len;
    }
    return length;
}

int Stream::writeFixSize(const void* buffer, size_t length){
    size_t offset = 0;
    int64_t left = length;
    while(left > 0){
        int64_t len = write((const char*)buffer + offset, left);
        if(len <= 0){
            return len;
        }
        left -= len;
        offset += len;
    }
    return length;
}

int Stream::writeFixSize(const ByteArray::ptr ba, size_t length){
    int64_t left = length;
    while(left > 0){
        int64_t len = write(ba, left);
        if(len <= 0){
            return len;
        }
        left -= len;
    }
    return length;
}