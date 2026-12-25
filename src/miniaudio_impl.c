/*
 * miniaudio唯一实现翻译单元。其他文件只包含声明，避免多重定义。
 * 只保留音频文件解码功能，不编译声卡、ALSA或播放设备后端。
 */
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
