#!/bin/sh
# 只读采集内核/音频/通信能力；缺少某接口时继续采集其他项目。
# 在G9H Linux上运行此脚本，只读取系统能力信息。
set +e
echo '[kernel]'
uname -a
echo '[distribution]'
cat /etc/os-release
echo '[libc]'
getconf GNU_LIBC_VERSION
echo '[memory]'
head -6 /proc/meminfo
echo '[ALSA cards/PCM]'
cat /proc/asound/cards
cat /proc/asound/pcm
echo '[devices]'
ls -l /dev/snd /dev/rpmsg* 2>/dev/null
echo '[network/CAN]'
ip -details link show
echo '[USB peripheral controllers]'
ls /sys/class/udc
echo '[remote processors]'
ls /sys/class/remoteproc
echo '[loaded modules]'
cat /proc/modules
exit 0
