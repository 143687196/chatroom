/**
 * @file main.cpp
 * @brief 聊天室终端客户端v2.0入口
 * 
 * 使用方式：./chat_client [服务器IP] [端口]
 * 默认：    ./chat_client 127.0.0.1 8888
 * 
 * 启动流程：
 *  连接服务器 -> 登录/注册界面 -> 主菜单
 */

#include "chat_client.h"
#include <iostream>

int main(int argc,char* argv[]){
    std::string ip  = "127.0.0.1";
    int port        = 8888;
    if(argc>=2)ip =argv[1];
    if(argc>=3)port=std::atoi(argv[2]);

    std::cout << "========================================" << std::endl;
    std::cout << "  聊天室终端客户端 v2.0" << std::endl;
    std::cout << "  服务器: " << ip << ":" << port << std::endl;
    std::cout << "========================================" << std::endl;

    ChatClient client(ip,port);

    if(!client.connect_to_server()){
        return EXIT_FAILURE;
    }

    // 连接成功后立即启动接收线程——登录/注册也需要收服务端响应
    client.start_receiver();

    // ---- 登录/注册 ----
    bool logged_in = false;
    while(!logged_in){
        std::cout << std::endl;
        std::cout << "1. 登录" << std::endl;
        std::cout << "2. 注册" << std::endl;
        std::cout << "0. 退出" << std::endl;
        std::cout << "> ";

        int choice;
        std::cin >> choice;

        switch (choice) {
            case 1: logged_in = client.do_login();  break;
            case 2:
                client.do_register();     // 注册成功不等于登录，
                // logged_in 保持 false   // 用户需要用新账号手动登录
                break;
            case 0:
                std::cout << "再见！" << std::endl;
                return 0;
            default:
                std::cout << "无效选项" << std::endl;
        }       
    }

    // ---- 进入主菜单 ----
    client.main_loop();

    std::cout << "客户端以退出，再见👋！" << std::endl;
    return 0;
}