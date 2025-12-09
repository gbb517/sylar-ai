let errors = {
    Success : 0,
    JsonError : 1001,
    RedisErr : 1002,
    VarifyErr : 1003,
    UserExist : 1004,
    PasswdErr : 1005,
    EmailNotMatch : 1006,
    PasswdUpdErr : 1007,
    PasswdInvalid : 1008,
    TokenInvalid : 1009,
    UidInvalid : 1010,
    RPCFailed: 1011 // 新增RPC失败
}

module.exports = errors;