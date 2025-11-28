/*
    asr自动语音识别与tts文本转语音服务
*/  
#pragma once
#include <string>
#include <memory>
#include <fstream>
#include <sstream>
#include <chrono>
#include "sylar/util/json_util.h"

class AISpeechProcessor{
public:
    typedef std::shared_ptr<AISpeechProcessor> ptr;

    /**
     * @brief 构造函数
     * @param clientId 百度AI的API Key
     * @param clientSecret 百度AI的Secret Key
     * @param cuid 用户唯一标识
     */
    AISpeechProcessor(const std::string& clientid, const std::string& clientsecret, 
                    const std::string& cuid = "3nt0aST8er7M4NbG7hAaVvD9y5eJOh5D");
    
    /**
     * @brief 初始化，获取 Access Token
     * @return 是否成功
     */
    bool init();

    /**
     * @brief 语音识别 (ASR)
     * @param speechData base64编码的语音数据
     * @param format 语音文件格式，如 "pcm"
     * @param rate 采样率，如 16000
     * @param channel 声道数，如 1
     * @return 识别出的文本，失败返回空字符串
     */
    std::string recognize(const std::string& speechData, const std::string& format = "pcm",
                          int rate = 16000, int channel = 1);
                
    /**
     * @brief 语音合成 (TTS) 长文本轮询
     * @param text 要合成的文本
     * @return 合成后语音文件的URL，失败返回空字符串
     */
    std::string synthesize(const std::string& text, const std::string& format = "mp3-16k",
                           const std::string& lang = "zh", int speed = 5, int pitch = 5, int volume = 5);

      
    /**
     * @brief 语音合成 (TTS) 短文本异步io通知
     * @param text 要合成的文本
     * @return 合成后语音文件的URL，失败返回空字符串
     */
    std::string synthesize_short(const std::string& text, int speed = 5, int pitch = 5, int volume = 5, int person = 1);                       

private:
    /**
     * @brief 从百度AI平台获取 Access Token
     */
    std::string getAccessToken();

    std::string m_clientId;
    std::string m_clientSecret;
    std::string m_cuid;
    std::string m_token;    
};