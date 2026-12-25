# 项目协作约束

- 修改应用代码或命令入口后，更新受影响的README、COMMANDS、IMPLEMENTATION、COVERAGE、PROJECT_LAYOUT、CODE_GUIDE、DEPENDENCIES、SOCKET_QUICKSTART和VERIFICATION；涉及板端状态时同步更新BOARD_STATUS和BOARD_CHANGES。
- 任何G9H板端写入、覆盖、删除、权限变更、临时Socket或进程都要事先说明范围，完成后如实记入`docs/BOARD_CHANGES.md`并告知用户。只读检查不算板端修改。
- 业务通信固定使用两条`AF_UNIX/SOCK_STREAM`连接。MusicSync是客户端：连接`/tmp/musicsync-data.sock`只发送任务`0x01`电机和`0x02`灯光记录；连接`/tmp/musicsync-control.sock`只接收任务`0x03`控制命令。对端负责创建并监听两个路径。
- AF_UNIX只负责同一Linux内核内的进程通信，不发送物理CAN，也不自动跨核。跨核转发和R核CAN FD扩展帧/BRS发送由同事实现。
- 电脑音频是可选功能，只有显式`--audio`才开启；`--analyze`不启用音频。ADB转发测试不等于真实以太网测试。
- 保留本机原始音乐文件。Whiplash扩展名为mp3，实际内容为FLAC；提交到外部仓库或交接包时不打包音乐文件。
- 文档只描述当前双Socket协议和当前状态，不保留已废弃Socket格式记录。
