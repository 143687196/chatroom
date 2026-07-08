/**
 * @file tcp_acceptor.cpp
 * @brief TCP监听器实现
 */

#include "transport/tcp_acceptor.h"
#include <sys/epoll.h>
#include <arpa/inet.h>
#include <spdlog/spdlog.h>

TcpAcceptor::TcpAcceptor(int port):
    port_(port),listen_fd_(-1){
}

bool TcpAcceptor::start(){
    //socket
    listen_fd_ = socket(AF_INET,SOCK_STREAM,0);
    if(listen_fd_<0){
        spdlog::error("TcpAcceptor: 创建socket失败:{}",strerror(errno));
        return false;
    }

    //端口复用
    int opt = 1;
    setsockopt(listen_fd_,SOL_SOCKET,SO_REUSEADDR,&opt,sizeof(opt));

    //bind
    sockaddr_in addr{};
    addr.sin_family     = AF_INET;
    addr.sin_port       = htons(port_);
    addr.sin_addr.s_addr= INADDR_ANY;

    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        spdlog::error("TcpAcceptor: bind 端口 {} 失败: {}", port_, strerror(errno));
        return false;
    }

    // listen
    if (listen(listen_fd_, SOMAXCONN) < 0) {
        spdlog::error("TcpAcceptor: listen 失败: {}", strerror(errno));
        return false;
    }

    spdlog::info("TcpAcceptor: 监听TCP端口{}(fd={})",port_,listen_fd_);
    return true;
}

void TcpAcceptor::on_accept(){
    sockaddr_in client_addr{};
    socklen_t addr_len = sizeof(client_addr);

    int client_fd = accept(listen_fd_,reinterpret_cast<sockaddr*>(&client_addr),&addr_len);

    if(client_fd < 0){
        if(errno != EAGAIN && errno != EWOULDBLOCK){
            spdlog::error("TcpAcceptor: accept失败:{}",strerror(errno));
        }
        return;
    }

    // 获取客户端IP（点分十进制）
    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET,&client_addr.sin_addr,ip_str,sizeof(ip_str));

    spdlog::info("TcpAcceptor: 新客户端{}:{} (fd={})",ip_str,ntohs(client_addr.sin_port),client_fd);

    //创建session
    auto session = std::make_shared<TcpSession>(client_fd);
    if(message_callback_){
        session->set_message_callback(message_callback_);
    }
    sessions_[client_fd] = session;

    // 事件循环需要把这个session->fd()注册到epoll(监听EPOLLIN)
    // 这由main.cpp中的事件循环完成——acceptor只负责创建session,
    // main中的事件循环负责把session->fd()加入epoll
}

std::vector<std::shared_ptr<TcpSession>> TcpAcceptor::sessions(){
    std::vector<std::shared_ptr<TcpSession>> result;
    for(auto&[fd,session]:sessions_){
        result.push_back(session);
    }
    return result;
}

std::shared_ptr<TcpSession> TcpAcceptor::find_by_user(int user_id){
    for(auto&[fd,session]:sessions_){
        if(session->user_id() == user_id){
            return session;
        }
    }
    return nullptr;
}

void TcpAcceptor::remove_session(int fd){
    auto it =sessions_.find(fd);
    if(it!=sessions_.end()){
        it->second->close();
        sessions_.erase(it);
        spdlog::info("TcpAcceptor: session fd={}已移除，当前{}个连接",fd,sessions_.size());
    }
}

void TcpAcceptor::set_message_callback(std::function<void(std::shared_ptr<ISession>,Message)> cb){
    message_callback_ = std::move(cb);
}