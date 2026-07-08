/**
 * @file ws_acceptor.cpp
 * @brief WebSocket监听器实现
 */

#include "transport/ws_acceptor.h"
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <openssl/sha.h>
#include <openssl/evp.h>
#include <sstream>
#include <spdlog/spdlog.h>

// RFC6455规定的WebSocket GUID
static const char* WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

WsAcceptor::WsAcceptor(int port):
    port_(port),listen_fd_(-1){
}

bool WsAcceptor::start(){
    listen_fd_ = socket(AF_INET,SOCK_STREAM,0);
    if(listen_fd_ < 0){
        spdlog::error("WsAcceptor: 创建socket失败");
        return false;
    }

    int opt = 1;
    setsockopt(listen_fd_,SOL_SOCKET,SO_REUSEADDR,&opt,sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family     = AF_INET;
    addr.sin_port       = htons(port_);
    addr.sin_addr.s_addr= INADDR_ANY;

    if(bind(listen_fd_,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0){
        spdlog::error("WsAcceptor:bind{}失败",port_);
        return false;
    }

    if(listen(listen_fd_,SOMAXCONN) < 0){
        spdlog::error("WsAcceptor: listen失败");
        return false;
    }

    spdlog::info("WsAcceptor: 监听WebSocket端口{}(fd={})",port_,listen_fd_);
    return true;
}

void WsAcceptor::on_accept(){
    sockaddr_in client_addr{};
    socklen_t addr_len = sizeof(client_addr);

    int client_fd = accept(listen_fd_,reinterpret_cast<sockaddr*>(&client_addr),&addr_len);

    if(client_fd < 0){
        if(errno!=EAGAIN && errno!=EWOULDBLOCK){
            spdlog::error("WsAcceptor: accept失败");
        }
        return;
    }

    char ip_str[INET_ADDRSTRLEN];
    inet_ntop(AF_INET,&client_addr.sin_addr,ip_str,sizeof(ip_str));
    spdlog::info("WsAcceptor: 新WebSocket连接{}:{}(fd={})",ip_str,ntohs(client_addr.sin_port),client_fd);

    // ---- HTTP Upgrade握手 ----
    if(!handshake(client_fd)){
        spdlog::warn("WsAccept:WebSocket握手失败fd={}",client_fd);
        ::close(client_fd);
        return;
    }

    // ---- 握手成功，创建session ----
    auto session = std::make_shared<WsSession>(client_fd);
    if(message_callback_){
        session -> set_message_callback(message_callback_);
    }
    sessions_[client_fd] = session;

    spdlog::info("WsAcceptor:Websocket握手成功 fd={}",client_fd);
}


// ====================WebSocket握手========================

bool WsAcceptor::handshake(int clien_fd){
    // ---- 第1步：读取HTTP请求头 ----
    char buf[4096];
    int n = recv(clien_fd,buf,sizeof(buf)-1,0);
    if(n<=0)return false;
    buf[n]='\0';
    std::string request(buf,n);

    // ---- 第2步：提取Sec-WebSocket-Key ----
    std::string key;
    const char* key_header = "Sec-WebSocket-Key: ";
    auto pos = request.find(key_header);
    if(pos==std::string::npos)return false;

    pos+=strlen(key_header);
    auto end = request.find("\r\n",pos);
    if(end==std::string::npos)return false;

    key = request.substr(pos,end-pos);
    // 去掉key值首尾可能存在的空格
    while(!key.empty() && key.back()==' ')key.pop_back();

    spdlog::debug("WsAcceptor: Sec-WebSocket-key = \"{}\"",key);

    // ---- 第3步：计算Accept key ----
    // accept_key = base64( SHA1( key+GUID ) )
    std::string combined = key + WS_GUID;

    // SHA1
    unsigned char sha1_result[SHA_DIGEST_LENGTH];   //SHA_DIGEST_LENGTH=20
    SHA1(reinterpret_cast<const unsigned char*>(combined.data()),combined.length(),sha1_result);

    // Base64编码
    // 用OpenSSL 的EVP_EncodeBlock（简单可靠）
    char b64_buf[64]={0};
    int b64_len = EVP_EncodeBlock(reinterpret_cast<unsigned char*>(b64_buf), sha1_result, SHA_DIGEST_LENGTH);

    std::string accept_key(b64_buf,b64_len);
    // 去掉末尾的换行符（EVP_EncodeBlock会在末尾加\n）
    while(!accept_key.empty() && (accept_key.back()=='\n' || accept_key.back() == '\r')){
        accept_key.pop_back();
    }

    // ---- 第4步：回复HTTP 101 ----
    std::ostringstream response;
    response << "HTTP/1.1 101 Switching Protocols\r\n"
             << "Upgrade: websocket\r\n"
             << "Connection: Upgrade\r\n"
             << "Sec-WebSocket-Accept: " << accept_key <<"\r\n"
             <<"\r\n";  //空行标志HTTP头结束

    std::string resp_str = response.str();
    int sent = ::send(clien_fd,resp_str.data(),resp_str.length(),0);

    return sent > 0;
}





// ---- Session管理（和TcpAcceptor相同模式） ----

std::vector<std::shared_ptr<WsSession>> WsAcceptor::sessions(){
    std::vector<std::shared_ptr<WsSession>> result;
    for(auto&[fd,s]:sessions_){
        result.push_back(s);
    }
    return result;
}

std::shared_ptr<WsSession> WsAcceptor::find_by_user(int user_id){
    for(auto&[fd,s]:sessions_){
        if(s->user_id() == user_id)return s;
    }
    return nullptr;
}

void WsAcceptor::remove_session(int fd){
    auto it = sessions_.find(fd);
    if(it!=sessions_.end()){
        it->second->close();
        sessions_.erase(it);
    }
}

void WsAcceptor::set_message_callback(std::function<void(std::shared_ptr<ISession>,Message)> cb){
    message_callback_ = std::move(cb);
}