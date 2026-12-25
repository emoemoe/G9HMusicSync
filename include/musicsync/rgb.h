#pragma once
#include "musicsync/app.h"
namespace ms {
// H为角度，S/V和RGB均为0..100；输出按Python int()截断。
std::array<uint8_t,3> hsb_to_rgb_duty(double h,double s,double v);
// 按用户RGB规范一次预计算四模式；不修改音频特征、电机或节拍。
void generate_rgb(std::vector<Frame>& frames,const std::string& character);
}
