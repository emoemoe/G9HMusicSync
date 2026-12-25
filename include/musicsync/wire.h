/* SOCK_STREAM记录：任务号1字节、CAN ID 4字节、固定长度CAN数据。
 * 任务01/02只走数据连接；任务03只走控制连接。
 * CAN ID和payload均按小端字节传输；扩展帧标志在CAN ID的bit31。
 */
#ifndef MUSICSYNC_WIRE_H
#define MUSICSYNC_WIRE_H
#include <stdint.h>
#define MS_TASK_ID_SIZE 1u
#define MS_TASK_MOTOR 0x01u
#define MS_TASK_LIGHT 0x02u
#define MS_TASK_COMMAND 0x03u
#define MS_CAN_ID_SIZE 4u
#define MS_RECORD_HEADER_SIZE (MS_TASK_ID_SIZE+MS_CAN_ID_SIZE)
#define MS_CAN_EFF_FLAG 0x80000000u
#define MS_MOTOR_CAN_ID (MS_CAN_EFF_FLAG|0x700u)
#define MS_LIGHT_CAN_ID (MS_CAN_EFF_FLAG|0x703u)
#define MS_COMMAND_CAN_ID (MS_CAN_EFF_FLAG|0x701u)
#define MS_MOTOR_SIZE 10u
#define MS_LIGHT_SIZE 8u
#define MS_COMMAND_SIZE 1u
#define MS_MOTOR_RECORD_SIZE (MS_RECORD_HEADER_SIZE+MS_MOTOR_SIZE)
#define MS_LIGHT_RECORD_SIZE (MS_RECORD_HEADER_SIZE+MS_LIGHT_SIZE)
#define MS_COMMAND_RECORD_SIZE (MS_RECORD_HEADER_SIZE+MS_COMMAND_SIZE)
static inline uint32_t ms_read_le32(const uint8_t* p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline uint16_t ms_read_le16(const uint8_t* p){return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static inline void ms_write_le32(uint8_t* p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
#endif
