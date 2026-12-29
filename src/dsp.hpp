#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <limits>
#include <string>

namespace eq {
constexpr double pi=3.14159265358979323846;
constexpr int capacity=64, channels=2;
inline void require(bool ok,const char* text) { if (!ok) throw std::runtime_error(text); }
inline bool supported(unsigned hz) {return hz==44100 || hz==48000 || hz==96000 || hz==192000;}
inline double db(double x){return 20*std::log10(std::max(1.e-9,x));}
inline double amp(double d){return std::pow(10.,d/20);}
struct Frame { float v[2]{}; };
static_assert(sizeof(Frame)==8);
enum Kind { Peak, LowShelf, HighShelf, LowPass, HighPass, Notch, BandPass, Kinds };
inline constexpr const char* names[]={"Peaking EQ","Low Shelf","High Shelf","Low Pass","High Pass","Notch","Band Pass"};
inline constexpr const char* codes[]={"PK","LSC","HSC","LPQ","HPQ","NO","BP"};
struct Band {
    int type=Peak;
    double hz=1000,gain=0,q=1;
    bool on=true;
    bool gainable() const { return type<=HighShelf; }
    void validate() const {
        require(type>=0 && type<Kinds && hz>=1 && hz<=95000 && gain>=-48 && gain<=48 &&
                q>=.05 && q<=100,"Filterwert ausserhalb des Bereichs");
    }
    bool operator==(const Band& b) const {
        return type==b.type && hz==b.hz && gain==b.gain && q==b.q && on==b.on;
    }
};
struct Shape {
    int count=0;
    std::array<Band,capacity> band{};
    double pre=0;
    bool bypass=false;
    void validate() const {
        require(count>=0 && count<=capacity && pre>=-60 && pre<=30,"Anzahl oder Vorpegel ungueltig");
        for (int i=0;i<count;++i) band[i].validate();
    }
    bool operator==(const Shape& b) const {
        return count==b.count && pre==b.pre && bypass==b.bypass &&
            std::equal(band.begin(),band.begin()+count,b.band.begin());
    }
};
struct Config {
    Shape shape;
    double volume=0;
    bool enabled=true,limit=true,mute=false;
    bool operator==(const Config& b) const {
        return shape==b.shape && volume==b.volume && enabled==b.enabled && limit==b.limit && mute==b.mute;
    }
    void validate() const {
        shape.validate();
        require(volume>=-80 && volume<=0,"Lautstaerke ungueltig");
    }
};

// RBJ cookbook coefficients with Q for both shelves. Band-pass uses unity peak gain.
struct Coeff {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    static Coeff design(Band band,unsigned rate) {
        band.validate();
        require(band.hz<rate*.5,"Filterfrequenz erreicht Nyquist-Grenze");
        if (!band.on || (band.gainable() && band.gain==0)) return {};
        const double w=2*pi*band.hz/rate, c=std::cos(w), a=std::sin(w)/(2*band.q);
        const double A=std::pow(10.,band.gain/40),u=A+1,v=A-1,t=2*std::sqrt(A)*a;
        double b0=0,b1=0,b2=0,a0=1+a,a1=-2*c,a2=1-a;
        switch(band.type) {
        case Peak: b0=1+a*A; b1=-2*c; b2=1-a*A; a0=1+a/A; a2=1-a/A; break;
        case LowShelf:
            b0=A*(u-v*c+t); b1=2*A*(v-u*c); b2=A*(u-v*c-t);
            a0=u+v*c+t; a1=-2*(v+u*c); a2=u+v*c-t; break;
        case HighShelf:
            b0=A*(u+v*c+t); b1=-2*A*(v+u*c); b2=A*(u+v*c-t);
            a0=u-v*c+t; a1=2*(v-u*c); a2=u-v*c-t; break;
        case LowPass:b0=b2=(1-c)*.5;b1=1-c;break;
        case HighPass:b0=b2=(1+c)*.5;b1=-1-c;break;
        case Notch:b0=b2=1;b1=-2*c;break;
        case BandPass:b0=a;b2=-a;break;
        }
        require(a0>std::abs(a2) && a0+a2>std::abs(a1),"Instabiler Filter");
        return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
    }
    double response(std::complex<double> z) const {
        return db(std::abs((b0+z*(b1+z*b2))/(1.+z*(a1+z*a2))));
    }
};
struct Section {
    Coeff b;
    double s1[2]{},s2[2]{};
    double apply(double x,int c) {
        const double y=b.b0*x+s1[c];
        s1[c]=b.b1*x-b.a1*y+s2[c];
        s2[c]=b.b2*x-b.a2*y;
        return y;
    }
};
struct Stereo { double v[2]{}; };
struct Bank {
    Section section[capacity]{};
    int used=0;
    double gain=1;
    void configure(const Config& cfg,unsigned rate) {
        cfg.validate();
        gain=cfg.mute ? 0:amp(cfg.volume+(cfg.enabled?cfg.shape.pre:0));
        used=0;
        if (!cfg.enabled || cfg.shape.bypass) return;
        for(int i=0;i<cfg.shape.count;++i){
            auto& b=cfg.shape.band[i];
            if(b.on && (!b.gainable() || b.gain!=0))
                section[used++]={Coeff::design(b,rate)};
        }
    }
    Stereo process(Frame f){
        Stereo y{{f.v[0]*gain,f.v[1]*gain}};
        for(int i=0;i<used;++i)
            for(int c=0;c<2;++c) y.v[c]=section[i].apply(y.v[c],c);
        for(double v:y.v) require(std::isfinite(v) && std::abs(v)<256.,"DSP-Schutz: zu hohe Verstaerkung");
        return y;
    }
};

// The audio thread owns both filter banks. Coefficients in a running bank
// never change. Coalesced changes get a new, warmed bank and a smooth blend.
class Processor {
    unsigned rate;
    Bank banks[2]{};
    int active=0;
    unsigned fade=0,length;
    Config previous,queued;
    bool dirty=false;
    static constexpr int memory=2048;
    std::array<Frame,memory> history{};
    int index=0;
    double reduction=1,release;
    unsigned startup=0;
    bool soft=true;
public:
    double peak[2]{},inputPeak=0;
    bool overload=false;
    explicit Processor(unsigned hz,const Config& cfg)
      : rate(hz),length(hz/25),previous(cfg),queued(cfg),release(std::exp(-1./(.15*hz))),soft(cfg.limit) {
        require(supported(hz),"Unbekannte Rate");
        banks[0].configure(cfg,hz);
    }
    void target(const Config& cfg) {
        if (!(cfg==queued)) { queued=cfg;dirty=true; }
    }
    void prepare() {
        if(fade || !dirty) return;
        dirty=false;
        if(queued==previous) return;
        auto& next=banks[1-active];
        next.configure(queued,rate);
        for(int n=0;n<memory;++n) next.process(history[(n+index)%memory]);
        soft=queued.limit; previous=queued;
        fade=length;
    }
    void clearMeter(){peak[0]=peak[1]=inputPeak=0;overload=false;}
    Frame process(Frame f) {
        for(float s:f.v) {
            require(std::isfinite(s) && std::abs(s)<=2.f,"Ungueltige Eingangsdaten");
            inputPeak=std::max(inputPeak,double(std::abs(s)));
        }
        history[index]=f; index=(index+1)%memory;
        auto y=banks[active].process(f);
        if(fade) {
            auto other=banks[1-active].process(f);
            double p=1.-double(fade)/length, k=p*p*(3.-2.*p);
            for(int c=0;c<2;++c) y.v[c]+=k*(other.v[c]-y.v[c]);
            if(--fade==0) active=1-active;
        }
        double maximum=std::max(std::abs(y.v[0]),std::abs(y.v[1]));

        const double ceiling=.944060876; // -0.5 dBFS
        overload|=maximum>(soft?ceiling:1.);
        double wanted=soft && maximum>ceiling ? ceiling/maximum:1.;
        reduction=std::min(wanted,1.-(1.-reduction)*release);
        double ramp=1.;
        if(startup<rate/2) {
            double t=double(++startup)/(rate/2);
            ramp=t*t*(3.-2.*t);
        }
        for(int c=0;c<2;++c) {
            f.v[c]=float(std::clamp(y.v[c]*reduction,-1.,1.)*ramp);
            peak[c]=std::max(peak[c],double(std::abs(f.v[c])));
        }
        return f;
    }
};

// Bounded delay line. At nominal fill the sample stream is passed through
// unchanged. Persistent clock error is corrected gradually by interpolation.
class Queue {
    unsigned rate,head=0,count=0;
    std::vector<Frame> buf;
    double phase=0,step=0,error=0;
    Frame before{};
public:
    explicit Queue(unsigned hz):rate(hz),buf(hz/4){}
    unsigned size()const{return count;}
    void push(Frame f) {
        require(count<buf.size(),"Eingangspuffer voll");
        buf[(head+count++)%buf.size()]=f;
    }
    void adjust(unsigned padding,unsigned desired) {
        double seconds=(double(count+padding)-desired)/rate;
        error=.99*error+.01*seconds;
        double target=std::clamp((error-std::clamp(error,-.006,.006))*.08,-.001,.001);
        step=.98*step+.02*target;
    }
    Frame pop() {
        require(count>=4,"Eingangspuffer leer");
        auto at=[&](unsigned i){return buf[(head+i)%buf.size()];};
        Frame f=at(0);
        if(phase>0.) for(int c=0;c<2;++c){
            double a=before.v[c],b=f.v[c],d=at(1).v[c],e=at(2).v[c],t=phase;
            f.v[c]=float(b+.5*t*(d-a+t*(2*a-5*b+4*d-e+t*(3*(b-d)+e-a))));
        }
        phase+=1.+step;
        while(phase>=1.) {before=buf[head];head=(head+1)%buf.size();--count;phase-=1.;}
        return f;
    }
};
} // namespace eq
