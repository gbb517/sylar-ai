#include "daemon.h"
#include "log.h"
#include "config.h"
#include <time.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static Logger::ptr g_logger = SYLAR_LOG_NAME("system");
static ConfigVar<uint32_t>::ptr g_daemon_restart_interval
        = Config::Lookup("daemom.restart_interval", (uint32_t)5, "daemon restart interval");


std::string ProcessInfo::toString() const{
    std::stringstream ss;
    ss << "[ProcessInfo parent_id=" << parent_id
       << " main_id=" << main_id
       << " parent_start_time=" << Time2Str(parent_start_time)
       << " main_start_time=" << Time2Str(main_start_time)
       << " restart_count=" << restart_count << "]";
    return ss.str();
}

static int real_start(int argc, char** argv, std::function<int(int argc, char** argv)> main_cb){
    return main_cb(argc, argv);
}

static int real_daemon(int argc, char** argv, std::function<int(int argc, char** argv)> main_cb){
    daemon(1, 0);
    ProcessInfoMgr::GetInstance()->parent_id = getpid();
    ProcessInfoMgr::GetInstance()->parent_start_time = time(0);
    while(true){
        pid_t pid = fork();
        if(pid == 0){
            // 子进程
            ProcessInfoMgr::GetInstance()->main_id = getpid();
            ProcessInfoMgr::GetInstance()->main_start_time = time(0);
            SYLAR_LOG_INFO(g_logger) << "process start pid=" << getpid();
            // 执行​​实际的业务代码
            return real_start(argc, argv, main_cb);
        }else if(pid < 0){
            SYLAR_LOG_ERROR(g_logger) << "fork fail return=" << pid
                << " errno=" << errno << " errstr=" << strerror(errno);
            return -1;
        }else{
            // 父进程
            int status = 0;
            // 阻塞等待​​指定的子进程结束
            waitpid(pid, &status, 0);
            if(status){
                // ​​异常退出​​, 重启子进程
                SYLAR_LOG_ERROR(g_logger) << "child crash pid=" << pid
                    << " status=" << status;
            }else{
                SYLAR_LOG_INFO(g_logger) << "child finished pid=" << pid;
                break;
            }
            ProcessInfoMgr::GetInstance()->restart_count += 1;
            sleep(g_daemon_restart_interval->getValue());
        }
    }
    return 0;
}

int start_daemon(int argc, char** argv
                 , std::function<int(int argc, char** argv)> main_cb
                 , bool is_daemon) {
    if(!is_daemon) {
        // 不后台运行
        return real_start(argc, argv, main_cb);
    }
    return real_daemon(argc, argv, main_cb);
}