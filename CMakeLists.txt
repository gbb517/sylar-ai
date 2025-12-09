cmake_minimum_required(VERSION 3.0)
project(sylar-from-scratch)

include (cmake/utils.cmake)

set(CMAKE_VERBOSE_MAKEFILE ON)

# 指定编译选项
set(CMAKE_CXX_FLAGS "$ENV{CXXFLAGS} -std=c++20 -O0 -ggdb -Wall -Werror")

# -rdynamic: 将所有符号都加入到符号表中，便于使用dlopen或者backtrace追踪到符号
# -fPIC: 生成位置无关的代码，便于动态链接
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -rdynamic -fPIC")

# -Wno-unused-function: 不要警告未使用函数
# -Wno-builtin-macro-redefined: 不要警告内置宏重定义，用于重定义内置的__FILE__宏
# -Wno-deprecated: 不要警告过时的特性
# -Wno-deprecated-declarations: 不要警告使用带deprecated属性的变量，类型，函数
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-unused-function -Wno-builtin-macro-redefined -Wno-deprecated -Wno-deprecated-declarations")

include_directories(.)

option(BUILD_TEST "ON for complile test" ON)

find_package(Boost REQUIRED) 
if(Boost_FOUND)
    include_directories(${Boost_INCLUDE_DIRS})
endif()

# find_package(Protobuf REQUIRED)
# find_package(gRPC REQUIRED)
# if(NOT _GRPC_CPP_PLUGIN_EXECUTABLE)
#     find_program(_GRPC_CPP_PLUGIN_EXECUTABLE grpc_cpp_plugin)
# endif()

# set(PROTO_FILE "${CMAKE_CURRENT_SOURCE_DIR}/sylar/verify/message.proto")
# get_filename_component(PROTO_DIR ${PROTO_FILE} DIRECTORY)

# set(PROTO_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/sylar/verify")

# set(PROTO_srcs "${PROTO_OUT_DIR}/message.pb.cc")
# set(PROTO_hdrs "${PROTO_OUT_DIR}/message.pb.h")
# set(GRPC_srcs "${PROTO_OUT_DIR}/message.grpc.pb.cc")
# set(GRPC_hdrs "${PROTO_OUT_DIR}/message.grpc.pb.h")

# # 添加生成命令
# add_custom_command(
#     OUTPUT "${PROTO_srcs}" "${PROTO_hdrs}" "${GRPC_srcs}" "${GRPC_hdrs}"
#     COMMAND ${Protobuf_PROTOC_EXECUTABLE}
#     ARGS --grpc_out "${PROTO_OUT_DIR}"
#          --cpp_out "${PROTO_OUT_DIR}"
#          -I "${PROTO_DIR}"  # -I 指定 import 路径，通常是 proto 文件所在目录
#          --plugin=protoc-gen-grpc=${_GRPC_CPP_PLUGIN_EXECUTABLE}
#          "${PROTO_FILE}"
#     DEPENDS "${PROTO_FILE}"
#     COMMENT "Running C++ protocol buffer compiler on ${PROTO_FILE}"
# )
# include_directories(${PROTO_OUT_DIR})

# find_package(MySQL REQUIRED)
# if(MYSQL_FOUND)
#     include_directories(${MYSQL_INCLUDE_DIR})
# endif()

include_directories(/usr/include/mysql)

set(LIB_SRC
    sylar/log.cpp
    sylar/util.cpp
    sylar/mutex.cpp
    sylar/env.cpp
    sylar/config.cpp
    sylar/thread.cpp
    sylar/fiber.cpp
    sylar/scheduler.cpp
    sylar/iomanager.cpp
    sylar/timer.cpp
    sylar/fd_manager.cpp
    sylar/hook.cpp
    sylar/address.cpp 
    sylar/socket.cpp 
    sylar/bytearray.cpp 
    sylar/tcp_server.cpp
    sylar/http/http-parser/http_parser.c
    sylar/http/http.cpp
    sylar/http/http_parser.cpp
    sylar/stream.cpp 
    sylar/streams/socket_stream.cpp
    sylar/http/http_session.cpp 
    sylar/http/servlet.cpp
    sylar/http/http_server.cpp 
    sylar/uri.cpp 
    sylar/http/http_connection.cpp 
    sylar/daemon.cpp 
    sylar/chatServer.cpp
    sylar/db/mysql.cpp
    sylar/db/redis.cpp
    sylar/db/fox_thread.cpp
    sylar/mq/MQManager.cpp
    sylar/mq/MQConsumer.cpp
    sylar/util/json_util.cpp
    sylar/util/hash_util.cpp
    sylar/email/email.cpp
    sylar/email/smtp.cpp
    # sylar/verify/verifyGrpcClient.cpp
    # ${PROTO_srcs}
    # ${GRPC_srcs}
    # aiutil
    sylar/aiutil/aiConfig.cpp
    sylar/aiutil/aiFactory.cpp
    sylar/aiutil/aiHelper.cpp
    sylar/aiutil/aiSessionIdGenerator.cpp
    sylar/aiutil/aiSpeechProcessor.cpp
    sylar/aiutil/aiStrategy.cpp
    sylar/aiutil/aiToolRegistry.cpp
    sylar/aiutil/aiEmail.cpp
    # chatServlets
    sylar/chatServlets/aiMenuServlet.cpp
    sylar/chatServlets/chatCreateAndSendServlet.cpp
    sylar/chatServlets/chatEntryServlet.cpp
    sylar/chatServlets/chatHistoryServlet.cpp
    sylar/chatServlets/chatLoginServlet.cpp
    sylar/chatServlets/chatLogoutServlet.cpp
    sylar/chatServlets/chatRegisterServlet.cpp
    sylar/chatServlets/chatVerifyCodeServlet.cpp
    sylar/chatServlets/chatSendServlet.cpp
    sylar/chatServlets/chatServlet.cpp
    sylar/chatServlets/chatSessionsServlet.cpp
    sylar/chatServlets/chatSpeechServlet.cpp
    sylar/chatServlets/chatRecognitionServlet.cpp
    sylar/chatServlets/chatDeleteSessionServlet.cpp
    )

add_library(sylar SHARED ${LIB_SRC})
force_redefine_file_macro_for_sources(sylar)

set(LIBS
    sylar
    yaml-cpp
    mysqlclient
    rabbitmq
    SimpleAmqpClient
    jsoncpp
    ssl
    crypto
    pthread
    hiredis_vip
    event
)

if(BUILD_TEST)
    sylar_add_executable(test_log "tests/test_log.cpp" sylar "${LIBS}")
    sylar_add_executable(test_util "tests/test_util.cpp" sylar "${LIBS}")
    sylar_add_executable(test_env "tests/test_env.cc" sylar "${LIBS}")
    sylar_add_executable(test_config "tests/test_config.cc" sylar "${LIBS}")
    sylar_add_executable(test_thread "tests/test_thread.cc" sylar "${LIBS}")
    sylar_add_executable(test_fiber "tests/test_fiber.cc" sylar "${LIBS}")
    sylar_add_executable(test_fiber2 "tests/test_fiber2.cc" sylar "${LIBS}")
    sylar_add_executable(test_scheduler "tests/test_scheduler.cc" sylar "${LIBS}")
    sylar_add_executable(test_iomanager "tests/test_iomanager.cc" sylar "${LIBS}")
    sylar_add_executable(test_timer "tests/test_timer.cc" sylar "${LIBS}")
    sylar_add_executable(test_hook "tests/test_hook.cc" sylar "${LIBS}")
    sylar_add_executable(test_address "tests/test_address.cc" sylar "${LIBS}")
    sylar_add_executable(test_socket_tcp_server "tests/test_socket_tcp_server.cc" sylar "${LIBS}")
    sylar_add_executable(test_socket_tcp_client "tests/test_socket_tcp_client.cc" sylar "${LIBS}")
    sylar_add_executable(test_bytearray "tests/test_bytearray.cc" sylar "${LIBS}")
    sylar_add_executable(test_tcp_server "tests/test_tcp_server.cc" sylar "${LIBS}")
    sylar_add_executable(test_http "tests/test_http.cc" sylar "${LIBS}")
    sylar_add_executable(test_http_parser "tests/test_http_parser.cc" sylar "${LIBS}")
    sylar_add_executable(test_http_server "tests/test_http_server.cc" sylar "${LIBS}")
    sylar_add_executable(test_uri "tests/test_uri.cc" sylar "${LIBS}")
    sylar_add_executable(test_http_connection "tests/test_http_connection.cc" sylar "${LIBS}")
    sylar_add_executable(test_daemon "tests/test_daemon.cc" sylar "${LIBS}")
    sylar_add_executable(ab_http_server "sample/ab_http_server.cc" sylar "${LIBS}")
    sylar_add_executable(test_mysql "tests/test_mysql.cc" sylar "${LIBS}")
    sylar_add_executable(test_email "tests/test_email.cc" sylar "${LIBS}")
    sylar_add_executable(aichat "sylar/main.cpp" sylar "${LIBS}")
    sylar_add_executable(test_redis "sylar/verify/testredis.cpp" sylar "${LIBS}")
endif()

set(EXECUTABLE_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/bin)
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/lib)