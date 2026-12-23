#include <SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <stdexcept>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

constexpr int W=1024,H=600;
struct RGB{uint8_t r,g,b,a=255;};
SDL_Renderer* ren=nullptr;
void color(RGB c){SDL_SetRenderDrawColor(ren,c.r,c.g,c.b,c.a);}
void fill(int x,int y,int w,int h,RGB c){color(c);SDL_Rect r{x,y,w,h};SDL_RenderFillRect(ren,&r);}
void outline(int x,int y,int w,int h,RGB c){color(c);SDL_Rect r{x,y,w,h};SDL_RenderDrawRect(ren,&r);}
void line(int x,int y,int xx,int yy,RGB c){color(c);SDL_RenderDrawLine(ren,x,y,xx,yy);}
struct Frame{float I=-120,S=-120,M=-120,LRA=0,TP=-120;float pl=-120,pr=-120,rl=-120,rr=-120,corr=0,rate=0;std::array<uint8_t,128> bands{};std::array<int16_t,128> wave{};uint32_t seq=0;};
uint16_t u16(const uint8_t* p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}
uint32_t u32(const uint8_t* p){return uint32_t(u16(p))|(uint32_t(u16(p+2))<<16);}
float f32(const uint8_t* p){auto i=u32(p);float v;memcpy(&v,&i,4);return std::isfinite(v)?v:0;}
uint32_t crc(const uint8_t* p,size_t n){uint32_t c=0xffffffff;for(size_t i=0;i<n;i++){c^=p[i];for(int j=0;j<8;j++)c=(c>>1)^((c&1)?0xedb88320:0);}return c^0xffffffff;}
struct Reader{int fd=-1;std::vector<uint8_t> buf;Frame latest;uint64_t good=0,bad=0,gaps=0;uint32_t last=0,tick=0;bool got=false;
void openPort(const std::string& dev){fd=open(dev.c_str(),O_RDWR|O_NOCTTY|O_NONBLOCK);if(fd<0)throw std::runtime_error("Unable to open "+dev+": "+strerror(errno));}
~Reader(){if(fd>=0)close(fd);}
void pump(){if(fd<0)return;uint8_t b[4096];for(int k=0;k<8;k++){ssize_t n=read(fd,b,sizeof(b));if(n<=0)break;buf.insert(buf.end(),b,b+n);}const std::array<uint8_t,4> magic={'A','M','T','R'};for(;;){auto it=std::search(buf.begin(),buf.end(),magic.begin(),magic.end());if(it==buf.end()){if(buf.size()>3)buf.erase(buf.begin(),buf.end()-3);return;}if(it!=buf.begin())buf.erase(buf.begin(),it);if(buf.size()<11)return;const auto* p=buf.data();if(p[4]!=2||u16(p+5)!=428){++bad;buf.erase(buf.begin());continue;}constexpr size_t total=443;if(buf.size()<total)return;if(crc(p,total-4)!=u32(p+total-4)){++bad;buf.erase(buf.begin());continue;}Frame f;f.seq=u32(p+7);p+=11;f.pl=f32(p);f.pr=f32(p+4);f.rl=f32(p+8);f.rr=f32(p+12);f.corr=f32(p+16);f.rate=f32(p+20);std::copy(p+24,p+152,f.bands.begin());for(int j=0;j<128;j++)f.wave[j]=int16_t(u16(p+152+j*2));f.I=f32(p+408);f.S=f32(p+412);f.M=f32(p+416);f.LRA=f32(p+420);f.TP=f32(p+424);if(got&&SDL_GetTicks()-tick<1500&&f.seq>last)gaps+=f.seq-last-1;last=f.seq;got=true;tick=SDL_GetTicks();latest=f;++good;buf.erase(buf.begin(),buf.begin()+total);}}
};
float unit(float f){return std::max(0.f,std::min(1.f,f));}
#include <ft2build.h>
#include FT_FREETYPE_H
#include <map>
#include <signal.h>
#include <termios.h>
#ifndef B460800
#define B460800 460800
#endif
#include <sys/file.h>
#include "touch.hpp"
#include <chrono>
#include <thread>
#include <fstream>
#include <sys/stat.h>
constexpr RGB fg{240,241,238};
FT_Library lib;FT_Face face;
float aspect=0.9509f,fontScale=1;
struct Glyph{SDL_Texture*t;int w,h,b,a,left;};
std::map<int,Glyph> glyphs;
Glyph glyph(int c,int size){
 static int width=0;
 int ratio=int(round(aspect*fontScale*1000));
 if(width!=ratio){for(auto &g:glyphs)if(g.second.t)SDL_DestroyTexture(g.second.t);glyphs.clear();width=ratio;}
 auto &v=glyphs[size*256+c];if(v.a)return v;
 FT_Set_Pixel_Sizes(face,0,size);
 FT_Matrix transform{FT_Fixed(65536*fontScale*aspect),0,0,65536};FT_Set_Transform(face,&transform,nullptr);
 FT_Load_Char(face,c,FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT);auto p=face->glyph;auto &bm=p->bitmap;
 v={nullptr,int(bm.width),int(bm.rows),p->bitmap_top,int((p->advance.x+32)>>6),p->bitmap_left};
 if(v.w&&v.h){std::vector<Uint32> pix(v.w*v.h);for(int y=0;y<v.h;y++)for(int x=0;x<v.w;x++)pix[y*v.w+x]=0xffffffu|(Uint32(bm.buffer[y*bm.pitch+x])<<24);
 v.t=SDL_CreateTexture(ren,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,v.w,v.h);SDL_UpdateTexture(v.t,nullptr,pix.data(),v.w*4);SDL_SetTextureBlendMode(v.t,SDL_BLENDMODE_BLEND);}
 return v;
}

int page=0,target=-14,rotateTouch=0;
bool hold=false,demo=false,stats=false,calibrate=false,dirty=true;
double elapsed=0;
float hist[240];
int cursor=0;
float rxHz=0,renderHz=0;
unsigned long long errors=0,lost=0;
std::string num(float v,int d=1){char b[32];snprintf(b,sizeof b,"%.*f",d,v);return b;}
constexpr double pi=3.14159265359;
int tw(const std::string&s,int n){int w=0;for(char ch:s)w+=glyph(ch,n).a;return w;}
#include "kms.hpp"
#include "panel.hpp"
volatile sig_atomic_t running=1;
int main(int argc,char**argv){
 demo=argc>1;
 try{
    Reader reader;
    if(!demo){
        std::ifstream in(configPath);float s;
        if((in>>s)&&s>=.72f&&s<=1.075f)aspect=s;
        load("current");target=v[0];
        if(auto rot=getenv("TOUCH_ROTATION"))rotateTouch=atoi(rot);
    }else{
        reader.openPort(argv[1]);reader.pump();
        if(!reader.good)throw std::runtime_error("test frame missing");
        page=argc>2?atoi(argv[2]):0;
        if(page>=3){menu=page-2;page=0;}target=v[0];
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS,"0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"nearest");

    SDL_SetHint(SDL_HINT_RENDER_BATCHING,"0");
    if(SDL_Init(SDL_INIT_EVENTS|SDL_INIT_TIMER))throw std::runtime_error(SDL_GetError());
    Display display;display.init(demo);
    Painter painter(display);
    int ww=W,wh=H;
    if(display.window)SDL_GetWindowSize(display.window,&ww,&wh);
    if(FT_Init_FreeType(&lib))throw std::runtime_error("FreeType");
    const char* font=getenv("METER_FONT");if(!font){
      font="/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
    }
    if(FT_New_Face(lib,font,0,&face))throw std::runtime_error(font);
    signal(SIGINT,[](int){running=0;});signal(SIGTERM,[](int){running=0;});
    std::fill_n(hist,240,-120.f);Frame f;uint32_t prev=SDL_GetTicks(),mark=prev,nextUART=0;
    int bucket=-1,frames=0;uint64_t baseline=0;
    Touch touch;
    if(demo){
        for(int i=0;i<240;i++)hist[i]=-15+3*sin(i*.12)+1.7*sin(i*.41)+sin(i*1.6);
        elapsed=161;cursor=164;
        auto &d=reader.latest;d.I=-23;d.S=-22.6;d.M=-19.5;d.LRA=4.8;d.TP=-2.1;d.pl=-12;d.pr=-10;d.corr=.83;d.rl=-17;d.rr=-16.2;
        for(int j=0;j<64;j++){double a=j*pi/31.5;d.wave[2*j]=int(12400*sin(a)+2800*sin(a*6));d.wave[2*j+1]=int(13600*sin(a+.42)-2300*sin(a*4));}
        for(int i=0;i<240;i++)hist[i]=-25+3*sin(i*.12)+1.7*sin(i*.41)+sin(i*1.6);
        for(int j=0;j<128;j++)d.bands[j]=int(45+20*sin((j%64)*.054)+5*sin(j*.77));
        if(getenv("WIDE")){fontScale=1.25;aspect=1.075;}
        if(getenv("FULL")){v[18]=1;std::copy_n(templates[1],6,cfg.slots);}
        if(getenv("MAX")){d.I=d.S=d.M=d.TP=d.pl=d.pr=0;d.corr=-1;d.LRA=22;std::fill_n(hist,240,0.f);}
        if(getenv("LIB")){menu=3;v[0]=target=-36;}
        if(getenv("EMPTY")){std::fill_n(hist,240,-120.f);d=Frame();}
        if(getenv("TEN"))v[20]=0;
        if(getenv("STRESS")){
          for(int s=0;s<120;s++){
             page=s%3;menu=s%6;sel=menu==1?s%rows:menu==2?s%7:menu==3?s%20:menu==4?s%12:0;
             aspect=s%2?.72:1.075;fontScale=s%2?.75:1.25;
             v[18]=s%6;std::copy_n(templates[v[18]],6,cfg.slots);
             v[9]=s%2;v[24]=s%3;v[6]=s%3;v[5]=s%2;
             cfg.light=20+(s%81);cfg.contrast=s%101;
             invalidate=true;painter.render(d,s%4,1.f/60);
          }
          for(page=0;page<3;page++)for(int t=0;t<12;t++){
             menu=0;v[18]=6;std::fill_n(cfg.slots,6,t);
             invalidate=true;painter.render(d,true,1.f/60);
          }
          fprintf(stderr,"Stress checks passed\n");return 0;
        }
        if(getenv("METER_CHECK")){
          for(int id:order)if(id>=NOPT)return 19;
          Metrics levels;Frame f1;f1.rl=f1.rr=-18;f1.corr=1;levels.add(f1);
          if(fabs(levels.deviation)>.001)return 12;
          levels=Metrics{};f1.corr=-1;levels.add(f1);if(levels.deviation>-80)return 13;
          levels=Metrics{};f1.corr=0;f1.rr=-120;levels.add(f1);if(fabs(levels.deviation+3.0103)>.001)return 14;
          fprintf(stderr,"Downmix tests passed\n");
          auto press=[&](int k){click(53+k*106+(k>=3?160:0),426,reader,bucket);};
          press(2);if(page!=1)return 5;press(2);if(page!=2)return 6;press(2);
          press(5);press(4);if(menu!=2)return 7;press(5);press(4);if(menu!=4)return 8;press(5);
          press(3);press(2);if(menu!=3)return 9;
          for(int t=0;t<5;t++)press(3);
          press(2);if(menu!=5)return 10;press(3);press(5);if(menu!=0)return 11;
          for(int i=0;i<NOPT;i++)if(val(i).empty()||v[i]<limits[2*i]||v[i]>limits[2*i+1])return 15;
        }
    }
    int lastX=-999,lastY=-999;Uint32 lastTap=0;
    auto tap=[&](float x,float y){
        float a=x,b=y;
        if(rotateTouch==90){a=1-y;b=x;}else if(rotateTouch==180){a=1-x;b=1-y;}else if(rotateTouch==270){a=y;b=1-x;}
        int u=std::clamp(int((a*W-painter.left)/painter.sx),0,799),v=std::clamp(int((b*H-painter.top)/painter.sy),0,447);
        if(SDL_GetTicks()-lastTap<100&&abs(u-lastX)<24&&abs(v-lastY)<24)return;
        lastTap=SDL_GetTicks();lastX=u;lastY=v;click(u,v,reader,bucket);
    };
    using Clock=std::chrono::steady_clock;
    auto deadline=Clock::now();
    bool first=true;
    int bench=demo&&getenv("BENCH")?atoi(getenv("BENCH")):0,iter=0;
    double paintMs=0,waitMs=0;int slow=0;Uint32 peakMs=0;
    auto benchStart=Clock::now();
    std::vector<Uint32> testbuf[2];
    if(bench&&getenv("VERIFY"))for(auto &v:testbuf)v.resize(W*H);

    while(running){
        Uint32 t=SDL_GetTicks();SDL_Event e;
        if(!demo&&!first)touch.poll(tap);
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE))running=0;
            if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED&&display.window)SDL_GetWindowSize(display.window,&ww,&wh);
            if(e.type==SDL_FINGERDOWN&&touch.fd<0)tap(e.tfinger.x,e.tfinger.y);
            if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.which!=SDL_TOUCH_MOUSEID)tap(float(e.button.x)/ww,float(e.button.y)/wh);
        }
        if(!demo&&!first&&reader.fd<0&&t>=nextUART){
            nextUART=t+1000;reader.fd=open("/dev/serial0",O_RDWR|O_NOCTTY|O_NONBLOCK);
            if(reader.fd>=0){
                termios a{};bool ok=flock(reader.fd,LOCK_EX|LOCK_NB)==0&&tcgetattr(reader.fd,&a)==0;
                cfmakeraw(&a);a.c_cflag|=CLOCAL|CREAD;a.c_cflag&=~(CRTSCTS|CSTOPB);
                if(!ok||cfsetspeed(&a,B460800)||tcsetattr(reader.fd,TCSAFLUSH,&a)){perror("Serial");close(reader.fd);reader.fd=-1;}
                else fprintf(stderr,"UART ready 460800\n");
            }else if(nextUART<3000)perror("Waiting for UART");
        }
        auto oldGood=reader.good;
        if(!demo)reader.pump();
        if(reader.good!=oldGood&&reader.latest.seq<2&&elapsed>1){invalidate=true;
            resetMeter(reader,bucket,false);
        }
        bool live=demo||(reader.got&&SDL_GetTicks()-reader.tick<1500);
        if(!demo&&live){bool h=pauseByUser||(v[19]&&reader.latest.M<-70);if(h!=hold)invalidate=true;hold=h;}
        if(live&&!demo&&!hold){
            elapsed+=(t-prev)*.001;int b=int(elapsed*240/times[v[3]]);
            if(b!=bucket){bucket=b;cursor=b%240;hist[cursor]=reader.latest.S;dirty=true;}
        }
        float dt=std::clamp((t-prev)*.001f,.001f,.12f);prev=t;
        if(!hold)f=live?reader.latest:Frame();
        if(bench){
            elapsed=iter/60.;dt=1.f/60;f.seq=iter;
            f.I=-23+sin(iter*.04);f.corr=sin(iter*.05);
            for(int j=0;j<128;j++)f.wave[j]=int(7000*sin(iter*.02+j*.15+(j%2)*sin(iter*.05)));
            f.pl=-20+15*sin(iter*.03);f.pr=f.pl+sin(iter*.16);f.rl=f.pl-10;f.rr=f.pr-10;
            f.M=f.S=-20+10*sin((iter/6)*.1);
            for(int j=0;j<128;j++)f.bands[j]=40+(iter+j)%40;
            if(!(iter%15)){cursor=(iter/15)%240;hist[cursor]=f.M;dirty=true;}
        }
        auto startPaint=Clock::now();
        painter.render(f,live,dt);
        auto startPresent=Clock::now();
        if(!testbuf[0].empty()){
            auto &copy=testbuf[iter%2];
            SDL_RenderFlush(ren);
            for(int y=0;y<H;y++){
                int a=std::min(damage.lo[y],display.old.lo[y]),b=std::max(damage.hi[y],display.old.hi[y]);
                if(a<b)memcpy(&copy[y*W+a],painter.row(y)+a,4*(b-a));
                if(memcmp(&copy[y*W],painter.row(y),W*4)){fprintf(stderr,"DAMAGE FAIL %d row %d\n",iter,y);return 23;}
            }
            display.old=damage;
        }
        if(captureRequested&&!demo){
           captureRequested=false;
           SDL_RenderFlush(ren);
           splash=SDL_SaveBMP(display.canvas,"/var/lib/audiometer/screen.bmp")==0;
           feedback=SDL_GetTicks()+1400;
        }
        display.present();
        paintMs+=std::chrono::duration<double,std::milli>(startPresent-startPaint).count();
        waitMs+=std::chrono::duration<double,std::milli>(Clock::now()-startPresent).count();
        if(demo&&++iter>=bench){

            if(SDL_SaveBMP(display.canvas,"frame.bmp"))throw std::runtime_error(SDL_GetError());
            if(bench)fprintf(stderr,"BENCH %d %.3f ms/frame\n",page,std::chrono::duration<double,std::milli>(Clock::now()-benchStart).count()/iter);
            running=0;
        }
        if(first){first=false;struct timespec bt{};clock_gettime(CLOCK_MONOTONIC,&bt);
        fprintf(stderr,"FIRST_FRAME process_ms=%u boot_ms=%lld backend=%s\n",SDL_GetTicks(),(long long)bt.tv_sec*1000+bt.tv_nsec/1000000,display.direct?"drm":"sdl");
        if(!demo){std::ofstream ready("/run/audiometer/ready");ready<<getpid()<<"\n";}}
        Uint32 duration=SDL_GetTicks()-t;
        peakMs=std::max(peakMs,duration);if(duration>25)slow++;
        ++frames;
        if(t-mark>=3000){
            renderHz=frames*1000.f/(t-mark);rxHz=(reader.good-baseline)*1000.f/(t-mark);
            errors=reader.bad;lost=reader.gaps;
            if(stats||mark<30000||mark/30000!=t/30000)fprintf(stderr,"DRAW %.1f RX %.1f CRC %llu GAP %llu PAINT %.2f PRESENT %.2f LATE %d MAX %u PAGE %d\n",renderHz,rxHz,errors,lost,paintMs/frames,waitMs/frames,slow,peakMs,page);
            paintMs=waitMs=0;peakMs=0;slow=0;
            baseline=reader.good;frames=0;mark=t;
        }
        if(!demo&&!display.synced){
            deadline+=std::chrono::nanoseconds(16666667);
            if(deadline<Clock::now())deadline=Clock::now();else std::this_thread::sleep_until(deadline);
        }
    }
    SDL_DestroyRenderer(ren);SDL_FreeSurface(display.canvas);SDL_Quit();return 0;
 }catch(const std::exception&e){fprintf(stderr,"Meter: %s\n",e.what());
 if(!demo && !strncmp(e.what(),"DRM ",4)){std::ofstream flag("/run/audiometer/use-sdl");flag<<1;}
 return 1;}
}
