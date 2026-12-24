#include "../Source/Dsp.h"
#include <cstdio>
using namespace rey;
static const double PI=3.14159265358979323846;
int main(){
  double sr=48000; int n=48000;
  // 1. oversampler: latency + passband gain with identity nonlinearity
  {Over4 o; int best=0; float bv=0; std::vector<float> y(2000);
   for(int i=0;i<2000;i++){ y[i]=o.process(i==100?1.f:0.f,[](float u){return u;}); if(std::fabs(y[i])>bv){bv=std::fabs(y[i]);best=i;} }
   printf("OS impulse peak at %d (expect 100+%d=%d), val %.3f\n",best,Over4::kLatency,100+Over4::kLatency,bv);
   Over4 o2; double mx=0; for(int i=0;i<n;i++){ float x=0.5f*std::sin(2*PI*10000*i/sr); float yy=o2.process(x,[](float u){return u;}); if(i>2000) mx=std::max(mx,(double)std::fabs(yy)); }
   printf("OS passband 10k gain %.3f dB (expect ~0)\n",20*std::log10(mx/0.5)); }
  // 2. aliasing: tanh sat on 5k sine with strong drive; measure energy at non-harmonic bins via simple DFT at 7.3 kHz? check alias at (fs - 3*5k)=33k->15k alias of 7th? use bins
  {Saturation s; s.prepare(sr); std::vector<float> l(n),r(n); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*5000*i/sr);
   s.update(18,20,20000,0,0,100,0,false,1); s.process(l.data(),r.data(),n);
   auto dft=[&](double f){double re=0,im=0;for(int i=8000;i<n;i++){re+=l[i]*std::cos(2*PI*f*i/sr);im+=l[i]*std::sin(2*PI*f*i/sr);}return 20*std::log10(std::sqrt(re*re+im*im)/(n-8000)*2+1e-9);};
   printf("sat 5k: fund %.1f dB, 3rd(15k) %.1f dB, alias 9k(7th folded?) %.1f, alias 3k %.1f, alias 1k %.1f\n",dft(5000),dft(15000),dft(9000),dft(3000),dft(1000)); }
  // 3. sat mix 0 -> transparent (delayed): level
  {Saturation s; s.prepare(sr); std::vector<float> l(n),r(n); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*1000*i/sr);
   s.update(8,20,20000,0,0,0,0,false,1); s.process(l.data(),r.data(),n); float mx=0; for(int i=2000;i<n;i++) mx=std::max(mx,std::fabs(l[i])); printf("sat mix0 peak %.3f (expect .5)\n",mx);
   Saturation t; t.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*1000*i/sr);
   t.update(8,20,20000,0,0,100,1,false,1); t.process(l.data(),r.data(),n); mx=0; for(int i=2000;i<n;i++) mx=std::max(mx,std::fabs(l[i])); printf("tube drive8 peak %.3f\n",mx); }
  // 4. gate
  {Gate g; g.prepare(sr); std::vector<float> l(n),r(n); for(int i=0;i<n;i++){ float a=(i<24000)?0.001f:0.2f; l[i]=r[i]=a*std::sin(2*PI*440*i/sr);} float gr=0;
   g.process(l.data(),r.data(),n,-40.f,-40.f,2.f,120.f,gr); float q=0,loud=0; for(int i=20000;i<24000;i++) q=std::max(q,std::fabs(l[i])); for(int i=40000;i<n;i++) loud=std::max(loud,std::fabs(l[i]));
   printf("gate: quiet 0.001 -> %.5f (expect ~.00001), loud .2 -> %.3f, minGR %.1f\n",q,loud,gr); }
  // 5. air: 1k sine unaffected, 10k boosted at air=10
  {for(double f: {1000.0,10000.0}){ Air a; a.prepare(sr); a.update(0,10,0); std::vector<float> l(n),r(n); for(int i=0;i<n;i++) l[i]=r[i]=0.1f*std::sin(2*PI*f*i/sr); a.process(l.data(),r.data(),n); float mx=0; for(int i=3000;i<n;i++) mx=std::max(mx,std::fabs(l[i])); printf("air %g Hz: %.2f dB\n",f,20*std::log10(mx/0.1));}}
  // 6. imager
  {Imager im; im.prepare(sr); std::vector<float> l(n),r(n); for(int i=0;i<n;i++){ l[i]=0.5f*std::sin(2*PI*1000*i/sr); r[i]=-l[i]*0.5f;} im.process(l.data(),r.data(),n,0.f,20.f); float d=0; for(int i=2000;i<n;i++) d=std::max(d,std::fabs(l[i]-r[i])); printf("imager width0: L-R diff %.5f (expect 0)\n",d);
   for(int i=0;i<n;i++){ l[i]=0.5f*std::sin(2*PI*1000*i/sr); r[i]=0.f;} im.process(l.data(),r.data(),n,200.f,20.f); float mx=0; for(int i=2000;i<n;i++) mx=std::max(mx,std::fabs(l[i])); printf("imager width200 L peak %.3f (expect .75)\n",mx); }
}
