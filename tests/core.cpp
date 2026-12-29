#include "shared.hpp"
#include "route.hpp"
#include <cassert>
#include <cstdio>

using namespace eq;
template<class F> void reject(F fn) {
    try{fn();}catch(const std::runtime_error&){return;}
    std::abort();
}
void near(double actual,double expected,double tolerance=1e-5){
    if(!(std::abs(actual-expected)<=tolerance)){
        std::fprintf(stderr,"got %.10f expected %.10f tolerance %.10f\n",actual,expected,tolerance);std::abort();
    }
}
double response(Band b,unsigned rate,int hz){
    Config c;c.shape.count=1;c.shape.band[0]=b;
    Processor p(rate,c);
    double sum=0;
    for(unsigned n=0;n<rate;++n){
        double r=2*pi*hz*n/rate;
        Frame f=p.process(Frame{{float(.001*std::sin(r)),0}});
        if(n>=rate/2)sum+=double(f.v[0])*f.v[0];
        assert(f.v[1]==0);
    }
    return db(std::sqrt(4*sum/rate)/.001);
}
void filters(unsigned rate){
    for(int kind=0;kind<Kinds;++kind){
        Band b{kind,1000,kind<=HighShelf?-12.:0.,std::sqrt(.5),true};
        for(int hz:{250,1000,3500}){
            double measured=response(b,rate,hz);
            double result=Coeff::design(b,rate).response(std::polar(1.,-2*pi*hz/rate));
            if(kind==Notch && hz==1000){assert(measured<-118);continue;}
            if(hz==1000)near(measured,kind==Peak?-12.:kind==BandPass?0.:kind<=HighShelf?-6.:db(b.q));
            near(measured,result,1.e-4);
            if(kind==LowShelf && hz==250)assert(measured<-11.8);
            if(kind==HighShelf && hz==3500)assert(measured<-11.8);
            if(kind==LowPass && hz==3500)assert(measured<-21.);
            if(kind==HighPass && hz==250)assert(measured<-23.);
        }
    }
    Config c;
    Processor p(rate,c);
    Frame x{{.125f,-.0625f}};
    for(unsigned i=0;i<rate;++i)p.process(x);
    auto same=[&]{auto y=p.process(x);assert(x.v[0]==y.v[0] && x.v[1]==y.v[1]);};
    same();
    auto change=[&]{
        p.target(c);p.prepare();
        for(unsigned n=0;n<rate/8;n++)p.process(x);
    };
    c.shape.count=64;
    for(auto& b:c.shape.band)b={Peak,1000.,-.5,1,true};
    change();
    double energy=0;
    for(unsigned i=0;i<rate/2;i++){
        auto f=p.process(Frame{{float(.001*std::sin(2*pi*1000*i/rate)),0}});
        if(i>=rate/4)energy+=double(f.v[0])*f.v[0];
    }
    near(db(std::sqrt(8*energy/rate)/.001),-32.,.00005);
    c.shape.pre=-6;c.enabled=false;change();same();
    c.enabled=true;c.shape.bypass=true;change();near(p.process(x).v[0],x.v[0]*amp(-6));
    c.shape.bypass=false;c.shape.pre=0;for(auto& b:c.shape.band)b.on=false;
    change();same();
    c.volume=-12;p.target(c);p.prepare();
    auto prev=x;
    for(unsigned i=0;i<rate/10;i++){
        auto y=p.process(x);assert(std::abs(y.v[0]-prev.v[0])<.0001);prev=y;
    }
    near(prev.v[0],.125*amp(-12));
    c.mute=true;change();near(p.process(x).v[0],0);
    c.mute=false;c.volume=0;c.shape.pre=30;change();assert(p.overload);
    auto out=p.process(x);near(out.v[0],amp(-.5));near(out.v[1],-.5*amp(-.5));
    c.limit=false;change();assert(p.process(x).v[0]==1);
    reject([&]{p.process(Frame{{NAN,0}});});
    reject([&]{p.process(Frame{{0,INFINITY}});});
    reject([&]{Coeff::design({Peak,rate*.5,4,1,true},rate);});
    std::printf("%u Hz OK: 21 spectral tests, stereo, 64 bands, bypass, transitions and limits\n",rate);
}
void buffer(unsigned rate) {
    Queue q(rate);
    reject([&]{q.pop();});
    for(int i=0;i<2000;++i)q.push(Frame{{float(i),float(-i)}});
    for(int i=0;i<1997;++i)near(q.pop().v[0],i);
    reject([&]{q.pop();});
    for(int sign:{-1,1}){
        Queue stream(rate);
        unsigned target=rate*7/100,frames=rate/100;
        Frame f{{.123f,-.234f}};
        for(unsigned i=frames;i<target;i++)stream.push(f);
        for(int packet=0;packet<4000;packet++){
            unsigned extra=frames+((packet%5==1)?sign:0);
            for(unsigned n=0;n<extra;++n)stream.push(f);
            stream.adjust(0,target);
            for(unsigned n=0;n<frames;++n)near(stream.pop().v[0],.123);
        }
        assert(stream.size()>rate*.035 && stream.size()<rate*.085);
    }
}
void routes(){
    Tree t{{1,{0,true,50}},{2,{1,true,51}},{3,{1,true,52}},{4,{0,false,12}}};
    assert(selectTree(t,{2,3})==1 && selectTree(t,{2})==2 && !selectTree(t,{}));
    assert(!selectTree(t,{2,4}) && !selectTree(t,{9999}));
    t[7]={3,false,55};
    assert(!selectTree(t,{3}) && !selectTree(t,{2,3}) && selectTree(t,{2})==2);
    t[7]={0,false,20};t[1].born=65;assert(!selectTree(t,{2,3}));
    t[3]={0,true,60};assert(!selectTree(t,{2,3}));
    std::puts("Process tree selection OK");
}
void settings(){
    Book book;assert(book.sound()==Config{});
    Shape shape;shape.count=Kinds;shape.pre=-5.5;
    for(int k=0;k<Kinds;k++)shape.band[k]={k,200.+k*100.,k<3?-2.25:0.,1.5,k!=3};
    auto lines=apo(shape);
    assert(parseApo(lines)==shape);
    assert(parseApo("# Kommentar\r\nPreamp: -1,5 dB\nFilter: ON PK Fc 250 Hz Gain 2 dB Q 0,7").band[0].q==.7);
    for(auto t:{"","Preamp: nan dB","Include: test.txt","Filter: ON LS Fc 0 Hz Gain 1 dB",
        "Filter: ON PK Fc 123 Hz Gain 0 dB Q 0","Filter: ON PK Fc 120 Hz Gain 90 dB Q 1",
        "Filter: ON PK Fc 122 Hz Gain 1 dB Q 1 garbage","Channel: L","Preamp: +1e9 dB"})
        reject([&]{parseApo(t);});
    std::string tooMany;for(int i=0;i<65;i++)tooMany+="Filter: ON LP Fc 2000 Hz\n";
    reject([&]{parseApo(tooMany);});
    book.add("Mäßig",shape);book.rename("Test \"1\"");
    book.volume=-21;book.limit=false;book.analyzer=false;book.mute=true;
    book.profile().shape.bypass=true;book.enabled=false;
    auto restored=Book::load(book.save());assert(book.save()==restored.save());
    reject([&]{Book::load(book.save()+"extra");});reject([&]{book.rename("Neutral");});
    reject([&]{Book::load("SPEQ1 0 1 1 0 1 0 1\n\"Test\" 0 0 1\n42 900 0 1 1\n");});
    History undo;undo.remember(book.sound(),true);book.enabled=true;
    undo.remember(book.sound(),true);book.mute=false;undo.finish();
    undo.undo(book);assert(book.sound()==restored.sound());undo.redo(book);
    assert(book.enabled && !book.mute);book.erase();assert(book.profile().shape.count==0);
    std::puts("Profiles, text roundtrip, invalid files, undo and redo OK");
}
int main(){
    for(unsigned rate:{44100,48000,96000,192000}){filters(rate);buffer(rate);}
    routes();settings();
    Levels l;
    for(int i=0;i<fftSize;i++)l.samples[i]=float(.5*std::sin(2*pi*123*i/fftSize));
    auto bins=spectrum(l);assert(std::max_element(bins.begin(),bins.end())-bins.begin()==123);
    near(bins[123],db(.5));
    std::puts("FFT level and frequency OK");
}
