/* 板端不打开声卡：将已有PCM量化发送给电脑，然后发送控制命令并查询进度。 */
#include "musicsync/network_audio.h"
#include "musicsync/audio_wire.h"
#include <algorithm>
#include <cmath>
#include <unistd.h>
#include <iostream>
namespace ms {
RemoteAudio::RemoteAudio(const std::string& endpoint) {
    const auto addr=ms_audio::address(endpoint);
    int listener=::socket(AF_INET,SOCK_STREAM,0);
    if(listener<0) throw std::runtime_error("无法创建音频TCP socket");
    int reuse=1; ::setsockopt(listener,SOL_SOCKET,SO_REUSEADDR,&reuse,sizeof(reuse));
    if(::bind(listener,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr))<0 || ::listen(listener,1)<0) {
        const std::string error=std::strerror(errno);
        ::close(listener);
        throw std::runtime_error("无法监听音频端口: "+error);
    }
    std::cout<<"等待电脑音频连接 "<<endpoint<<"；默认模式不打开此端口。\n"<<std::flush;
    fd_=::accept(listener,nullptr,nullptr);
    ::close(listener);
    if(fd_<0) throw std::runtime_error("音频accept失败");
    // 连接建立后的传输超时；未连接时等待电脑播放器启动。
    timeval timeout{10,0};
    ::setsockopt(fd_,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout));
    ::setsockopt(fd_,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
}
RemoteAudio::~RemoteAudio() { if(fd_>=0) ::close(fd_); }
void RemoteAudio::load(const std::vector<float>& pcm) {
    if(pcm.empty() || pcm.size()>ms_audio::max_bytes/2) throw std::runtime_error("音频长度必须为0..600秒内的非空PCM");
    uint8_t header[8];
    ms_audio::put(header,1,4); ms_audio::put(header+4,pcm.size()*2,4);
    ms_audio::transfer(fd_,header,8,true);
    // 分块量化，不再申请整曲PCM副本。
    uint8_t block[8192];
    for(size_t offset=0;offset<pcm.size();) {
        const size_t count=std::min(size_t(4096),pcm.size()-offset);
        for(size_t i=0;i<count;++i) {
            const auto value=int16_t(std::lround(std::max(-1.f,std::min(1.f,pcm[offset+i]))*32767.f));
            ms_audio::put(block+2*i,uint16_t(value),2);
        }
        ms_audio::transfer(fd_,block,count*2,true); offset+=count;
    }
    uint8_t response[8]; ms_audio::transfer(fd_,response,8,false);
}
uint64_t RemoteAudio::command(uint32_t operation) {
    uint8_t header[8]{};
    ms_audio::put(header,operation,4);
    ms_audio::transfer(fd_,header,8,true);
    uint8_t response[8]; ms_audio::transfer(fd_,response,8,false);
    return ms_audio::get(response,8);
}
}
