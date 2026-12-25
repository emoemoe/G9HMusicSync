# RGB 灯光占空比算法精简技术规范

> **用途**: C++重构参考
> **原始代码**: `MusicSync/Gateway/audio_parser.py` 第1119-1866行
> **核心函数**: `hsb_to_rgb_duty()`, `generate_rgb_from_features()`

---

## 1. HSB→RGB占空比转换

```cpp
// 输入: H∈[0,360], S∈[0,100], V∈[0,100] → 输出: R,G,B∈[0,100] (整数)
tuple<int,int,int> hsb_to_rgb_duty(double h, double s, double v) {
    double v_norm = clamp(v, 0, 100) / 100.0;
    double h_norm = fmod(h, 360.0) / 360.0;
    double s_norm = clamp(s, 0, 100) / 100.0;
    
    if (s_norm == 0) return {v_norm*100, v_norm*100, v_norm*100};
    
    double sector = floor(h_norm * 6);  // 0-5
    double frac = h_norm * 6 - sector;
    double p = v_norm * (1 - s_norm);
    double q = v_norm * (1 - s_norm * frac);
    double t = v_norm * (1 - s_norm * (1 - frac));
    
    double R, G, B;
    switch ((int)sector) {
        case 0: R=v_norm; G=t;   B=p; break;  // 红→黄
        case 1: R=q;   G=v_norm; B=p; break;  // 黄→绿
        case 2: R=p;   G=v_norm; B=t; break;  // 绿→青
        case 3: R=p;   G=q;      B=v_norm; break;  // 青→蓝
        case 4: R=t;   G=p;      B=v_norm; break;  // 蓝→紫
        default:R=v_norm; G=p;   B=q; break;  // 紫→红
    }
    return {R*100, G*100, B*100};
}
```

---

## 2. 模式配置表

```cpp
struct ModeConfig {
    string type;           // "dynamic_spectrum" | "range_fixed" | "slow_flow"
    int hue_min, hue_max;  // range_fixed模式
    int hue_start, hue_end; // slow_flow模式
    double flow_speed;     // slow_flow模式
    vector<int> hue_sequence;  // dynamic_spectrum模式 (12色)
    int beat_sat, idle_sat;
};

map<string, ModeConfig> MODE_CONFIG = {
    {"流光幻彩", {"dynamic_spectrum", {}, {0,60,120,180,240,300,30,90,150,210,270,330}, 95, 80}},
    {"暖日流金", {"range_fixed", 0, 90, {}, 90, 75}},
    {"深海幽梦", {"range_fixed", 180, 300, {}, 100, 85}},
    {"极光渐变", {"slow_flow", 120, 280, 0.5, 85, 75}}
};

map<string, double> TYPE_BRIGHTNESS = {{"活泼",1.0},{"激烈",1.2},{"柔和",0.8},{"舒缓",0.7}};
map<string, double> TYPE_PULSE_MULT = {{"活泼",1.0},{"激烈",1.3},{"柔和",0.7},{"舒缓",0.6}};
```

**全局系数**:
```
ALPHA_COLOR = 0.15          // 色相EMA
ALPHA_BRIGHT_UP = 0.20      // 亮度快起
ALPHA_BRIGHT_DOWN = 0.10    // 亮度慢落
BEAT_DECAY = 0.88           // 节拍脉冲衰减
N_LOWFREQ_BANDS = 8         // 低频频段数
```

---## 3. 主算法（逐帧）

```cpp
struct RGBFrame { int time, R, G, B, is_beat; string mode; };

vector<RGBFrame> generate_rgb_features(
    vector<double>& loudness, &rms_enhanced, &onset_env, &beat_times, &beat_energy,
    vector<vector<double>>& spectrum_bands,  // [32 x n_points]
    string music_type, int n_points, double dt, string color_mode) {
    
    double base_bright = TYPE_BRIGHTNESS[music_type];
    ModeConfig mode = MODE_CONFIG[color_mode];
    
    // 预计算节拍索引
    set<int> beat_indices; 
    map<int, double> beat_energy_map;
    for i, bt in enumerate(beat_times) {
        idx = round(bt / dt);
        if (idx < n_points) { beat_indices.insert(idx); beat_energy_map[idx] = beat_energy[i]; }
    }
    
    double max_be = max(beat_energy), min_be = min(beat_energy);
    double energy_range = max_be - min_be; if (energy_range < 1e-6) energy_range = 1.0;
    
    // 状态变量
    double H = 0.0, S = 80.0, V = 0.0, pulse = 0.0;
    int cur_beat = -1, next_beat = -1;
    double prev_H = 0.0, next_H = 0.0;
    bool has_prev = false, has_next = false;
    int beat_hue_idx = 0;
    double aurora_phase = 0.0;
    
    vector<RGBFrame> result;
    
    for (int i = 0; i < n_points; i++) {
        // 1. 低频能量
        double low_freq = 0;
        for j in 0..7: low_freq += spectrum_bands[j][i];
        low_freq /= 8;
        
        bool is_beat = beat_indices.count(i) > 0;
        double loud = (i < loudness.size()) ? loudness[i] : 0.0;
        
        // 2. 更新节拍区间
        if (is_beat) {
            cur_beat = i;
            if (mode.type == "dynamic_spectrum") {
                prev_H = mode.hue_sequence[beat_hue_idx % 12];
                beat_hue_idx++;
            } else {
                prev_H = mode.hue_max;
            }
            // 找下一个节拍
            for idx in beat_indices {
                if (idx > i) {
                    next_beat = idx;
                    next_H = (mode.type == "dynamic_spectrum") ? mode.hue_sequence[beat_hue_idx % 12] : mode.hue_max;
                    has_next = true; break;
                }
            }
            has_prev = true;
        }
        
        // 3. 计算目标色相（见第4节）
        double target_H = calc_target_H(i, is_beat, low_freq, loud, mode, cur_beat, next_beat, prev_H, next_H, has_prev, has_next);
        double target_S = is_beat ? mode.beat_sat : mode.idle_sat;
        
        // 4. 色相EMA
        double dH = target_H - H;
        if (dH > 180) dH -= 360;
        if (dH < -180) dH += 360;
        H = fmod(H + dH * ALPHA_COLOR, 360.0);
        if (H < 0) H += 360;
        
        // 5. 亮度
        double V_base = max(2.0, low_freq * base_bright * 40.0);
        
        if (is_beat) {
            double e = beat_energy_map[i];
            double norm = clamp((e - min_be) / energy_range, 0.1, 1.0);
            pulse = 20.0 + 80.0 * norm * TYPE_PULSE_MULT[music_type];
        } else {
            pulse *= BEAT_DECAY;
        }
        
        double target_V = min(100.0, V_base + pulse);
        double alpha = (target_V > V) ? 0.20 : 0.10;
        V += (target_V - V) * alpha;
        if (V < 10) V = 2.0;
        
        // 6. HSB→RGB
        auto [R, G, B] = hsb_to_rgb_duty(H, S, V);
        result.push_back({i * dt * 1000, R, G, B, is_beat ? 1 : 0, color_mode});
    }
    return result;
}
```

---

## 4. 目标色相计算（3种模式）

### 模式A: 流光幻彩 (dynamic_spectrum)
```cpp
double calc_H_dynamic_spectrum(bool is_beat, double low_freq, int cur, int next, double prev_H, double next_H, bool has_prev, bool has_next) {
    if (is_beat && low_freq > 0.05) return prev_H;
    if (has_prev && has_next) {
        double t = (i - cur) / (next - cur + 1e-6);
        t = clamp(t, 0.0, 1.0);
        double d = next_H - prev_H;
        if (d > 180) d -= 360; if (d < -180) d += 360;
        return fmod(prev_H + d * t, 360.0);
    }
    return has_prev ? prev_H : 0;  // 无节拍时用频谱质心(0)
}
```### 模式B/C: 暖日流金/深海幽梦 (range_fixed)
```cpp
double calc_H_range_fixed(bool is_beat, double low_freq, int cur, int next, double prev_H, double next_H, bool has_prev, bool has_next, int h_min, int h_max) {
    if (is_beat && low_freq > 0.05) return h_max;
    double norm = min(1.0, low_freq * 2.0);
    double base = h_min + (h_max - h_min) * norm;
    if (has_prev && has_next) {
        double t = clamp((i - cur) / (next - cur + 1e-6), 0.0, 1.0);
        double d = next_H - prev_H;
        if (d > 180) d -= 360; if (d < -180) d += 360;
        return fmod(base + d * t * 0.3, 360.0);  // 30%权重
    }
    return base;
}
```

### 模式D: 极光渐变 (slow_flow)
```cpp
double calc_H_slow_flow(bool is_beat, double low_freq, double loud, int cur, int next, double prev_H, double next_H, bool has_prev, bool has_next, double& phase, int h_start, int h_end) {
    if (is_beat && low_freq > 0.05)
        phase += 0.5 * 3.0 * (1.0 + loud);
    else
        phase += 0.5 * (1.0 + loud * 0.5);
    
    double pn = fmod(phase, 360.0) / 360.0;
    double base = (pn < 0.5) ? h_start + (h_end - h_start) * pn * 2 
                             : h_end + (h_start - h_end) * (pn - 0.5) * 2;
    
    if (has_prev && has_next && !(is_beat && low_freq > 0.05)) {
        double t = clamp((i - cur) / (next - cur + 1e-6), 0.0, 1.0);
        double d = next_H - prev_H;
        if (d > 180) d -= 360; if (d < -180) d += 360;
        return fmod(base + d * t * 0.2, 360.0);  // 20%权重
    }
    return fmod(base, 360.0);
}
```

---

## 5. 参数速查

| 参数 | 流光幻彩 | 暖日流金 | 深海幽梦 | 极光渐变 |
|------|---------|---------|---------|---------|
| 类型 | dynamic_spectrum | range_fixed | range_fixed | slow_flow |
| 色域 | 全环(0-360) | 0°-90° | 180°-300° | 120°-280° |
| beat_sat | 95 | 90 | 100 | 85 |
| idle_sat | 80 | 75 | 85 | 75 |
| 过渡 | 线性插值 | 30%权重 | 30%权重 | 20%权重+流动 |

| 全局系数 | 值 | 说明 |
|---------|---|------|
| ALPHA_COLOR | 0.15 | 色相EMA |
| ALPHA_BRIGHT_UP | 0.20 | 亮度快起 |
| ALPHA_BRIGHT_DOWN | 0.10 | 亮度慢落 |
| BEAT_DECAY | 0.88 | 脉冲衰减 |

| 音乐类型 | brightness | pulse_mult |
|---------|-----------|------------|
| 活泼 | 1.0 | 1.0 |
| 激烈 | 1.2 | 1.3 |
| 柔和 | 0.8 | 0.7 |
| 舒缓 | 0.7 | 0.6 |

---

## 6. 测试用例

### HSB→RGB验证
| H | S | V | R | G | B | 颜色 |
|---|---|---|---|---|---|------|
| 0 | 100 | 100 | 100 | 0 | 0 | 红 |
| 60 | 100 | 100 | 100 | 100 | 0 | 黄 |
| 120 | 100 | 100 | 0 | 100 | 0 | 绿 |
| 180 | 100 | 100 | 0 | 100 | 100 | 青 |
| 240 | 100 | 100 | 0 | 0 | 100 | 蓝 |
| 0 | 0 | 50 | 50 | 50 | 50 | 灰 |

---

## 7. 注意事项

1. **360°边界**: 计算差值时若`|dH|>180`需±360修正
2. **浮点精度**: 使用double，`int()`截断
3. **边界处理**: 
   - 第一个节拍前用频谱质心(默认0)
   - 最后一个节拍后保持prev_H
   - energy_range<1e-6时设为1.0
4. **性能**: beat_indices用set实现O(log N)查找

---

*文档结束*