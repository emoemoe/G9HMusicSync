# 项目协作约束

- 修改应用代码或命令入口后，更新受影响的README、COMMANDS、IMPLEMENTATION、COVERAGE、PROJECT_LAYOUT、CODE_GUIDE、DEPENDENCIES、SOCKET_QUICKSTART和VERIFICATION；涉及板端状态时同步更新BOARD_STATUS和BOARD_CHANGES。
- 任何G9H板端写入、覆盖、删除、权限变更、临时Socket或进程都要事先说明范围，完成后如实记入`docs/BOARD_CHANGES.md`并告知用户。只读检查不算板端修改。
- 业务通信固定使用两条`AF_VSOCK/SOCK_STREAM`连接。MusicSync是客户端，目标CID固定为`2`，定义在`include/musicsync/app.h`的`kVsockPeerCid`；没有运行时CID参数。数据端口`9999`只发送任务`0x01`电机和`0x02`灯光记录；控制端口`10000`只接收任务`0x03`控制命令。对端负责监听两个端口。
- VSOCK仅提供应用间字节流，不代表物理CAN已发送，也不自动完成A核到R核转发。`0x700`、`0x703`、`0x701`三类报文全部按CAN FD扩展帧且BRS开启约定；跨核转发和R核CAN FD收发由同事实现。当前已检查的G9H和Orin内核都不支持创建`AF_VSOCK` socket，提交和文档不得把编译通过说成链路验收通过。
- 电脑音频是可选功能，只有显式`--audio`才开启；`--analyze`不启用音频。ADB转发测试不等于真实以太网测试。
- 保留本机原始音乐文件。Whiplash扩展名为mp3，实际内容为FLAC；提交到外部仓库或交接包时不打包音乐文件。
- 文档只描述当前双VSOCK协议和当前状态，不保留已废弃Socket格式记录。
