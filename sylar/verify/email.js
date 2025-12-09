const nodemailer = require('nodemailer');
const config = require('./config');

/**
 * 创建邮件传输对象
 * 使用 SMTP 服务
 */
let transporter = nodemailer.createTransport({
    service: config.email.service, // 例如 '163'、'qq'
    auth: {
        user: config.email.user, // 邮箱账号
        pass: config.email.pass  // 授权码
    }
});

/**
 * 发送邮件函数
 * @param {string} mailOptions_ - 包含 from, to, subject, text 等信息
 * @returns {Promise}
 */
function SendMail(mailOptions_) {
    return new Promise((resolve, reject) => {
        transporter.sendMail(mailOptions_, function(error, info){
            if (error) {
                console.log("Send Email Error: ", error);
                reject(error);
            } else {
                console.log('Email sent: ' + info.response);
                resolve(info);
            }
        });
    });
}

module.exports.SendMail = SendMail;