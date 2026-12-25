#!/usr/bin/env python3
"""仅供开发主机使用：读取应用导出的CSV，不重新计算音频特征。

开发主机需要matplotlib；G9H直接导出SVG，不依赖Python。
图中显示的是计划的RPM和占空比，不是电机或CAN反馈测量值。
"""
import argparse
import csv
import json
import math
from pathlib import Path
import matplotlib
matplotlib.use('Agg')  # 使用无窗口绘图后端，不需要显示服务器或图形界面。
import matplotlib.pyplot as plt


def rows(path):
    """读取CSV中的数值列，并保留完整的100Hz时间轴。"""
    with path.open() as f:
        return [{key: float(value) for key, value in row.items()} for row in csv.DictReader(f)]


def plot(motor, light, title, output, bounds=None):
    """上下对齐绘制电机速度和RGB响应，便于直接比较。"""
    fig, axes = plt.subplots(2, 1, figsize=(14, 7.8), sharex=True)
    t = [row['time_s'] for row in motor]
    for field, name, color in [('h_speed', 'Horizontal', '#0072B2'), ('v_speed', 'Vertical', '#D55E00')]:
        axes[0].plot(t, [row[field] for row in motor], color=color, lw=.8, label=name)
    axes[0].set(ylabel='Motor speed (RPM)', ylim=(-3200, 3200))
    axes[0].axhline(0, color='#555555', lw=.5)
    for field, name, color in [('r', 'Red', '#d62728'), ('g', 'Green', '#2ca02c'), ('b', 'Blue', '#1f77b4')]:
        axes[1].plot([row['time_s'] for row in light], [row[field] for row in light], color=color, lw=.8, label=name)
    axes[1].set(ylabel='RGB duty (%)', ylim=(-3, 103), xlabel='Song time (s)')
    for ax in axes:
        ax.grid(alpha=.2)
        ax.legend(loc='upper right', ncol=3)
    axes[1].set_xlim(*(bounds if bounds else (0, max(.01, t[-1]))))
    fig.suptitle(title, fontsize=16)
    fig.text(.08, .015, 'C++ planned output at 100 Hz | not measured actuator feedback | Python numerical parity not verified', fontsize=9)
    fig.tight_layout(rect=(0, .04, 1, .95))
    fig.savefig(str(output)+'.png', dpi=160)
    fig.savefig(str(output)+'.svg')
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input-dir', type=Path, required=True, help='包含motor.csv和rgb.csv的目录')
    parser.add_argument('--output-dir', type=Path, help='图片输出目录；默认与输入目录相同')
    parser.add_argument('--title', default='Whiplash - aespa | motor speed and RGB duty')
    parser.add_argument('--zoom-start', type=float, help='局部图起始秒数；长歌曲默认30秒，短歌曲默认0秒')
    parser.add_argument('--zoom-seconds', type=float, default=15, help='局部图显示时长，默认15秒')
    args = parser.parse_args()
    motor, light = rows(args.input_dir/'motor.csv'), rows(args.input_dir/'rgb.csv')
    if not motor or len(motor) != len(light) or any(a['time_s'] != b['time_s'] for a, b in zip(motor, light)):
        parser.error('电机和RGB CSV不能为空，且时间列必须完全一致')
    # 短歌曲或只有一帧的输入也使用默认参数生成图形。
    duration = max(.01, motor[-1]['time_s'])
    if args.zoom_start is None:
        args.zoom_start = 30 if duration > 30 else 0
    if not 0 <= args.zoom_start < duration or not math.isfinite(args.zoom_seconds) or not args.zoom_seconds > 0:
        parser.error('局部图起点必须在歌曲范围内，显示时长必须大于0')
    output = args.output_dir or args.input_dir
    output.mkdir(parents=True, exist_ok=True)
    plot(motor, light, args.title, output/'speed_rgb_full')
    end = min(duration, args.zoom_start+args.zoom_seconds)
    plot(motor, light, args.title+f' | {args.zoom_start:g}-{end:g}s detail', output/'speed_rgb_zoom', (args.zoom_start, end))
    summary = {'frames': len(motor), 'last_time_s': motor[-1]['time_s'], 'source': str(args.input_dir), 'ranges': {}}
    for data, names in [(motor, ['h_speed', 'v_speed']), (light, ['r', 'g', 'b'])]:
        for key in names:
            summary['ranges'][key] = [min(row[key] for row in data), max(row[key] for row in data)]
    (output/'curve_summary.json').write_text(json.dumps(summary, indent=2))
    print(output/'speed_rgb_full.png')
    print(output/'speed_rgb_zoom.png')


if __name__ == '__main__':
    main()
