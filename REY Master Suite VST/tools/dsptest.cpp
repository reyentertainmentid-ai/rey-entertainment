#include "../REY Master Suite VST/Source/Dsp.h"
#include <cstdio>
int main(){
  using namespace rey; double sr=48000;
  // limiter: sine 0.9 amplitude + burst 2.0, ceiling -1 dB
  Limiter lim; lim.prepare(sr); int n=48000; std::vector<float> l(n),r(n);
  for(int i=0;i<n;i++){ float a=(i>20000&&i<20500)?2.0f:0.9f; l[i]=r[i]=a*std::sin(2*3.14159265*1000*i/sr);} 
  float ip=0,op=0,gr=0; lim.process(l.data(),r.data(),n,true,-1.f,0.f,100.f,ip,op,gr);
  float pk=0; for(int i=0;i<n;i++) pk=std::max(pk,std::fabs(l[i]));
  printf("limiter: max out %.4f (ceil %.4f) maxGR %.2f dB latency %d\n",pk,dbToLin(-1),gr,lim.latency());
  // compressor: sine -6 dBFS (0.5), thr -18 ratio 4 -> expect ~ -18+12/4 = -15 dB out => GR ~ -9
  Compressor c; c.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*3.14159265*1000*i/sr);
  ip=op=0; gr=0; c.process(l.data(),r.data(),n,-18.f,4.f,5.f,100.f,0.f,0.f,ip,op,gr);
  printf("comp: GR %.2f dB (expect about -9), out peak %.3f\n",gr,op);
  // biquad: bell +6 dB at 1k Q1 -> gain at 1 kHz
  Biquad b; b.set(0,1000,6,1,sr); float mx=0; for(int i=0;i<n;i++){ float y=b.process(0,0.1f*std::sin(2*3.14159265*1000*i/sr)); if(i>n/2) mx=std::max(mx,std::fabs(y)); }
  printf("bell: %.2f dB (expect +6)\n",20*std::log10(mx/0.1f));
}
