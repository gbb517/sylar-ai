const grpc = require('@grpc/grpc-js');
const message_proto = require('./proto'); // 假设 proto.js 负责加载 proto
const const_module = require('./const');
const { SendMail } = require('./email');
const config = require('./config');

/**
 * 获取验证码的具体实现
 * call: 请求上下文
 * callback: 回调函数 (error, response)
 */
async function GetVarifyCode(call, callback) {
    console.log("email is ", call.request.email);
    
    try {
        // 1. 生成6位随机数字验证码
        let verifyCode = String(Math.floor(Math.random() * 900000 + 100000));
        
        // 2. 构造邮件内容
        let text_str =  '您的验证码为: ' + verifyCode + '，请在3分钟内完成注册。';
        let mailOptions = {
            from: config.email.user,
            to: call.request.email,
            subject: '【AI Chat】注册验证码',
            text: text_str,
        };

        // 3. 发送邮件
        await SendMail(mailOptions);

        console.log("Verify code sent: ", verifyCode);

        // 4. 返回成功响应给 C++
        callback(null, { 
            email: call.request.email,
            error: const_module.Success,
            code: verifyCode // 将验证码返回给 C++ 端，由 C++ 端负责存入 Redis
        });

    } catch(error) {
        console.log("GetVarifyCode Error:", error);
        callback(null, { 
            email: call.request.email,
            error: const_module.VarifyErr, // 发送失败
            code: ""
        });
    }
}

/**
 * 启动 gRPC 服务器
 */
function main() {
    var server = new grpc.Server();
    
    // 添加服务
    server.addService(message_proto.VarifyService.service, { 
        GetVarifyCode: GetVarifyCode 
    });

    // 绑定端口并启动
    const addr = config.server.host + ':' + config.server.port;
    server.bindAsync(addr, grpc.ServerCredentials.createInsecure(), () => {
        console.log('VerifyServer started on: ' + addr);
        server.start();
    });
}

main();