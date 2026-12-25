/* 电脑端真实音频播放器：缓存G9H发来的PCM，使用系统声卡输出。
 * 不包含CAN或跨核逻辑。网络线程管理设备启停，音频回调只复制PCM。
 */
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#define MA_NO_NULL
#include "miniaudio.h"
#include "musicsync/audio_wire.h"
#include <algorithm>
#include <atomic>
#include <iostream>
#include <vector>
#include <unistd.h>

struct Playback {
    // 只有设备停止后才替换PCM和复位位置；回调与网络线程共享原子游标。
    std::vector<int16_t> pcm;
    std::atomic<uint64_t> position{0};
    ma_device device{};
    bool initialized=false;
    ~Playback() { if(initialized) ma_device_uninit(&device); }
};
void render(ma_device* device, void* output, const void*, ma_uint32 count) {
    auto& player=*static_cast<Playback*>(device->pUserData);
    auto* out=static_cast<int16_t*>(output);
    std::fill(out,out+count,int16_t(0));
    const auto start=player.position.load();
    const size_t used=std::min(size_t(count),player.pcm.size()-size_t(start));
    if(used) std::copy_n(player.pcm.data()+start,used,out);
    player.position.store(start+used);
}
int main(int argc,char** argv) {
    int client=-1;
    try {
        if(argc==2 && std::string(argv[1])=="--help") {
            std::cout<<"musicsync-audio-player [G9H的IPv4:端口]\n默认127.0.0.1:19090，播放到电脑默认输出设备。\n";
            return 0;
        }
        if(argc>2) throw std::runtime_error("只接受一个G9H的IPv4:端口参数");
        const std::string endpoint=argc==2 ? argv[1] : "127.0.0.1:19090";
        const auto addr=ms_audio::address(endpoint);
        Playback player;
        auto config=ma_device_config_init(ma_device_type_playback);
        config.playback.format=ma_format_s16;
        config.playback.channels=1;
        config.sampleRate=ms_audio::rate;
        // 蓝牙耳机经PulseAudio转发时，10毫秒周期容易因调度抖动而欠载；
        // 40毫秒周期并保留4个缓冲周期，给电脑和蓝牙输出留出更大余量。
        config.periodSizeInMilliseconds=40;
        config.periods=4;
        config.dataCallback=render;
        config.pUserData=&player;
        config.pulse.pStreamNamePlayback="MusicSync network audio";
        if(ma_device_init(nullptr,&config,&player.device)!=MA_SUCCESS)
            throw std::runtime_error("无法打开电脑音频设备");
        player.initialized=true;
        client=::socket(AF_INET,SOCK_STREAM,0);
        if(client<0 || ::connect(client,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr))<0)
            throw std::runtime_error(std::string("连接G9H音频端口失败: ")+std::strerror(errno));
        std::cout<<"音频连接="<<endpoint<<" backend="<<ma_get_backend_name(player.device.pContext->backend)
                 <<" device="<<player.device.playback.name<<" format=S16LE/44100/mono\n"<<std::flush;
        for(;;) {
            uint8_t header[8];
            // 正常关闭连接即结束本次接收，析构会关闭声卡。
            const ssize_t first=::recv(client,header,1,MSG_PEEK);
            if(first==0) break;
            if(first<0 && errno==EINTR) continue;
            ms_audio::transfer(client,header,8,false);
            const uint32_t op=uint32_t(ms_audio::get(header,4));
            const uint32_t length=uint32_t(ms_audio::get(header+4,4));
            if(op<1 || op>6 || (op!=1 && length!=0)) throw std::runtime_error("无效音频请求头");
            if(op==1) {
                if(length==0 || length>ms_audio::max_bytes || length%2) throw std::runtime_error("无效PCM长度");
                ma_device_stop(&player.device);
                player.pcm.resize(length/2);
                // 逐字节重建S16，网络字节序不依赖电脑架构。
                uint8_t block[8192];
                for(size_t offset=0;offset<player.pcm.size();) {
                    const size_t n=std::min(size_t(4096),player.pcm.size()-offset);
                    ms_audio::transfer(client,block,n*2,false);
                    for(size_t i=0;i<n;++i) player.pcm[offset+i]=int16_t(ms_audio::get(block+2*i,2));
                    offset+=n;
                }
                player.position=0;
            } else if(op==2 || op==4) {
                if(player.pcm.empty()) throw std::runtime_error("尚未载入PCM");
                if(op==2) { ma_device_stop(&player.device); player.position=0; }
                if(ma_device_start(&player.device)!=MA_SUCCESS) throw std::runtime_error("声卡启动失败");
            } else if(op==3 || op==5) {
                if(ma_device_stop(&player.device)!=MA_SUCCESS) throw std::runtime_error("声卡停止失败");
                if(op==5) player.position=0;
            }
            uint8_t response[8];
            ms_audio::put(response,player.position.load(),8);
            ms_audio::transfer(client,response,8,true);
            if(op!=6) std::cout<<"音频操作="<<op<<" samples="<<player.pcm.size()
                               <<" submitted="<<player.position.load()<<'\n'<<std::flush;
        }
        ::close(client);
        std::cout<<"音频连接正常结束\n";
        return 0;
    } catch(const std::exception& error) {
        if(client>=0) ::close(client);
        std::cerr<<"错误: "<<error.what()<<'\n';
        return 1;
    }
}
