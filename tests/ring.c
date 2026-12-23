#include "voice.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

/* Independent 64x bipolar switches and zero-phase Blackman sinc decimator.
   This measures total error (aliasing, passband droop and phase together). */
enum { OS=64, HALF=12*OS, N=2048 };
static double fir[2*HALF];
static double wrap(double x) { return x-floor(x); }

static void prepare(void)
{
    double sum=0;
    for (int i=0;i<2*HALF;++i) {
        double x=3.141592653589793*(i-HALF+.5)/OS;
        fir[i]=sin(.94*x)/x*(.42+.5*cos(x/12)+.08*cos(x/6));
        sum+=fir[i];
    }
    for (int i=0;i<2*HALF;++i) fir[i]/=sum;
}

static float old_pulse(float phase,float step,float duty)
{
    float other=phase-duty;
    return saw(other+(other<0),step)-saw(phase,step)+2*duty-1;
}

static double compare(float dp,float dq,float duty)
{
    double old=0,current=0;
    for (int n=0;n<N;++n) {
        float p=(float)wrap(.213+n*(double)dp),q=(float)wrap(.371+n*(double)dq);
        double ref=0;
        for (int i=0;i<2*HALF;++i) {
            double t=(i-HALF+.5)/OS;
            bool a=wrap(p+dp*t)<duty, b=wrap(q+dq*t)<.5;
            ref+=a==b?-fir[i]:fir[i];
        }
        double prev=-old_pulse(p,dp,duty)*old_pulse(q,dq,.5f);
        double now=ring_tap(p,q,dp,dq,duty);
        assert(isfinite(now) && fabs(now)<1.4);
        old+=(prev-ref)*(prev-ref);
        current+=(now-ref)*(now-ref);
    }
    double db=10*log10(old/current);
    printf("Ring %.4f/%.4f duty %.3f residual RMS %.5f -> %.5f (%+.2f dB)\n",
           dp,dq,duty,sqrt(old/N),sqrt(current/N),db);
    assert(db>1);
    return db;
}

int main(void)
{
    prepare();
    for (int i=0;i<=1024;++i) {
        float p=i/1024.f;
        assert(fabsf(ring_tap(p,p,.45f,.45f,.5f)+1)<1e-6f);
        assert(isfinite(ring_tap(p,.5f,0,0,.001f)));
    }
    double sum=0;
    for (int i=0;i<3;++i) {
        float d=i==0?.5f:i==1?.37f:.05f;
        sum+=compare(.0317f,.0473f,d);
        sum+=compare(.0853f,.1271f,d);
        sum+=compare(.1543f,.2417f,d);
    }
    assert(sum/9>2);
}
