# MusicSync Gateway Python 工程技术规范文档

> **用途**: 本文档用于C++重构，包含所有功能细节、CAN协议、算法参数
> **原始代码位置**: `MusicSync/Gateway/`
> **版本**: Python 3.x + zlgcan库

---

## 1. 项目概述

### 1.1 功能说明
MusicSync Gateway是一个**音乐驱动的电机控制系统**，通过音频分析生成：
- 双电机（水平+坐盆）运动控制指令，通过CAN FD发送
- RGB灯光同步效果
- 实时音频可视化界面

### 1.2 核心模块
```
main.py          # 主程序入口、设备管理、播放控制
audio_parser.py  # 音频分析、电机控制指令生成、灯光数据生成
audio_player.py  # 音频播放（pygame）
can_sender.py    # CAN FD发送器（电机+灯光）
can_receiver.py  # CAN FD接收器（命令解析）
visualizer.py    # PyQt5实时可视化界面
zlgcan.py        # ZLG CAN设备Python绑定
```

### 1.3 依赖库
```txt
numpy==1.26.4       # 数值计算
librosa==0.11.0     # 音频特征提取
scipy==1.13.1       # 信号处理
matplotlib==3.10.6  # 离线可视化
pygame==2.6.1       # 音频播放
pyqtgraph==0.14.0   # 实时图形绘制
PyQt5==5.15.11      # GUI框架
zlgcan==0.2.7       # ZLG CAN设备驱动
```

---

## 2. 硬件配置

### 2.1 CAN设备
- **设备型号**: ZCAN_USBCANFD_200U (设备类型号 41)
- **CAN端口**: 0
- **仲裁域波特率**: 500 kbps
- **数据域波特率**: 2 Mbps
- **CAN FD模式**: 启用 (BRS位设置)

### 2.2 电机参数
| 参数 | 值 | 单位 | 说明 |
|------|---|------|------|
| SPEED_MAX | 3000 | RPM | 水平电机最大转速 |
| SPEED_MAX_VER | 3000 | RPM | 坐盆电机最大转速 |
| PPR | 24 | - | 每转霍尔脉冲数 |
| K_RPM_TO_COUNTS | 0.4 | - | RPM→counts/s (PPR/60) |

### 2.3 位置限制
| 电机 | 初始位置 | 最小位置 | 最大位置 | 单位 |
|------|---------|---------|---------|------|
| 水平 | 2000 | 500 | 3500 | counts |
| 坐盆 | 1500 | 200 | 2200 | counts |

---

## 3. CAN通信协议

### 3.1 CAN ID分配
| CAN ID | 用途 | 帧长度 | 方向 |
|--------|-----|--------|------|
| 0x700 | 电机控制帧 | 10字节 | 发送 |
| 0x701 | 命令接收 | 1字节 | 接收 |
| 0x703 | 灯光控制帧 | 8字节 | 发送 |

以上三个 CAN ID 的帧格式均为 CAN FD 扩展帧，发送端启用 BRS；`0x701`是接收方向的控制帧。

### 3.2 电机帧格式 (0x700, 10字节)

**字节布局**：
```
Byte 0: [高4位: 控制模式] [低4位: 模式状态]
Byte 1: [高4位: 坐盆方向] [低4位: 水平方向]
Byte 2-3: 水平电机数据 (小端)
Byte 4-5: 坐盆电机数据 (小端)
Byte 6-7: 水平电机目标霍尔行程 (小端)
Byte 8-9: 坐盆电机目标霍尔行程 (小端)
```

**模式状态定义** (Byte 0 低4位)：
```c
#define MODE_STOP     0   // 停止
#define MODE_PLAYING  1   // 运行中
#define MODE_PAUSED   2   // 暂停
#define MODE_RESUME   3   // 继续
#define MODE_SWITCH   4   // 切换音乐
```

**控制模式定义** (Byte 0 高4位)：
```c
#define CONTROL_MODE_SPEED   0   // 速度控制模式
#define CONTROL_MODE_POSITION 1   // 行程控制模式
```

**方向定义** (Byte 1)：
- 水平方向: 0=反向, 1=正向
- 坐盆方向: 0=反向, 1=正向

**速度模式数据** (control_mode=0)：
- Byte 2-3: 水平电机转速 (RPM, 小端, 有符号)
- Byte 4-5: 坐盆电机转速 (RPM, 小端, 有符号)

**行程模式数据** (control_mode=1)：
- Byte 2-5: 保留 (设为0)
- Byte 6-7: 水平电机目标霍尔位置 (counts)
- Byte 8-9: 坐盆电机目标霍尔位置 (counts)

### 3.3 灯光帧格式 (0x703, 8字节)

**字节布局**：
```
Byte 0: 标志 (0=开始, 1=运行中, 2=结束)
Byte 1: R 占空比 (0-100)
Byte 2: G 占空比 (0-100)
Byte 3: B 占空比 (0-100)
Byte 4: is_beat (0/1) 节拍标记
Byte 5-7: 保留
```

### 3.4 命令帧 (0x701, 接收)

**字节布局**：
```
Byte 0: 命令码
```

**命令码定义**：
```c
#define CMD_END    0   // 结束/停止播放
#define CMD_KEEP   1   // 保持当前（恢复/重播）
#define CMD_PREV   2   // 上一首
#define CMD_NEXT   3   // 下一首
#define CMD_PAUSE  4   // 暂停播放
```

### 3.5 CAN FD帧创建

```python
def _create_fd_frame(can_id, data_bytes):
    msg = ZCAN_TransmitFD_Data()
    msg.transmit_type = 0
    msg.frame.can_id = can_id | 0x80000000  # 设置ID标志
    msg.frame.len = len(data_bytes)
    msg.frame.flags |= 0x1  # BRS (Bit Rate Switch) 启用高速数据域
    for j in range(len(data_bytes)):
        msg.frame.data[j] = data_bytes[j]
    return msg
```

---## 4. 音频处理流程

### 4.1 完整处理链路

```
音频文件 → 加载(resample=44.1kHz) → 音乐类型识别
    → RMS包络计算 → 节拍检测 → 频谱分带
    → 电机控制指令生成 → RGB灯光数据生成
    → CAN FD发送
```

### 4.2 音频加载参数
```python
sr = 44100              # 统一采样率
mono = True             # 单声道
dt = 0.01               # 时间步长 10ms
frame_len = sr * dt = 441  # 每帧采样点数
n_points = ceil(duration / dt)  # 总帧数
```

### 4.3 音乐类型识别

**算法** (位于 `detect_music_type()`)：

**提取特征**：
- `tempo`: BPM (librosa beat_track)
- `spectral_centroid`: 频谱质心 (Hz)
- `zcr`: 零交叉率 (粗糙度)
- `rms_dynamic`: RMS动态波动 (std/mean)

**分类阈值**：
```python
TEMPO_FAST_THRESHOLD = 110.0       # 快/慢节奏分界
BRIGHTNESS_HIGH_THRESHOLD = 2800.0 # 高亮度
BRIGHTNESS_LOW_THRESHOLD = 1800.0  # 低亮度
ROUGHNESS_THRESHOLD = 0.12         # 高粗糙度
DYNAMIC_HIGH_THRESHOLD = 0.65      # 高动态波动
```

**分类规则**：
```python
if tempo >= 110:  # 快节奏
    if zcr >= 0.12 or centroid >= 2800 or rms_dynamic > 0.65:
        type = '激烈'  # intense
    else:
        type = '活泼'  # lively
else:  # 慢节奏
    if centroid < 1800 and zcr < 0.08:
        type = '柔和'  # gentle
    else:
        type = '舒缓'  # soothing
```

### 4.4 音乐类型参数

| 类型 | speed_hor | speed_ver | response_speed | threshold_percent |
|------|-----------|-----------|----------------|-------------------|
| 活泼 | 0.9 | 0.9 | 0.9 | 70 |
| 舒缓 | 0.6 | 0.6 | 0.7 | 60 |
| 激烈 | 1.0 | 1.0 | 1.0 | 70 |
| 柔和 | 0.6 | 0.6 | 0.7 | 60 |

### 4.5 RMS包络计算

```python
# 1. 分帧计算RMS
frames = y.reshape(n_points, frame_len)
rms = sqrt(mean(frames^2, axis=1))

# 2. 归一化到 [0, 1]
rms_norm = (rms - min) / (max - min)

# 3. 增强对比度 (指数调整)
rms_enhanced = rms_norm ^ (1.5 / response_speed)

# 4. 噪声门限
rms_enhanced[rms_enhanced < 0.03] = 0

# 5. 再次归一化
rms_enhanced = (rms_enhanced - min) / (max - min)
```

### 4.6 节拍检测

```python
# 使用librosa检测节拍
tempo, beat_frames = librosa.beat_track(y=y, sr=sr, hop_length=512)
beat_times = frames_to_time(beat_frames, sr=sr, hop_length=512)

# 计算节拍能量
onset_env = librosa.onset.onset_strength(y=y, sr=sr, hop_length=512)
onset_at_beats = onset_env[beat_frames]
onset_norm = (onset_at_beats - min) / (max - min)
beat_energy = 0.15 + (onset_norm ^ 1.2) * 0.85  # 映射到 [0.15, 1.0]
```

### 4.7 频谱分带计算

```python
# 1. STFT
S = abs(STFT(y, n_fft=2048, hop_length=512))
freqs = fft_frequencies(sr=sr, n_fft=2048)

# 2. 对数分频 (32个频段)
# 频率范围: 20Hz ~ 8kHz (不是Nyquist频率)
log_freqs = logspace(log10(20), log10(8000), 33)

# 3. 计算每个频段的平均能量
for i in range(32):
    mask = (freqs >= log_freqs[i]) & (freqs < log_freqs[i+1])
    spectrum[i] = mean(S[mask, :], axis=0)

# 4. 重采样到 100Hz (dt=0.01)
spectrum_10ms = resample(spectrum, orig_sr=sr/512, target_sr=100)

# 5. 归一化每个频段
for i in range(32):
    spectrum_10ms[i] /= max(spectrum_10ms[i])
```

---## 5. 电机控制算法

### 5.1 控制模式

**速度模式** (control_mode=0)：
- 直接发送RPM值
- 方向由速度正负决定

**行程模式** (control_mode=1)：
- 直接发送目标位置
- 方向由位置变化决定

### 5.2 水平电机控制

**速度模式算法**：
```python
# 通过位置差分计算速度
if index > 0:
    h_diff = pos_hor[index] - pos_hor[index-1]
    # RPM = (counts/s) * 60 / PPR
    h_rpm = h_diff * 60 / (dt * PPR)
```

**行程模式算法** (乐句驱动)：
```python
# 1. 乐句分割
phrase_segments = analyze_phrases(rms_enhanced, onset_env)

# 2. 每个乐句分配固定方向 (交替)
dir = 1
for start, end in phrase_segments:
    # 情感驱动速度
    emotion = emotion_curve[start:end]
    v_segment = emotion * SPEED_MAX * speed_hor_scale * dir
    
    # 安全预判: 如果会越界则削减幅值
    theoretical_move = sum(v_segment * dt * K_RPM_TO_COUNTS)
    max_allowed = POS_MAX_HOR - current_pos - MARGIN
    if theoretical_move > max_allowed:
        ratio = max_allowed / theoretical_move
        v_segment *= max(0.1, ratio)
    
    dir *= -1  # 切换方向
```

**安全限幅**：
```python
MARGIN_HOR = (POS_MAX_HOR - POS_MIN_HOR) * 0.05  # 5% 安全边距
# 全局后处理：硬限幅
for i in range(n_points):
    delta = v_hor[i] * dt * K_RPM_TO_COUNTS
    next_pos = current_pos + delta
    next_pos = clip(next_pos, POS_MIN_HOR+MARGIN, POS_MAX_HOR-MARGIN)
    if next_pos at limit:
        v_hor[i] = 0  # 撞墙停速
```

### 5.3 坐盆电机控制

**卷积平滑算法**：
```python
# 1. 生成位置偏移序列 (节拍脉冲)
for i, bt in enumerate(beat_times):
    idx = int(bt / dt)
    pos_delta[i] = beat_energy[i] * (POS_MAX_HOR - POS_MIN_HOR) * speed_ver_scale * 0.1

# 2. 累积位置
pos_raw = cumsum(pos_delta)

# 3. 正弦波卷积核平滑
kernel_period = 0.2  # 秒
kernel_len = int(kernel_period / dt)
if kernel_len % 2 == 0: kernel_len += 1
t_kernel = linspace(0, kernel_period, kernel_len)
kernel = sin(2 * pi * t_kernel / kernel_period)
kernel = kernel / sum(abs(kernel))

# 4. 对称填充避免边界效应
pos_padded = pad(pos_raw, kernel_len//2, mode='reflect')
pos_smooth = convolve(pos_padded, kernel, mode='valid')

# 5. 求导得到速度
v_ver = gradient(pos_smooth, dt)

# 6. 位置积分验证 (带硬限幅)
for i in range(n_points):
    delta = v_ver[i] * dt * K_RPM_TO_COUNTS
    next_pos = current_pos + delta
    next_pos = clip(next_pos, POS_MIN_VER, POS_MAX_VER)
    if next_pos at limit:
        v_ver[i] = 0
    current_pos = next_pos
```

### 5.4 振幅缩放 (振动效果)

**应用位置**: CANSender发送时

**速度模式**：
```python
if control_mode == 0 and vibration_scale is not None:
    v_value = v_value * vibration_scale.value
```

**行程模式**：
```python
if control_mode == 1 and vibration_scale is not None:
    POS_INIT_VER = 1500
    offset = v_pos - POS_INIT_VER
    scale = vibration_scale.value
    v_hall = POS_INIT_VER + int(offset * scale)
```

**滑块范围**：
- UI范围: 30-300 (整数)
- 实际值: 0.30-3.00 (除以100)
- 默认值: 90 (即0.90x)

---

## 6. RGB灯光算法

### 6.1 HSB到RGB转换

```python
def hsb_to_rgb_duty(h, s, v):
    """
    HSB (Hue 0-360, Saturation 0-100, Brightness 0-100)
    → RGB 占空比 (0-100 整数)
    """
    v_norm = v / 100.0
    h_norm = (h % 360) / 360.0
    s_norm = s / 100.0
    
    if s_norm == 0:
        r = g = b = v_norm
    else:
        sector = floor(h_norm * 6)
        frac = h_norm * 6 - sector
        p = v_norm * (1 - s_norm)
        q = v_norm * (1 - s_norm * frac)
        t = v_norm * (1 - s_norm * (1 - frac))
        
        if sector == 0: r, g, b = v_norm, t, p
        elif sector == 1: r, g, b = q, v_norm, p
        elif sector == 2: r, g, b = p, v_norm, t
        elif sector == 3: r, g, b = p, q, v_norm
        elif sector == 4: r, g, b = t, p, v_norm
        else: r, g, b = v_norm, p, q
    
    return int(r*100), int(g*100), int(b*100)
```

### 6.2 灯光颜色模式

| 模式 | 色相来源 | 饱和度 | 亮度 |
|------|---------|--------|------|
| 流光幻彩 | 全色环跳变 (0-360°) | 95% | 节拍触发90 + 基础 |
| 暖日流金 | 红橙黄 (0-80°) | 85% | 较低 (温暖感) |
| 深海幽梦 | 青蓝紫 (180-300°) | 90% | 中等 |
| 极光渐变 | 绿青紫 (120-280°) | 80% | 较高 (梦幻感) |### 6.3 灯光生成算法

```python
def generate_rgb_from_features(loudness, rms, onset_env, beat_times, beat_energy, 
                                spectrum_bands, music_type, n_points, dt):
    """
    参数:
        loudness: 对数响度 (20*log10(rms), 归一化到 0-1)
        rms: 增强RMS包络
        onset_env: onset强度 (重采样到100Hz)
        beat_times: 节拍时间点数组
        beat_energy: 节拍能量数组
        spectrum_bands: 频谱分带 (32, n_points)
        music_type: 音乐类型字符串
        n_points: 总帧数
        dt: 时间步长
    """
    rgb_data = []
    
    # 基础配置
    base_brightness = {'活泼':1.0, '激烈':1.2, '柔和':0.8, '舒缓':0.7}[music_type]
    
    # 平滑系数
    alpha_color = 0.15          # 色相EMA系数
    alpha_bright_up = 0.9       # 亮度上升平滑
    alpha_bright_down = 0.1     # 亮度下降平滑 (慢落)
    
    # 状态变量
    H_ema = 0.0   # 色相EMA
    S_ema = 85.0  # 饱和度EMA
    V_current = 0.0  # 当前亮度
    
    # 节拍检测索引集合
    beat_indices = {int(round(bt/dt)) for bt in beat_times}
    
    # 低频能量 (8个低频频段)
    n_lowfreq = 8
    
    for i in range(n_points):
        # 1. 获取频谱能量
        bands = spectrum_bands[:, i]
        low_freq_energy = mean(bands[:n_lowfreq])
        
        # 2. 节拍检测
        is_beat = 1 if i in beat_indices else 0
        
        # 3. 色相计算
        if is_beat and low_freq_energy > 0.05:
            # 节拍时: 强制彩虹色 (固定跳跃)
            target_H = (H_ema + 150) % 360
            target_S = 95
        else:
            # 非节拍: 基于频谱质心
            total_energy = sum(bands)
            weighted_sum = sum(range(32) * bands)
            centroid_norm = weighted_sum / (total_energy * 32)
            target_H = centroid_norm * 360
            target_S = 80
        
        # 4. 色相平滑 (EMA)
        delta_H = target_H - H_ema
        if delta_H > 180: delta_H -= 360
        if delta_H < -180: delta_H += 360
        H_ema += delta_H * alpha_color
        H_ema = H_ema % 360
        
        # 5. 亮度计算
        target_V_base = low_freq_energy * base_brightness * 60
        
        # 节拍脉冲
        if is_beat and low_freq_energy > 0.05:
            beat_pulse = 90.0
        else:
            beat_pulse *= 0.85  # 衰减
        
        target_V = min(100, target_V_base + beat_pulse)
        
        # 6. 亮度平滑 (快起慢落)
        if target_V > V_current:
            V_current += (target_V - V_current) * alpha_bright_up
        else:
            V_current += (target_V - V_current) * alpha_bright_down
        
        # 7. 底噪处理
        if V_current < 8.0 and low_freq_energy < 0.15:
            V_current = 0.0
        
        # 8. 转换为RGB
        R, G, B = hsb_to_rgb_duty(H_ema, S_ema, V_current)
        
        rgb_data.append({
            'time': int(i * dt * 1000),  # 毫秒
            'R': R, 'G': G, 'B': B,
            'is_beat': is_beat
        })
    
    return rgb_data
```### 6.4 响度计算

```python
def rms_to_loudness(rms_array):
    """RMS → 对数响度 (人耳感知)"""
    # 1. 设置底噪阈值 (Floor)
    rms_clipped = clip(rms_array, 1e-5, 1.0)
    
    # 2. 转换为 dB
    rms_db = 20 * log10(rms_clipped)  # 范围约 -100dB 到 0dB
    
    # 3. 归一化到 0-1
    # 假设最小 -100dB, 最大 0dB, 范围 100dB
    rms_db_norm = (rms_db + 100) / 100
    rms_db_norm = clip(rms_db_norm, 0, 1)
    
    return rms_db_norm
```

---

## 7. 可视化系统

### 7.1 子图布局

```
┌─────────────────────────────────────────────┐
│ 播放控制按钮: [上一首][停止][播放][暂停][下一首] │
├─────────────────────────────────────────────┤
│ 子图1: 音频波形 + RMS包络 (2秒滑动窗口)        │
│         紫色波形, 橙色包络, 金色节拍标记        │
├─────────────────────────────────────────────┤
│ 子图2: 频谱直方图 (100频带, 0-2kHz)          │
│         绿色柱状图, 红色峰值线                │
├─────────────────────────────────────────────┤
│ 子图3: 电机速度曲线 (双Y轴, ±3200 RPM)       │
│         左轴: 水平电机 (红色)                 │
│         右轴: 坐盆电机 (绿色)                 │
│         金色菱形: 节拍标记                    │
├─────────────────────────────────────────────┤
│ 子图4: 电机位置曲线 (双Y轴)                   │
│         左轴: 水平位置 (红色)                 │
│         右轴: 坐盆位置 (绿色)                 │
│         金色菱形: 节拍标记                    │
├─────────────────────────────────────────────┤
│ 振动效果滑块: [====●====] 0.90x              │
├─────────────────────────────────────────────┤
│ 灯光模式: [流光幻彩][暖日流金][深海幽梦][极光渐变] │
└─────────────────────────────────────────────┘
```

### 7.2 刷新参数

```python
WINDOW_SECONDS = 2.0     # 滑动窗口时长
UPDATE_INTERVAL_MS = 100  # 刷新间隔 (10Hz)
```

### 7.3 数据更新机制

**进程间通信** (multiprocessing.Queue)：
```python
# 主进程 → 可视化进程
data_update_queue = Queue()

# 新数据结构
new_data = {
    'waveform': np.ndarray,      # 原始音频
    'sr': 44100,                  # 采样率
    'v_hor': np.ndarray,          # 水平速度
    'v_ver': np.ndarray,          # 坐盆速度
    'pos_hor': np.ndarray,        # 水平位置
    'pos_ver': np.ndarray,        # 坐盆位置
    'dt': 0.01,                   # 时间步长
    'duration': float             # 音频时长
}

# 可视化进程接收更新
while not data_update_queue.empty():
    new_data = data_update_queue.get_nowait()
    # 更新内部数据
    # 重新计算 beat_times, rms_env
    # 重置播放进度
```

### 7.4 控制命令队列

**可视化 → 主进程**：
```python
control_queue = Queue()

# 命令值
'play'     # 播放/恢复
'pause'    # 暂停
'stop'     # 停止
'prev'     # 上一首
'next'     # 下一首

color_change_queue = Queue()

# 颜色模式值
'流光幻彩'  # 全色环
'暖日流金'  # 暖色调
'深海幽梦'  # 冷色调
'极光渐变'  # 渐变
```

---

## 8. 播放控制流程

### 8.1 主程序架构

```
main()
  ├─ ZLG设备初始化 (全局单例)
  ├─ 启动CAN接收器线程 (监听0x701命令)
  ├─ 创建可视化进程 (空数据占位)
  ├─ 创建控制队列
  └─ 主循环:
       ├─ 检测歌曲自然结束
       ├─ 接收CAN命令 (CMD_END/KEEP/PREV/NEXT/PAUSE)
       └─ 接收可视化控制命令 (play/pause/stop/prev/next)
```

### 8.2 设备管理 (单例模式)

```python
class ZLGDeviceManager:
    def __init__(self):
        self.device_handle = INVALID_DEVICE_HANDLE
        self.chn_handles = {}  # {channel: handle}
        self.zcanlib = ZCAN()
        self.lock = threading.Lock()
    
    def open_device(self, device_type, device_index):
        # 打开CAN设备 (幂等)
        # 返回 device_handle
    
    def init_channel(self, channel, baud_arb, baud_data, resistance=1):
        # 配置通道波特率
        # 初始化CAN FD模式
        # 启动通道
        # 返回 chn_handle
    
    def close_all(self):
        # 重置所有通道
        # 关闭设备
```### 8.3 播放控制器

```python
class PlaybackController:
    _current_controller = None  # 当前控制器实例
    _songs_list = []            # 歌曲列表
    _current_index = 0          # 当前索引
    _global_viz = None          # 可视化进程引用
    _global_control_queue = None
    _global_color_change_queue = None
    _global_data_update_queue = None
    _global_vibration_scale = None  # multiprocessing.Value
    _is_playing = False       # 防重复启动标志
    
    def __init__(self, audio_path, base_name, position_list, dt, 
                 pos_hor, pos_ver, v_hor, v_ver, strong_beats,
                 waveform, sr, music_type, rgb_data, ...):
        self.player = AudioPlayer(audio_path)
        self.sender = CANSender(position_list, dt, can_port=0,
                                control_mode=CONTROL_MODE,
                                vibration_scale=_global_vibration_scale)
        self.light_sender = CANLightSender(rgb_data, dt, can_port=0)
    
    def start(self):
        self.player.start()
        self.sender.start()
        self.light_sender.start()
        self.running = True
        _is_playing = True
    
    def pause(self):
        self.player.pause()
        self.sender.pause()
        self.light_sender.pause()
        self.paused = True
    
    def resume(self):
        self.player.resume()
        self.sender.resume()
        self.light_sender.resume()
        self.paused = False
    
    def stop(self, send_end=True):
        self.sender.stop(send_end)
        self.light_sender.stop(send_end)
        self.player.stop()
        self.running = False
        _is_playing = False
```

### 8.4 CAN命令处理

```python
# CAN接收线程收到0x701命令
def on_command(cmd, timestamp):
    cmd_queue.put(cmd)

# 主循环处理命令
cmd = cmd_queue.get(timeout=0.1)

if cmd == CMD_END:
    # 停止播放
    controller.stop(send_end=True)
    controller = None

elif cmd == CMD_PAUSE:
    # 暂停
    controller.pause()

elif cmd == CMD_KEEP:
    # 保持/恢复
    if controller and controller.paused:
        controller.resume()
    elif controller is None:
        # 重播当前歌曲
        controller = PlaybackController(...)
        controller.start()

elif cmd == CMD_PREV:
    # 上一首
    new_index = (current_index - 1) % len(songs)
    controller = PlaybackController(songs[new_index])
    controller.start()

elif cmd == CMD_NEXT:
    # 下一首
    new_index = (current_index + 1) % len(songs)
    controller = PlaybackController(songs[new_index])
    controller.start()
```

### 8.5 可视化控制处理

```python
def listen_viz_control():
    while running:
        # 1. 检查颜色模式切换
        try:
            new_mode = color_change_queue.get_nowait()
            controller._switch_color_mode(new_mode)
            continue
        except queue.Empty:
            pass
        
        # 2. 检查播放控制
        cmd = control_queue.get(timeout=0.5)
        
        if cmd == 'play':
            if not _is_playing:
                controller = PlaybackController(songs[idx])
                controller.start()
                controller.send_mode_status(MODE_PLAYING)
        
        elif cmd == 'pause':
            if controller.paused:
                controller.resume()
                controller.send_mode_status(MODE_RESUME)
            else:
                controller.pause()
                controller.send_mode_status(MODE_PAUSED)
        
        elif cmd == 'stop':
            controller.send_mode_status(MODE_STOP)
            controller.stop(send_end=True)
            controller = None
        
        elif cmd == 'prev' or cmd == 'next':
            # 切换歌曲
            controller.send_mode_status(MODE_SWITCH)
            controller.stop(send_end=True)
            controller = PlaybackController(new_song)
            controller.start()
```

---## 10. 关键参数汇总

### 10.1 时间参数

| 参数 | 值 | 单位 | 说明 |
|------|---|------|------|
| dt | 0.01 | s | 控制周期 10ms |
| frame_len | 441 | samples | 每帧采样点数 (sr×dt) |
| hop_length | 512 | samples | STFT/beat_track帧移 |
| n_fft | 2048 | - | FFT窗口大小 |
| WINDOW_SECONDS | 2.0 | s | 可视化窗口时长 |
| UPDATE_INTERVAL_MS | 100 | ms | 可视化刷新间隔 |

### 10.2 电机参数

| 参数 | 值 | 单位 | 说明 |
|------|---|------|------|
| SPEED_MAX | 3000 | RPM | 最大转速 |
| PPR | 24 | - | 每转霍尔脉冲数 |
| K_RPM_TO_COUNTS | 0.4 | - | RPM→counts/s |
| POS_INIT_HOR | 2000 | counts | 水平初始位置 |
| POS_MIN/MAX_HOR | 500/3500 | counts | 水平位置范围 |
| POS_INIT_VER | 1500 | counts | 坐盆初始位置 |
| POS_MIN/MAX_VER | 200/2200 | counts | 坐盆位置范围 |
| MARGIN | 5% | - | 安全边距 |

### 10.3 算法参数

| 参数 | 值 | 说明 |
|------|---|------|
| RMS_THRESHOLD | 0.03 | 噪声门限 |
| PULSE_WIDTH_BASE | 0.15 | 基础脉冲宽度 |
| SINE_RAMP_MIN | 0.04 | 最小过渡时间 |
| SINE_RAMP_MAX | 0.06 | 最大过渡时间 |
| LOOKAHEAD_TIME | 2.0 | 预测换向提前时间 |
| n_bands | 32 | 频谱分带数量 |
| alpha_color | 0.15 | 色相EMA系数 |
| alpha_bright_up | 0.9 | 亮度上升平滑 |
| alpha_bright_down | 0.1 | 亮度下降平滑 |
| beat_decay | 0.85 | 节拍脉冲衰减 |

### 10.4 音乐类型识别阈值

| 参数 | 阈值 | 说明 |
|------|-----|------|
| TEMPO_FAST | 110 BPM | 快/慢节奏分界 |
| BRIGHTNESS_HIGH | 2800 Hz | 高亮度 |
| BRIGHTNESS_LOW | 1800 Hz | 低亮度 |
| ROUGHNESS | 0.12 | 高粗糙度 |
| DYNAMIC | 0.65 | 高动态波动 |

---

## 11. 数据流总结

### 11.1 完整数据流

```
┌──────────────┐
│  MP3/WAV/FLAC │
└──────┬───────┘
       │
       ▼
┌──────────────────────────────────┐
│       audio_parser.py            │
│  1. 加载音频 (44.1kHz, 单声道)    │
│  2. 音乐类型识别                  │
│  3. RMS包络计算                   │
│  4. 节拍检测 (librosa)            │
│  5. 频谱分带 (STFT, 32 bands)     │
│  6. 水平电机速度/位置计算          │
│  7. 坐盆电机卷积平滑算法           │
│  8. RGB灯光数据生成                │
└──┬────────┬──────────┬───────────┘
   │        │          │
   ▼        ▼          ▼
┌──────┐ ┌──────┐ ┌──────────┐
│CAN发送│ │音频播放│ │可视化窗口│
│0x700 │ │pygame │ │PyQt5/    │
│0x703 │ │44.1kHz│ │pyqtgraph │
└──────┘ └──────┘ └──────────┘
   
┌──────────────┐
│  CAN接收 0x701│
│  CMD_END/KEEP │
│  /PREV/NEXT/  │
│  PAUSE        │
└──────┬───────┘
       │
       ▼
┌──────────────┐
│ 播放控制器    │
│ 切换歌曲      │
│ 更新状态      │
└──────────────┘
```
