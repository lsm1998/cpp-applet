add_executable(ftp_client ftp_client.cpp socket.cpp)
add_executable(ftp_server ftp_server.cpp socket.cpp common.cpp hook.cpp handler.cpp session.cpp)