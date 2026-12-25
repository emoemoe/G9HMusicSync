/* 网络音频协议，与CAN记录完全独立。所有整数小端；PCM固定44100Hz单声道S16LE。
 * 请求头8字节：操作码uint32、载荷字节数uint32；响应8字节：回调提交的采样位置uint64。
 * 1载入PCM，2从头开始，3暂停，4恢复，5停止复位，6查询位置。
 */
#pragma once
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <arpa/inet.h>
namespace ms_audio {
constexpr uint32_t rate = 44100;
constexpr uint32_t max_bytes = rate * 600 * 2;
inline void put(uint8_t* out, uint64_t value, unsigned count) {
    for (unsigned i=0; i<count; ++i) out[i] = uint8_t(value >> (8*i));
}
inline uint64_t get(const uint8_t* in, unsigned count) {
    uint64_t value=0;
    for (unsigned i=0; i<count; ++i) value |= uint64_t(in[i]) << (8*i);
    return value;
}
// TCP可能短读或短写；只有完整记录才能交给上层处理。
inline void transfer(int fd, void* data, size_t size, bool sending) {
    auto* bytes=static_cast<uint8_t*>(data);
    while (size) {
        ssize_t n=sending ? ::send(fd, bytes, size, MSG_NOSIGNAL) : ::recv(fd, bytes, size, 0);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) throw std::runtime_error(n==0 ? "音频TCP连接断开" : std::string("音频TCP: ")+std::strerror(errno));
        bytes+=n; size-=size_t(n);
    }
}
inline sockaddr_in address(const std::string& endpoint) {
    const auto split=endpoint.find(':');
    if (split==std::string::npos) throw std::runtime_error("音频地址格式为IPv4:端口");
    const std::string port_text=endpoint.substr(split+1);
    if (port_text.empty() || port_text.find_first_not_of("0123456789")!=std::string::npos)
        throw std::runtime_error("音频端口必须为1..65535");
    const auto port=std::stoul(port_text);
    sockaddr_in addr{};
    addr.sin_family=AF_INET;
    if (port==0 || port>65535 || ::inet_pton(AF_INET,endpoint.substr(0,split).c_str(),&addr.sin_addr)!=1)
        throw std::runtime_error("音频地址必须为IPv4:端口，端口范围1..65535");
    addr.sin_port=htons(uint16_t(port));
    return addr;
}
}
