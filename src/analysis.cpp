/*
 * 离线音频分析：解码→44.1kHz单声道→RMS/STFT/节拍→电机轨迹和四套RGB缓存。
 * 输出每10ms一帧。RPM/counts和灯光0..100为业务单位；节拍/乐句算法差异见COVERAGE.md。
 */
#include "musicsync/app.h"
#include "musicsync/rgb.h"
#include "miniaudio.h"
#include "kiss_fftr.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace ms {
namespace {
constexpr double pi = 3.14159265358979323846;
float bounded(float x, float low, float high) { return std::max(low, std::min(high,x)); }
// RAII保证解码失败、时长超限等异常路径也释放第三方解码器。
struct Decoder {
    ma_decoder value{};
    bool initialized=false;
    ~Decoder() { if(initialized) ma_decoder_uninit(&value); }
};
}
Analysis analyze(const std::string& path, double max_seconds) {
    Analysis a;
    a.path=path;
    Decoder d;
    // 解码器直接输出44.1kHz单声道浮点PCM，后续特征和控制曲线由此计算。
    auto cfg=ma_decoder_config_init(ma_format_f32,1,sample_rate);
    if(ma_decoder_init_file(path.c_str(),&cfg,&d.value)!=MA_SUCCESS)
        throw std::runtime_error("cannot decode audio: "+path);
    d.initialized=true;
    // 整曲驻留内存；以时长上限约束内存，默认600s。
    const auto max_samples=static_cast<size_t>(max_seconds*sample_rate);
    std::array<float,4096> buffer{};
    for(;;) {
        ma_uint64 count=0;
        auto result=ma_decoder_read_pcm_frames(&d.value,buffer.data(),buffer.size(),&count);
        if(result!=MA_SUCCESS && result!=MA_AT_END) throw std::runtime_error("audio decoding failed: "+path);
        if(count>max_samples-a.pcm.size()) throw std::runtime_error("audio exceeds the 600-second input limit");
        for(size_t i=0;i<count;++i) {
            if(!std::isfinite(buffer[i])) throw std::runtime_error("audio contains non-finite PCM");
            if(std::abs(buffer[i])>16) throw std::runtime_error("PCM exceeds supported normalized range [-16,16]");
            a.pcm.push_back(buffer[i]);
        }
        if(count==0 || result==MA_AT_END) break;
    }
    if(a.pcm.empty()) throw std::runtime_error("audio has no samples");
    a.duration=double(a.pcm.size())/sample_rate;
    const size_t n=(a.pcm.size()+hop-1)/hop;
    a.frames.resize(n);

    constexpr size_t fft_size=2048, fft_hop=512;
    // STFT是512采样点步长，控制时间轴是441采样点；两者不可混为一谈。
    const size_t nf=1+a.pcm.size()/fft_hop;
    std::vector<Frame> spectral(nf);
    std::unique_ptr<kiss_fftr_state,decltype(&std::free)> fft(kiss_fftr_alloc(fft_size,0,nullptr,nullptr),&std::free);
    if(!fft) throw std::bad_alloc();
    std::array<float,fft_size> input{},window{};
    std::array<kiss_fft_cpx,fft_size/2+1> spectrum{};
    std::array<float,fft_size/2+1> previous{};
    for(size_t j=0;j<fft_size;++j) window[j]=float(.5-.5*std::cos(2*pi*j/fft_size));
    double zcr=0,centroid_mean=0,rms_mean=0,rms_square=0;
    float rms_min=std::numeric_limits<float>::max(),rms_max=0;
    for(size_t i=0;i<n;++i) {
        auto& f=a.frames[i];f.time=i*.01;
        // 每441个采样点形成一帧；歌曲末尾不足441点的部分按静音补齐。
        double square=0;
        for(size_t j=i*hop;j<std::min((i+1)*hop,a.pcm.size());++j) {
            square+=double(a.pcm[j])*a.pcm[j];
            if(j && (a.pcm[j]>=0)!=(a.pcm[j-1]>=0)) zcr+=1;
        }
        f.raw_rms=float(std::sqrt(square/hop)); // 末尾不足一帧时已按静音补零。
        f.loudness=bounded(float((20*std::log10(std::max(1e-5f,std::min(1.f,f.raw_rms)))+100)/100),0,1);
        rms_min=std::min(rms_min,f.raw_rms);rms_max=std::max(rms_max,f.raw_rms);
        rms_mean+=f.raw_rms;rms_square+=double(f.raw_rms)*f.raw_rms;
    }
    for(size_t i=0;i<nf;++i) {
        auto& f=spectral[i];
        // 每个FFT窗以帧中心对齐；超出歌曲范围的采样按0处理。
        for(size_t j=0;j<fft_size;++j) {
            int64_t at=int64_t(i*fft_hop+j)-int64_t(fft_size/2);
            input[j]=(at>=0 && size_t(at)<a.pcm.size()?a.pcm[size_t(at)]:0)*window[j];
        }
        kiss_fftr(fft.get(),input.data(),spectrum.data());
        double weighted=0,total=0;std::array<unsigned,32> counts{};
        for(size_t k=0;k<spectrum.size();++k) {
            float mag=std::hypot(spectrum[k].r,spectrum[k].i),logmag=std::log1p(mag);
            f.onset+=std::max(0.f,logmag-previous[k]);previous[k]=logmag;
            double freq=double(k)*sample_rate/fft_size;weighted+=freq*mag;total+=mag;
            if(freq>=20 && freq<8000) {
                size_t b=std::min(size_t(31),size_t(std::log(freq/20)/std::log(400.)*32));
                f.bands[b]+=mag;++counts[b];
            }
        }
        for(size_t b=0;b<32;++b) if(counts[b]) f.bands[b]/=counts[b];
        f.centroid=total>1e-9?float(weighted/total):0;centroid_mean+=f.centroid;
    }
    // 用线性插值把频谱帧映射到10毫秒控制时间轴，替代librosa重采样。
    std::array<float,32> band_max{};float onset_max=0;
    for(size_t i=0;i<n;++i) {
        double x=i*.01*sample_rate/fft_hop;size_t left=std::min(nf-1,size_t(x)),right=std::min(nf-1,left+1);
        float t=float(x-left);auto& f=a.frames[i];
        f.onset=spectral[left].onset*(1-t)+spectral[right].onset*t;
        f.centroid=spectral[left].centroid*(1-t)+spectral[right].centroid*t;
        onset_max=std::max(onset_max,f.onset);
        for(size_t b=0;b<32;++b){f.bands[b]=spectral[left].bands[b]*(1-t)+spectral[right].bands[b]*t;band_max[b]=std::max(band_max[b],f.bands[b]);}
    }
    // 空频带、静音和恒定包络必须显式避免归一化除零。
    bool silent=rms_max<1e-5;
    for(auto& f:a.frames){f.onset=onset_max>1e-9?f.onset/onset_max:0;for(size_t b=0;b<32;++b) f.bands[b]=band_max[b]>1e-9?f.bands[b]/band_max[b]:0;}
    // 用归一化频谱通量的自相关和局部峰值估算节拍。
    double best=0;size_t best_lag=50;
    for(size_t lag=33;lag<=100 && lag<n;++lag){double sum=0;for(size_t i=lag;i<n;++i)sum+=a.frames[i].onset*a.frames[i-lag].onset;sum/=(n-lag);
        // 用较宽的120 BPM先验降低误选半速自相关谐波的概率。
        double prior=std::log2((6000./lag)/120.);sum*=std::exp(-.5*prior*prior);
        if(sum>best){best=sum;best_lag=lag;}}
    a.bpm=silent?0:(best>1e-7?6000./best_lag:120.);
    std::vector<size_t> beats;
    // 只保留局部峰值，并用最佳节拍周期限制相邻节拍的最小间距。
    for(size_t i=0;i<n && !silent;++i){
        if(a.frames[i].onset<.12)continue;
        bool peak=true;
        for(size_t j=i>2?i-2:0;j<std::min(n,i+3);++j)if(j!=i && a.frames[j].onset>=a.frames[i].onset)peak=false;
        if(peak && (beats.empty() || i-beats.back()>=size_t(best_lag*.65))){beats.push_back(i);a.frames[i].beat=true;}
    }
    // 分类阈值和响应系数来自用户补充的Python规范。
    rms_mean/=n;rms_square/=n;zcr/=a.pcm.size();double centroid=centroid_mean/nf;
    double dynamic=rms_mean>1e-9?std::sqrt(std::max(0.,rms_square-rms_mean*rms_mean))/rms_mean:0;
    a.character=silent?"silent":(a.bpm>=110?(zcr>=.12 || centroid>=2800 || dynamic>.65?"intense":"lively"):(centroid<1800 && zcr<.08?"gentle":"soothing"));
    double scale=a.character=="intense"?1:(a.character=="lively"?.9:.6),response=scale==1?1:(scale==.9?.9:.7);
    float enhanced_max=0;
    // 先按整首歌曲的最小/最大RMS归一化，再做1.5次幂增强和静音门限。
    for(auto& f:a.frames){float norm=rms_max-rms_min>1e-9?(f.raw_rms-rms_min)/(rms_max-rms_min):0;f.rms=float(std::pow(norm,1.5/response));if(f.rms<.03)f.rms=0;enhanced_max=std::max(enhanced_max,f.rms);}
    for(auto& f:a.frames)if(enhanced_max>1e-9)f.rms/=enhanced_max;
    float emin=1,emax=0;for(auto i:beats){emin=std::min(emin,a.frames[i].onset);emax=std::max(emax,a.frames[i].onset);}
    std::vector<double> cumulative(n),smooth(n),vertical(n);double sum=0;
    for(size_t i=0;i<n;++i){if(a.frames[i].beat){double norm=emax-emin>1e-9?(a.frames[i].onset-emin)/(emax-emin):0;a.frames[i].beat_energy=float(.15+std::pow(norm,1.2)*.85);sum+=a.frames[i].beat_energy*3000*scale*.1;}cumulative[i]=sum;}
    // 0.2秒奇数长度正弦核：反射填充后卷积，差分得到坐盆速度。
    std::array<double,21> kernel{};double norm=0;
    for(size_t j=0;j<21;++j){kernel[j]=std::sin(2*pi*j/20);norm+=std::abs(kernel[j]);}
    for(auto& k:kernel)k/=norm;
    auto reflect=[n](int64_t at){if(n==1)return size_t(0);int64_t period=2*int64_t(n-1);at%=period;if(at<0)at+=period;return size_t(at<int64_t(n)?at:period-at);};
    for(size_t i=0;i<n;++i)for(size_t j=0;j<21;++j)smooth[i]+=cumulative[reflect(int64_t(i)+10-int64_t(j))]*kernel[j];
    for(size_t i=0;i<n;++i){size_t l=i?i-1:0,r=std::min(n-1,i+1);vertical[i]=r>l?(smooth[r]-smooth[l])/((r-l)*.01):0;}
    // 原规范没有给出乐句和情感公式；这里按八拍切句，并用200毫秒RMS包络近似情感。
    size_t phrase=std::max(size_t(1),size_t(std::lround((a.bpm>0?8*60/a.bpm:4)/.01)));
    std::vector<double> emotion(n);double ema=0;
    for(size_t i=0;i<n;++i){ema=.95*ema+.05*a.frames[i].rms;emotion[i]=ema;}
    double hp=2000,vp=1500;int direction=1;
    // 每句预估水平位移并按剩余行程缩放；句与句之间交替运动方向。
    for(size_t start=0;start<n;start+=phrase){size_t end=std::min(n,start+phrase);double move=0;
        for(size_t i=start;i<end;++i)move+=emotion[i]*3000*scale*.01*.4;
        double available=direction>0?3350-hp:hp-650,ratio=move>available && move>0?std::max(.1,available/move):1;
        for(size_t i=start;i<end;++i){auto& f=a.frames[i];double h=emotion[i]*3000*scale*direction*ratio;
            double hn=std::max(650.,std::min(3350.,hp+h*.01*.4));
            f.h_speed=float((hn-hp)/(.01*.4));hp=hn;
            double v=silent?0:std::max(-3000.,std::min(3000.,vertical[i]));
            double vn=std::max(200.,std::min(2200.,vp+v*.01*.4));f.v_speed=float((vn-vp)/(.01*.4));vp=vn;
            f.h_position=float(hp);f.v_position=float(vp);
        }direction=-direction;
    }
    generate_rgb(a.frames,a.character);
    return a;
}
bool valid_color(const std::string& c){return c=="spectrum" || c=="warm" || c=="cool" || c=="aurora";}
std::array<uint8_t,3> rgb(const Frame& f,const std::string& mode){return f.colors[mode=="warm"?1:(mode=="cool"?2:(mode=="aurora"?3:0))];}
float vertical_speed(const Frame& f,const Settings& s){return bounded(float(f.v_speed*s.amplitude),-3000,3000);}
float vertical_position(const Frame& f,const Settings& s){return bounded(float(1500+(f.v_position-1500)*s.amplitude),200,2200);}
}
