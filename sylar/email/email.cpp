#include "email.h"
#include <fstream>
#include <sstream>
#include "sylar/util/hash_util.h" // base64
#include "sylar/util.h" // FSUtil
#include "sylar/log.h"

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");

/**
 * @brief 创建附件实体
 * 1. 读取二进制文件
 * 2. 进行 Base64 编码（SMTP 协议要求二进制文件必须编码传输）
 * 3. 设置 MIME 头部
 */
EMailEntity::ptr EMailEntity::CreateAttach(const std::string& filename) {
    std::ifstream ifs(filename, std::ios::binary); // 二进制模式打开
    if(!ifs) {
        SYLAR_LOG_ERROR(g_logger) << "open attach file fail: " << filename;
        return nullptr;
    }

    std::string buf;
    buf.resize(1024);
    EMailEntity::ptr entity(new EMailEntity);
    
    // 循环读取文件内容到 entity->m_content
    while(ifs.read(&buf[0], buf.size())) {
        entity->m_content.append(buf.c_str(), ifs.gcount());
    }
    // 处理最后剩余的字节 (read返回false但gcount可能大于0)
    if(ifs.gcount() > 0) {
        entity->m_content.append(buf.c_str(), ifs.gcount());
    }
    
    // 内容 Base64 编码
    entity->m_content = base64encode(entity->m_content);
    
    // 设置附件相关的 MIME 头
    entity->addHeader("Content-Transfer-Encoding", "base64");
    entity->addHeader("Content-Disposition", "attachment");
    // 设置文件名 (FSUtil::Basename 用于从路径 /a/b/c.txt 中提取 c.txt)
    entity->addHeader("Content-Type", "application/octet-stream;name=" + FSUtil::Basename(filename));
    
    return entity;
}

void EMailEntity::addHeader(const std::string& key, const std::string& val) {
    m_headers[key] = val;
}

std::string EMailEntity::getHeader(const std::string& key, const std::string& def) {
    auto it = m_headers.find(key);
    return it == m_headers.end() ? def : it->second;
}

/**
 * @brief 将实体转为字符串
 * 格式示例:
 * Content-Type: ...
 * Content-Transfer-Encoding: base64
 * \r\n
 * [Base64 Encoded Data]
 * \r\n
 */
std::string EMailEntity::toString() const {
    std::stringstream ss;
    for(auto& i : m_headers) {
        ss << i.first << ": " << i.second << "\r\n";
    }
    ss << m_content << "\r\n";
    return ss.str();
}

/**
 * @brief 创建邮件对象
 */
EMail::ptr EMail::Create(const std::string& from_address, const std::string& from_passwd
                         ,const std::string& title, const std::string& body
                         ,const std::vector<std::string>& to_address
                         ,const std::vector<std::string>& cc_address
                         ,const std::vector<std::string>& bcc_address) {
    EMail::ptr email(new EMail);
    email->setFromEMailAddress(from_address);
    email->setFromEMailPasswd(from_passwd);
    email->setTitle(title);
    email->setBody(body);
    email->setToEMailAddress(to_address);
    email->setCcEMailAddress(cc_address);
    email->setBccEMailAddress(bcc_address);
    return email;
}

void EMail::addEntity(EMailEntity::ptr entity) {
    m_entitys.push_back(entity);
}
