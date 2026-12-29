# G9H 板端修改清单

ADB设备：`0123459876`。应用路径：`/data/musicsync/musicsync`。

本次只把交叉编译产物推送并覆盖到 `/data/musicsync/musicsync`，然后执行 `chmod 755`。板端版本现为 `0.9.0`，文件大小 `16,641,824` 字节，SHA-256：

```text
3fb0bbae7adf0e37ba870eacbd6921f3e194c2abb1e308292cad852fe4eed685
```

板端 `--version` 已确认输出固定对端 CID `2`、数据端口 `9999`、控制端口 `10000`。本次没有修改曲库、结果、配置、内核或其他板端文件，也没有启动交互模式或创建 Socket。

当前G9H内核创建 `AF_VSOCK` 会返回 `EAFNOSUPPORT`。因此本次只验证了文件推送、权限和程序启动；没有验证 VSOCK 连接或跨核收发。
