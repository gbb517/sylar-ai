#pragma once 

#include <memory>
#include <string>
#include <vector>
#include <map>

/**
 * @brief 邮件实体类
 * @details 通常用于表示邮件的附件（Attachment）或其他 MIME 部分。
 *          它包含了这部分内容的 Header（如 Content-Type）和 Base64 编码后的正文。
 */
class EMailEntity {
public:
    typedef std::shared_ptr<EMailEntity> ptr;

    /**
     * @brief 创建一个附件实体
     * @param filename 本地文件路径
     * @return 返回创建好的实体对象，如果文件不存在可能内容为空
     */
    static EMailEntity::ptr CreateAttach(const std::string& filename);

    /**
     * @brief 添加头部信息
     * @param key 键 (例如 "Content-Type")
     * @param val 值 (例如 "application/octet-stream")
     */
    void addHeader(const std::string& key, const std::string& val);

    /**
     * @brief 获取头部信息
     */
    std::string getHeader(const std::string& key, const std::string& def = "");

    const std::string& getContent() const { return m_content;}
    void setContent(const std::string& v) { m_content = v;}

    /**
     * @brief 将实体序列化为字符串
     * @return 符合 MIME 格式的字符串
     */
    std::string toString() const;
private:
    std::map<std::string, std::string> m_headers; // 存储该部分的 MIME 头
    std::string m_content; // 存储内容（通常是经过 Base64 编码的文件二进制数据）
};

/**
 * @brief 邮件主类
 * @details 包含发件人、收件人、标题、正文以及附件列表。
 */
class EMail {
public:
    typedef std::shared_ptr<EMail> ptr;

    /**
     * @brief 工厂方法：创建一个邮件对象
     * @param from_address 发件人邮箱地址
     * @param from_passwd 发件人授权码 (不是登录密码)
     * @param title 邮件标题
     * @param body 邮件正文
     * @param to_address 收件人列表
     * @param cc_address 抄送列表 (可选)
     * @param bcc_address 密送列表 (可选)
     */
    static EMail::ptr Create(const std::string& from_address, const std::string& from_passwd
                            ,const std::string& title, const std::string& body
                            ,const std::vector<std::string>& to_address
                            ,const std::vector<std::string>& cc_address = {}
                            ,const std::vector<std::string>& bcc_address = {});

    // --- Getters ---
    const std::string& getFromEMailAddress() const { return m_fromEMailAddress;}
    const std::string& getFromEMailPasswd() const { return m_fromEMailPasswd;}
    const std::string& getTitle() const { return m_title;}
    const std::string& getBody() const { return m_body;}

    // --- Setters ---
    void setFromEMailAddress(const std::string& v) { m_fromEMailAddress = v;}
    void setFromEMailPasswd(const std::string& v) { m_fromEMailPasswd = v;}
    void setTitle(const std::string& v) { m_title = v;}
    void setBody(const std::string& v) { m_body = v;}

    // --- 收件人相关 ---
    const std::vector<std::string>& getToEMailAddress() const { return m_toEMailAddress;}
    const std::vector<std::string>& getCcEMailAddress() const { return m_ccEMailAddress;}
    const std::vector<std::string>& getBccEMailAddress() const { return m_bccEMailAddress;}

    void setToEMailAddress(const std::vector<std::string>& v) { m_toEMailAddress = v;}
    void setCcEMailAddress(const std::vector<std::string>& v) { m_ccEMailAddress = v;}
    void setBccEMailAddress(const std::vector<std::string>& v) { m_bccEMailAddress = v;}

    /**
     * @brief 添加一个附件实体
     */
    void addEntity(EMailEntity::ptr entity);
    const std::vector<EMailEntity::ptr>& getEntitys() const { return m_entitys;}

    /**
     * @brief 辅助函数：方便添加单个收件人
     */
    void addToEMailAddress(const std::string& v) { m_toEMailAddress.push_back(v); }

private:
    std::string m_fromEMailAddress; // 发件人
    std::string m_fromEMailPasswd;  // 授权码
    std::string m_title;            // 标题
    std::string m_body;             // 正文
    std::vector<std::string> m_toEMailAddress;  // 收件人
    std::vector<std::string> m_ccEMailAddress;  // 抄送
    std::vector<std::string> m_bccEMailAddress; // 密送
    std::vector<EMailEntity::ptr> m_entitys;    // 附件列表
};