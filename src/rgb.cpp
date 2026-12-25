/* RGB规范实现：每10ms处理一帧，四模式拥有独立EMA/色相状态。
 * rms_enhanced/onset在附件RGB公式中未直接使用；此处不额外引入亮度项。
 */
#include "musicsync/rgb.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace ms {
namespace {
double clamp(double x,double a,double b){return std::max(a,std::min(b,x));}
double wrap(double h){h=std::fmod(h,360.);return h<0?h+360:h;}
double difference(double to,double from){double d=to-from;if(d>180)d-=360;if(d< -180)d+=360;return d;}
}
std::array<uint8_t,3> hsb_to_rgb_duty(double h,double s,double v){
    h=wrap(h)/60;s=clamp(s,0,100)/100;v=clamp(v,0,100)/100;
    int sector=int(std::floor(h));double f=h-sector,p=v*(1-s),q=v*(1-s*f),t=v*(1-s*(1-f));
    double r=v,g=v,b=v;
    if(s!=0)switch(sector){case 0:r=v;g=t;b=p;break;case 1:r=q;g=v;b=p;break;
      case 2:r=p;g=v;b=t;break;case 3:r=p;g=q;b=v;break;case 4:r=t;g=p;b=v;break;default:r=v;g=p;b=q;}
    return {{uint8_t(clamp(r*100,0,100)),uint8_t(clamp(g*100,0,100)),uint8_t(clamp(b*100,0,100))}};
}
void generate_rgb(std::vector<Frame>& frames,const std::string& character){
    std::vector<size_t> beats;double emin=std::numeric_limits<double>::infinity(),emax=-emin;
    for(size_t i=0;i<frames.size();++i)if(frames[i].beat){beats.push_back(i);emin=std::min(emin,double(frames[i].beat_energy));emax=std::max(emax,double(frames[i].beat_energy));}
    if(beats.empty())emin=emax=0;
    double range=emax-emin;if(range<1e-6)range=1;
    double base=character=="intense"?1.2:(character=="lively"?1:(character=="gentle"?.8:.7));
    double mult=character=="intense"?1.3:(character=="lively"?1:(character=="gentle"?.7:.6));
    const double sequence[]={0,60,120,180,240,300,30,90,150,210,270,330};
    const double sat_beat[]={95,90,100,85},sat_idle[]={80,75,85,75};
    for(size_t mode=0;mode<4;++mode){
        double h=0,v=0,pulse=0,phase=0,prev_h=0,next_h=0;size_t cur=0,next=0,beat_index=0;
        bool has_prev=false,has_next=false;
        for(size_t i=0;i<frames.size();++i){auto& f=frames[i];double low=0;for(size_t j=0;j<8;++j)low+=f.bands[j];low/=8;
            if(f.beat){cur=i;prev_h=mode==0?sequence[beat_index%12]:(mode==1?90:mode==2?300:280);
                ++beat_index;has_prev=true;has_next=beat_index<beats.size();
                if(has_next){next=beats[beat_index];next_h=mode==0?sequence[beat_index%12]:prev_h;}}
            double t=has_prev && has_next?clamp(double(i-cur)/(double(next-cur)+1e-6),0,1):0;
            double target=0;
            if(mode==0){target=has_prev?prev_h:0;
                if(!(f.beat && low>.05) && has_prev && has_next)target=wrap(prev_h+difference(next_h,prev_h)*t);
            }else if(mode<3){double lo=mode==1?0:180,hi=mode==1?90:300;
                target=f.beat && low>.05?hi:lo+(hi-lo)*std::min(1.,low*2);
                if(!(f.beat && low>.05) && has_prev && has_next)target=wrap(target+difference(next_h,prev_h)*t*.3);
            }else{phase+=f.beat && low>.05?.5*3*(1+f.loudness):.5*(1+f.loudness*.5);
                double pn=wrap(phase)/360;target=pn<.5?120+160*pn*2:280-160*(pn-.5)*2;
                if(has_prev && has_next && !(f.beat && low>.05))target+=difference(next_h,prev_h)*t*.2;
                target=wrap(target);}
            h=wrap(h+difference(target,h)*.15);
            double vbase=std::max(2.,low*base*40);
            if(f.beat)pulse=20+80*clamp((f.beat_energy-emin)/range,.1,1)*mult;else pulse*=.88;
            double target_v=std::min(100.,vbase+pulse);v+=(target_v-v)*(target_v>v?.2:.1);if(v<10)v=2;
            // 使用模式表的目标饱和度；附件伪代码漏掉了S=target_S赋值。
            f.colors[mode]=hsb_to_rgb_duty(h,f.beat?sat_beat[mode]:sat_idle[mode],v);
        }
    }
}
}
