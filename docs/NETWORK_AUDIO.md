# 可选电脑音频播放

默认`./musicsync`不输出声音。只有显式运行`./musicsync --audio`，应用才额外启用TCP 19090，把PCM交给Orin或Ubuntu电脑播放。`--analyze`不连接业务Socket，也不启用电脑音频。交互运行时，data和control两个AF_UNIX对端仍须先启动。

## USB ADB连接

同事的转发进程先监听`/tmp/musicsync-data.sock`和`/tmp/musicsync-control.sock`。板端启动：

```sh
cd /data/musicsync
./musicsync --audio
```

Orin工程目录构建电脑播放器并建立ADB转发：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
adb -s 0123459876 forward --no-rebind tcp:19090 tcp:19090
./build/musicsync-audio-player
```

板端加载默认歌曲后，输入`play`或收到`0x701`开始命令即可同步曲线和电脑声音。结束时在板端输入`quit`，再移除转发：

```sh
adb -s 0123459876 forward --remove tcp:19090
```

播放前在Orin声音设置中选择已连接的扬声器或耳机、解除静音并调节音量。程序不修改系统音量。

## 以太网连接

板端仍需运行`./musicsync --audio`，电脑播放器连接G9H IPv4地址：

```sh
./build/musicsync-audio-player G9H的IPv4:19090
```

两端必须网络互通。当前没有真实以太网播放链路的验收证据。Ubuntu虚拟机还需可用虚拟声卡，并能访问G9H网络或USB ADB设备。

## 音频数据和限制

切歌时G9H发送整曲44.1kHz、单声道、16位小端PCM，每秒88,200字节；电脑缓存完成后才允许开始。最长600秒，对应PCM约52.92MB。电脑播放器使用40毫秒设备周期和4周期缓冲。TCP音频是独立连接，不承载CAN或控制Socket记录。业务字节见[Socket交接说明](SOCKET_QUICKSTART.md)。

音频请求以uint32小端操作码和uint32小端载荷长度开头；只有载入操作带PCM载荷。每条请求后电脑返回uint64小端采样位置。操作码为1载入、2开始、3暂停、4恢复、5停止、6查询位置。

电脑回调提交位置不等于人耳听到的位置；当前没有校正声卡、PulseAudio、蓝牙或虚拟机缓冲延迟，因此不承诺物理音频与电机50毫秒同步。连接断开后需退出并重新启动板端应用和电脑播放器。
