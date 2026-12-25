#include "../Source/Dsp.h"
#include <cstdio>
using namespace rey; static const double PI=3.14159265358979323846;
int main(){ double sr=48000; int n=512*188; std::vector<float> l(n),r(n);
 // NR: noise at -60 dB (rms-ish) broadband + tone? Use band 1280 Hz sine at -50 dB (below thr -40) vs 0.3 loud
 for(float amp:{0.003f,0.3f}){ NoiseRed nr; nr.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=amp*std::sin(2*PI*1280*i/sr); float nth[8]; for(auto&v:nth) v=-40.f; float pk[8]={0}; 
   for(int b=0;b<n;b+=512) { nr.process(l.data()+b,r.data()+b,512,nth,0.f,12.f,5.f,120.f,pk); }
   double m=0; for(int i=n-4000;i<n;i++) m=std::max(m,(double)std::fabs(l[i])); printf("NR amp %.3f -> out %.4f (%.1f dB)\n",amp,m,20*std::log10(m/amp)); }
 // loudness: 1 kHz sine -20 dBFS stereo -> approx -20+? LUFS = -0.691+10log10(2*(.1^2/2)*Kgain^2...)
 {LoudMeter lm; lm.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=0.1f*std::sin(2*PI*1000*i/sr); double e=0;int c=0; lm.process(l.data(),r.data(),n,[&](float x){e=x;c++;}); printf("loud blocks %d, LUFS %.2f (expect ~ -23.0 for -20 dBFS 1k stereo? ref: -0.691+10log10(0.01)= -20.7 plus K gain ~+0.7=-20.0)\n",c,-0.691+10*std::log10(e)); printf("tp %.4f\n",lm.tp);} }
