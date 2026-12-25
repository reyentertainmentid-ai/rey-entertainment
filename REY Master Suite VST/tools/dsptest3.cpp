#include "../Source/Dsp.h"
#include <cstdio>
using namespace rey; static const double PI=3.14159265358979323846;
static double lvl(std::vector<float>&v,int a){double m=0;for(size_t i=a;i<v.size();i++)m=std::max(m,(double)std::fabs(v[i]));return m;}
int main(){ double sr=48000; int n=48000; std::vector<float> l(n),r(n);
 // de-esser: 8k vs 1k
 for(double f:{1000.0,8000.0}){ DeEsser d; d.prepare(sr,n); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*f*i/sr); float gr=0; d.process(l.data(),r.data(),n,80.f,6500.f,80.f,false,gr); printf("deess %g Hz: out %.3f (in .5) GR %.1f\n",f,lvl(l,20000),gr);} 
 // multiband flat when thresholds high
 for(double f:{60.0,300.0,1500.0,9000.0}){ Multiband m; m.prepare(sr,n); for(int i=0;i<n;i++) l[i]=r[i]=0.3f*std::sin(2*PI*f*i/sr); float t[4]={0,0,0,0},rt[4]={2,2,2,2},g[4]={0,0,0,0},gr[4]={0,0,0,0}; m.process(l.data(),r.data(),n,t,rt,g,120.f,800.f,5000.f,gr); printf("mb flat %g Hz: %.3f dB\n",f,20*std::log10(lvl(l,20000)/0.3)); }
 {Multiband m; m.prepare(sr,n); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*300.0*i/sr); float t[4]={-24,-30,-24,-24},rt[4]={4,4,2,2},g[4]={0,0,0,0},gr[4]={0,0,0,0}; m.process(l.data(),r.data(),n,t,rt,g,120.f,800.f,5000.f,gr); printf("mb band1 comp: GR [%.1f %.1f %.1f %.1f] out %.3f\n",gr[0],gr[1],gr[2],gr[3],lvl(l,20000)); }
 // chorus mix0
 {Chorus c; c.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*1000*i/sr); c.process(l.data(),r.data(),n,.8f,3.f,0.f,0.f,0); printf("chorus mix0 peak %.3f\n",lvl(l,100)); Chorus c2; c2.prepare(sr); for(int i=0;i<n;i++) l[i]=r[i]=0.5f*std::sin(2*PI*1000*i/sr); c2.process(l.data(),r.data(),n,.8f,3.f,0.f,50.f,0); printf("chorus mix50 peak %.3f\n",lvl(l,5000)); }
 // delay echo
 {Delay d; d.prepare(sr); for(int i=0;i<n;i++){ l[i]=r[i]=(i==100)?1.f:0.f;} d.process(l.data(),r.data(),n,350.f,35.f,16000.f,0.f,100.f,2); int pk=-1;float mv=0;for(int i=200;i<n;i++) if(std::fabs(l[i])>mv){mv=std::fabs(l[i]);pk=i;} printf("delay first echo at %d (expect %d) val %.3f; second ", pk, 100+(int)(.35*sr), mv); mv=0;for(int i=pk+2000;i<n;i++) if(std::fabs(l[i])>mv){mv=std::fabs(l[i]);pk=i;} printf("at %d val %.3f\n",pk,mv);} }
