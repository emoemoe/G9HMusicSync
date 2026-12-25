/*
 * 导出分析结果为CSV和独立SVG，目标板无需绘图库。
 * 导出应用当前振幅和灯光模式；曲线是计划值，不是硬件反馈或执行确认。
 */
#include "musicsync/app.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <sys/stat.h>

namespace ms {
// 支持嵌套输出路径，同时拒绝“路径已存在但不是目录”的情况。
void ensure_directory(const std::string& path) {
    if(path.empty()) throw std::runtime_error("empty output directory");
    std::string part;
    for(size_t i=0;i<=path.size();++i) {
        if(i<path.size()) part+=path[i];
        if(i==path.size() || path[i]=='/') {
            if(part.empty()) continue;
            if(::mkdir(part.c_str(),0755)!=0 && errno!=EEXIST)
                throw std::runtime_error("mkdir "+part+": "+std::strerror(errno));
            struct stat s{};
            if(::stat(part.c_str(),&s)!=0 || !S_ISDIR(s.st_mode)) throw std::runtime_error("not a directory: "+part);
        }
    }
}
namespace {
// 打开失败或写入失败都抛异常，不把不完整文件报告成成功。
std::ofstream output(const std::string& p) {
    std::ofstream f(p);
    if(!f) throw std::runtime_error("cannot write: "+p);
    f.exceptions(std::ios::badbit|std::ios::failbit);
    f<<std::setprecision(9);
    return f;
}
void svg_header(std::ostream& s,const std::string& title,double duration,int scale) {
    s<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1200\" height=\"420\" viewBox=\"0 0 1200 420\">\n"
     <<"<rect width=\"1200\" height=\"420\" fill=\"#111827\"/><g fill=\"#e5e7eb\" font-family=\"sans-serif\" font-size=\"14\">"
     <<"<text x=\"60\" y=\"28\">"<<title<<" (summary-based algorithm; Python comparison pending)</text>";
    for(int k=0;k<=4;++k) {
        int y=60+k*75;
        s<<"<path d=\"M60 "<<y<<" H1160\" stroke=\"#374151\"/>"
         <<"<text x=\"8\" y=\""<<y+5<<"\">"<<(scale==1?3000-k*1500:(scale==2?3500-k*875:100-k*25))<<"</text>";
    }
    for(int k=0;k<=5;++k) s<<"<text x=\""<<60+k*220<<"\" y=\"385\">"<<duration*k/5<<"s</text>";
    s<<"</g>\n";
}
}
void export_curves(const Analysis& a,const Settings& settings,const std::string& dir) {
    ensure_directory(dir);
    auto m=output(dir+"/motor.csv"), r=output(dir+"/rgb.csv"), f=output(dir+"/features.csv");
    auto bands=output(dir+"/bands.csv");
    bands<<"time_s";
    for(int i=0;i<32;++i) bands<<",band_"<<i;
    bands<<'\n';
    m<<"time_s,h_speed,v_speed,h_position,v_position\n";
    r<<"time_s,r,g,b,is_beat\n";
    f<<"time_s,rms,onset,centroid_hz,is_beat,raw_rms,loudness,beat_energy\n";
    for(const auto& row:a.frames) {
        m<<row.time<<','<<row.h_speed<<','<<vertical_speed(row,settings)<<','
         <<row.h_position<<','<<vertical_position(row,settings)<<'\n';
        auto c=rgb(row,settings.color);
        r<<row.time<<','<<unsigned(c[0])<<','<<unsigned(c[1])<<','<<unsigned(c[2])<<','<<row.beat<<'\n';
        f<<row.time<<','<<row.rms<<','<<row.onset<<','<<row.centroid<<','<<row.beat<<','<<row.raw_rms<<','<<row.loudness<<','<<row.beat_energy<<'\n';
        bands<<row.time;
        for(auto v:row.bands) bands<<','<<v;
        bands<<'\n';
    }
    auto speed=output(dir+"/speed.svg"), light=output(dir+"/rgb.svg");
    auto position=output(dir+"/position.svg");
    svg_header(speed,"Motor speed: horizontal (cyan), vertical (orange); RPM",a.duration,1);
    svg_header(light,"RGB: red / green / blue, range 0..100",a.duration,0);
    svg_header(position,"Motor position: horizontal (cyan), vertical (orange); counts",a.duration,2);
    // SVG只抽样显示，限制图形体积；CSV仍保留全部10ms控制帧。
    size_t stride=std::max(size_t(1),(a.frames.size()+3999)/4000);
    for(unsigned line=0;line<2;++line) {
        speed<<"<polyline fill=\"none\" stroke=\""<<(line?"#fb923c":"#22d3ee")<<"\" stroke-width=\"1.5\" points=\"";
        for(size_t i=0;i<a.frames.size();i+=stride) {
            const auto& v=a.frames[i];
            double y=(line?vertical_speed(v,settings):v.h_speed);
            speed<<60+1100*v.time/a.duration<<','<<210-y*.05<<' ';
        }
        speed<<"\"/>\n";
        position<<"<polyline fill=\"none\" stroke=\""<<(line?"#fb923c":"#22d3ee")<<"\" stroke-width=\"1.5\" points=\"";
        for(size_t i=0;i<a.frames.size();i+=stride) {
            const auto& v=a.frames[i];
            double y=(line?vertical_position(v,settings):v.h_position);
            position<<60+1100*v.time/a.duration<<','<<360-y*(300./3500)<<' ';
        }
        position<<"\"/>\n";
    }
    const char* colors[]={"#ef4444","#22c55e","#60a5fa"};
    for(unsigned line=0;line<3;++line) {
        light<<"<polyline fill=\"none\" stroke=\""<<colors[line]<<"\" stroke-width=\"1.2\" points=\"";
        for(size_t i=0;i<a.frames.size();i+=stride) {
            const auto& v=a.frames[i];
            light<<60+1100*v.time/a.duration<<','<<360-rgb(v,settings.color)[line]*3<<' ';
        }
        light<<"\"/>\n";
    }
    speed<<"</svg>\n"; light<<"</svg>\n"; position<<"</svg>\n";
    auto wave=output(dir+"/waveform.svg"),wc=output(dir+"/waveform.csv");
    wc<<"time_s,min_pcm,max_pcm,rms\n";
    wave<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1200\" height=\"420\" viewBox=\"0 0 1200 420\">"
        <<"<rect width=\"1200\" height=\"420\" fill=\"#111827\"/><text x=\"60\" y=\"28\" fill=\"white\">Waveform (purple), RMS (orange), beats (yellow); "<<a.duration<<" seconds</text>";
    for(size_t i=0;i<a.frames.size();++i){
        auto begin=a.pcm.begin()+i*hop,end=a.pcm.begin()+std::min(a.pcm.size(),(i+1)*hop);
        auto mm=std::minmax_element(begin,end);wc<<a.frames[i].time<<','<<*mm.first<<','<<*mm.second<<','<<a.frames[i].raw_rms<<'\n';
        double x=60+1100*a.frames[i].time/a.duration;
        if(i%stride==0)wave<<"<path d=\"M"<<x<<' '<<210-std::max(-1.f,*mm.first)*150<<" V"<<210-std::min(1.f,*mm.second)*150<<"\" stroke=\"#a78bfa\"/>";
        if(a.frames[i].beat)wave<<"<path d=\"M"<<x<<" 365 V375\" stroke=\"#fbbf24\"/>";
    }
    wave<<"<polyline fill=\"none\" stroke=\"#fb923c\" points=\"";
    for(size_t i=0;i<a.frames.size();i+=stride)wave<<60+1100*a.frames[i].time/a.duration<<','<<210-std::min(1.f,a.frames[i].raw_rms)*150<<' ';
    wave<<"\"/></svg>\n";
    auto meta=output(dir+"/analysis.txt");
    meta<<"algorithm=gateway-spec-v2\npython_equivalence=NOT_VERIFIED\nsource="<<a.path
        <<"\nsample_rate="<<sample_rate<<"\nduration="<<a.duration<<"\nbpm="<<a.bpm
        <<"\ncharacter="<<a.character<<"\nframes="<<a.frames.size()<<"\n";
}
}
