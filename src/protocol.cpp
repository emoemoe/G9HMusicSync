/*
 * 业务记录编码：1字节任务号、4字节CAN ID和原有CAN payload。
 * CAN payload多字节值为小端；显式写字节，避免结构体填充和大小端差异。
 */
#include "musicsync/app.h"
#include "musicsync/wire.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ms {
namespace {
void le16(uint8_t* p,uint16_t v) {p[0]=uint8_t(v);p[1]=uint8_t(v>>8);}
// 协议方向0=反向，1=正向；零速使用0，实际运动由状态和速度共同决定。
uint8_t direction(float speed) {return speed>0?1:0;}
}
Packet motor_packet(const Frame& f,const Settings& settings,uint8_t kind) {
    Packet p;p.channel=1;p.kind=kind;p.id=0x700;p.length=10;p.flags=7;
    p.time_us=uint64_t(std::llround(f.time*1000000));
    uint8_t status=kind==3?0:(kind>=4?kind-2:1);
    p.data[0]=uint8_t((settings.position_mode?0x10:0)|status);
    // START/RESUME必须携带有效位置，防止位置模式启动时目标误置零。
    if(kind==1 || kind==2 || kind==5) {
        p.data[1]=uint8_t(direction(f.h_speed)|(direction(vertical_speed(f,settings))<<4));
        if(kind==2 && !settings.position_mode) {
            le16(p.data.data()+2,uint16_t(int16_t(std::lround(std::max(-3000.f,std::min(3000.f,f.h_speed))))));
            le16(p.data.data()+4,uint16_t(int16_t(std::lround(vertical_speed(f,settings)))));
        }
        le16(p.data.data()+6,uint16_t(std::lround(f.h_position)));
        le16(p.data.data()+8,uint16_t(std::lround(vertical_position(f,settings))));
    }
    return p;
}
Packet light_packet(const Frame& f,const std::string& color,uint8_t kind) {
    Packet p;p.channel=2;p.kind=kind;p.id=0x703;p.length=8;p.flags=7;
    p.time_us=uint64_t(std::llround(f.time*1000000));
    p.data[0]=(kind==1 || kind==5)?0:(kind==2?1:2);
    if(kind==2) {
        auto c=rgb(f,color);std::copy(c.begin(),c.end(),p.data.begin()+1);p.data[4]=f.beat;
    }
    return p;
}
std::vector<uint8_t> wire_encode(const Packet& p) {
    uint8_t task = 0;
    if (p.channel == 1) task = MS_TASK_MOTOR;
    else if (p.channel == 2) task = MS_TASK_LIGHT;
    else if (p.channel == 3) task = MS_TASK_COMMAND;
    else throw std::runtime_error("Socket任务号无效");

    if(!((p.id==0x700 && p.length==MS_MOTOR_SIZE) || (p.id==0x703 && p.length==MS_LIGHT_SIZE) ||
         (p.id==0x701 && p.length==MS_COMMAND_SIZE))) throw std::runtime_error("Socket记录的CAN ID或数据长度不匹配");
    if ((task == MS_TASK_MOTOR && p.id != 0x700) ||
        (task == MS_TASK_LIGHT && p.id != 0x703) ||
        (task == MS_TASK_COMMAND && p.id != 0x701))
        throw std::runtime_error("Socket任务号与CAN ID不匹配");

    std::vector<uint8_t> bytes(MS_RECORD_HEADER_SIZE+p.length);
    bytes[0] = task;
    ms_write_le32(bytes.data()+MS_TASK_ID_SIZE,MS_CAN_EFF_FLAG|p.id);
    std::copy(p.data.begin(),p.data.begin()+p.length,bytes.begin()+MS_RECORD_HEADER_SIZE);
    return bytes;
}
}
