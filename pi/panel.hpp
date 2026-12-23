#include <deque>
#include <sstream>
#include <sys/utsname.h>
using std::string;
constexpr RGB cyan{22,188,255},blue{0,125,255},lime{65,238,6},orange{255,143,0},ink{0,0,0},bar{56,56,57},dark{31,31,32};
const char* configPath="/var/lib/audiometer/display-scale";
const string root="/var/lib/audiometer/v6-";
int menu=0,sel=0,slot=0,folder=0,zoom=-1;
bool invalidate=true,edited=false;
string notice;
constexpr int times[]={60,120,240,300,600,900,1800,3600,7200,14400,43200,86400};
const char* units[]={"LUFS","LKFS","LU"};
const char* labels[]={"Program Loudness","True-Peak Max","Loudness Max","Loudness Range","Peak to Loudness","Sliding 10 sec","Momentary","Short-term","Deviation","Correlation","Balance-O-Meter","Off"};
const char* groups[]={"Default","Film","Music","Broadcast"};
const char* names[]={"EBU R128","ATSC A/85","Stream -14","Music -16","Cinema -24"};
const char* options[]={"Target Loudness","Loud Alert","True-Peak Alert","Radar Speed","Radar Resolution","Momentary Range","Loudness Unit","Loudness Max","Peak Hold","Peak Meter","RTA Range","RTA Top","RTA Response","RTA Mode","RTA Auto","Vector Zoom","Vector Trace","Vector Graticule","Layout","Auto Start","RTA Bands","RTA Peak Hold","Scope Color","Deviation","Peak Scale","Peak Alert Hold","Stereo-Mono Downmix"};
constexpr int NOPT=27;
int limits[]={-36,-6,0,18,-12,1,0,11,3,12,0,1,0,2,0,1,0,6,0,1,10,60,-80,20,0,2,0,2,0,1,0,26,1,6,0,1,0,6,0,1,0,1,0,6,0,3,0,1,0,2,0,6,0,1};
struct Config{
 int v[NOPT]={-23,6,-1,0,6,1,0,1,2,0,50,-10,1,0,1,26,2,1,0,0,1,2,0,0,0,2,0};
 int slots[6]={0,1,10,11,4,5};
 int light=100,contrast=50;
} cfg;
int *v=cfg.v;
const char* layouts[]={"Normal","Full List","Basic","Live Production","Single Sliding","Single Program","Custom"};
int templates[6][6]={{0,1,10,11,4,5},{0,1,2,3,4,5},{0,1,2,11,11,11},{5,11,11,11,0,3},{5,11,11,11,11,11},{0,11,11,11,11,11}};
string val(int i){
 int z=v[i];
 switch(i){
 case 0:return std::to_string(z)+" "+units[v[6]==1?1:0];
 case 1:return z?std::to_string(z)+" LU":"Off";
 case 4:case 10:return std::to_string(z)+" dB";
 case 11:return std::to_string(z)+" dB FS";
 case 16:return z==1?"Off (fast)":std::to_string(z)+" frames";
 case 26:return z?"Sum":"-3 dB";
 case 2:return z==1?"Off":std::to_string(z)+" dBTP";
 case 3:return times[z]>=3600?std::to_string(times[z]/3600)+" h":std::to_string(times[z]/60)+" min";
 case 5:return z?"EBU +18":"EBU +9";
 case 12:return z==0?"Slow":z==1?"Fast":"Impulse";
 case 15:return z==25?"Auto fast":z==26?"Auto slow":std::to_string(-z)+" dB";
 case 20:return z?"1/3 oct (31 bands)":"1 oct (10 bands)";
 case 21:case 25:return z==6?"Forever":std::to_string(z)+" s";
 case 22:return z==0?"Blue":z==1?"Green":z==2?"Orange":"White";
 case 23:return z?"Program":"Short-term";
 case 24:return z==0?"60 dB":z==1?"30 dB":"20 dB";
 case 6:return units[z];
 case 7:return z?"Short-term":"Momentary";
 case 8:return z==6?"Forever":std::to_string(z)+" s";
 case 9:return z?"Full":"Normal";
 case 13:return z==0?"L+R":z==1?"Left":"Right";
 case 14:return z?"Top + Range":"Top";
 case 17:case 19:return z?"On":"Off";
 case 18:return layouts[z];
 default:break;
 }return std::to_string(z);
}
string preset(){return slot<5?names[slot]:"Auto #"+std::to_string(slot+1);}
string key(){return "preset-"+std::to_string(folder)+"-"+std::to_string(slot);}
bool save(string key){
 if(demo)return true;
 string name=root+key;std::ofstream o(name+".tmp");
 for(int x:cfg.v)o<<x<<' ';
 for(int x:cfg.slots)o<<x<<' ';
 o<<slot<<' '<<folder<<' '<<page<<' '<<edited<<' '<<aspect<<' '<<fontScale<<' '<<cfg.light<<' '<<cfg.contrast<<'\n';
 o.close();return o.good()&&!rename((name+".tmp").c_str(),name.c_str());
}
bool load(string file){
 Config c;std::ifstream in(root+file);
 for(int i=0;i<NOPT;i++)if(!(in>>c.v[i])||c.v[i]<limits[2*i]||c.v[i]>limits[2*i+1])return false;
 for(int&x:c.slots)if(!(in>>x)||x<0||x>11)return false;
 int a,b,p,e;float h,w;
 if(!(in>>a>>b>>p>>e>>h>>w)||a<0||a>19||b<0||b>3||p<0||p>2||!(h>=.72&&h<=1.0751&&w>=.75&&w<=1.251))return false;
 if(!(in>>c.light>>c.contrast)||c.light<20||c.light>100||c.contrast<0||c.contrast>100)return false;
 cfg=c;
 if(file=="current"){slot=a;folder=b;page=p;edited=e;aspect=h;fontScale=w;}
 return true;
}
struct Metrics{
 float mx=-120,win=-120,pk[2]={-120,-120},maxM=-120,maxS=-120;
 double until[2]={};std::deque<std::pair<double,float>> last;
 struct Sample {double time,st,mono;};
 std::deque<Sample> energy;
 double total=0,sumMono=0,shortE=0,shortM=0,peakUntil=-1;
 float deviation=-120,previousTP=-120;
 void add(const Frame&f){
    if(v[2]<=0&&f.TP>=v[2]&&(f.TP>previousTP||std::max(f.pl,f.pr)>=v[2]))peakUntil=elapsed+(v[25]==6?1e10:v[25]+.15);
    previousTP=f.TP;
    double l=pow(10.,f.rl/20.),r=pow(10.,f.rr/20.);
    double st=l*l+r*r,mono=std::max(0.,.5*(st+2*l*r*std::clamp(f.corr,-1.f,1.f)));
    if(st>1e-7){total+=st;sumMono+=mono;shortE+=st;shortM+=mono;energy.push_back({elapsed,st,mono});}
    while(!energy.empty()&&energy.front().time<=elapsed-3){shortE-=energy.front().st;shortM-=energy.front().mono;energy.pop_front();}
    double den=v[23]?total:shortE,numer=v[23]?sumMono:shortM;
    deviation=den>1e-7?float(10*log10(std::clamp(numer/den,1.e-9,1.))+(v[26]?3.01029996:0)):-120;

    maxM=std::max(maxM,f.M);maxS=std::max(maxS,f.S);mx=v[7]?maxS:maxM;
    while(!last.empty()&&last.front().first<=elapsed-10)last.pop_front();
    while(!last.empty()&&last.back().second<=f.S)last.pop_back();
    last.emplace_back(elapsed,f.S);win=last.front().second;
    for(int i=0;i<2;i++){
       float p=i?f.pr:f.pl;
       if(p>=pk[i]||(v[8]!=6&&elapsed>=until[i])){pk[i]=p;until[i]=elapsed+v[8];}
    }
 }
} met;
int activeSlot=0,activeFolder=0;
bool captureRequested=false;
Uint32 feedback=0;
int splash=0;
bool pauseByUser=false;
void resetMeter(Reader&r,int&bucket,bool send){
 met=Metrics{};elapsed=0;cursor=0;bucket=-1;dirty=invalidate=true;hold=false;pauseByUser=false;
 std::fill_n(hist,240,-120.f);
 if(send&&!demo){if(write(r.fd,"R",1)!=1)notice="Check TX";r.got=false;r.latest=Frame();}
}
int rtaTop(const Frame&f){
 int m=0;for(auto x:f.bands)m=std::max(m,int(x));
 return std::clamp(m-95,-80,20);
}

constexpr int order[]={3,4,0,1,5,13,20,12,21,10,11,14,-1,16,15,22,18,7,6,-2,26,23,2,25,24,-3,8,9,17,19};
constexpr int rows=sizeof(order)/sizeof(*order);
void click(int x,int y,Reader&r,int&bucket){
 invalidate=true;notice.clear();
 int k=x<106?0:x<213?1:x<320?2:x<480?-1:x<587?3:x<694?4:5;
 if(y>=400&&k<0){if(!menu){menu=1;sel=page==0?2:page==1?5:14;}else if(menu==3)folder=(folder+1)%4;return;}
 if(y<400){
   if(x<400){
     if(menu)return;
     if(page==1)zoom=std::clamp((x-29)*(v[20]?31:10)/354,0,v[20]?30:9);
     if(page==2){v[15]=(v[15]+3)%27;edited=true;save("current");}
     if(page==0&&!menu)stats=!stats;
   }else if(!menu){
     if(x>715&&y<54)captureRequested=true;
     else if(y<34)stats=!stats;
     else if(x>=596){v[9]^=1;edited=true;save("current");}
     else {menu=2;sel=std::clamp((y-34)/60,0,5);}
   }else if(menu==1)sel=std::min(rows-1,sel/10*10+std::clamp((y-16)/30,0,9));
   else if(menu==2)sel=std::clamp((y-16)/30,0,6);
   else if(menu==4)sel=std::clamp((y-16)/28,0,11);
   else if(menu==3)sel=std::min(19,sel/10*10+std::clamp((y-16)/30,0,9));
   return;
 }
 if(menu==0){
   if(k==0){
     if(page==0){pauseByUser=!hold;hold=pauseByUser;}
     if(page==1){v[11]=rtaTop(r.latest);if(v[14])v[10]=std::clamp(v[11]+75,10,60);edited=true;zoom=-1;}
     if(page==2){v[15]=0;edited=true;}
   }
   if(k==1){zoom=-1;resetMeter(r,bucket,true);}
   if(k==2){page=(page+1)%3;zoom=-1;}
   if(k>=3){menu=k==3?3:k==4?4:1;sel=menu==3?slot:menu==1?(page==0?0:page==1?5:12):0;activeSlot=slot;activeFolder=folder;}
 }else if(menu==1||menu==2){
   int total=menu==1?rows:7;
   if(k==0)sel=(sel+total-1)%total;
   if(k==1)sel=(sel+1)%total;
   if(k==2||k==3){
     int d=k==2?-1:1;
     if(menu==1){
        int id=order[sel];
        if(id<0){notice="Stereo input";return;}
        int lo=limits[id*2],hi=limits[id*2+1];
        v[id]=lo+(v[id]-lo+d+hi-lo+1)%(hi-lo+1);
        if(id==18&&v[18]<6)std::copy_n(templates[v[18]],6,cfg.slots);
        if(id==20)zoom=-1;
        if(id==3){bucket=-1;std::fill_n(hist,240,-120.f);}
     }else if(sel<6){
        cfg.slots[sel]=(cfg.slots[sel]+d+12)%12;
        if(sel==5&&cfg.slots[sel]==10)cfg.slots[sel]=d>0?11:9;
        v[18]=6;
     }else v[9]^=1;
     edited=true;dirty=true;
   }
   if(k==4){menu=3-menu;sel=0;}
   if(k==5)menu=0;
 }else if(menu==3){
   if(k==0){hold=!hold;pauseByUser=hold;}
   if(k==4)sel=(sel+19)%20;
   if(k==3)sel=(sel+1)%20;
   if(k==5){folder=activeFolder;slot=activeSlot;menu=0;}
   if(k==1){
      zoom=-1;slot=sel;int light=cfg.light,contrast=cfg.contrast;
      if(slot<5){cfg=Config{};int targets[]={-23,-24,-14,-16,-24};v[0]=targets[slot];v[6]=slot==1;
        if(folder==1){v[3]=5;v[4]=9;v[2]=-2;}
        if(folder==2){v[3]=1;v[4]=3;v[15]=3;v[10]=60;}
        if(folder==3){v[3]=4;v[8]=6;v[2]=-2;v[9]=1;}
        }
      else if(!load(key())){notice="Empty preset";slot=activeSlot;return;}
      cfg.light=light;cfg.contrast=contrast;edited=false;menu=0;dirty=true;
   }
   if(k==2){if(sel<5)notice="Locked";else menu=5;}
 }else if(menu==5){
   if(k==3)menu=3;
   if(k==4){slot=sel;if(save(key())){edited=false;menu=0;}else{notice="Store failed";menu=3;}}
 }else if(menu==4){
    if(k==3)sel=(sel+1)%12;
    if(k==4)sel=(sel+11)%12;
    if(k==2){cfg.light=100;cfg.contrast=50;aspect=.9509f;fontScale=1;}
    if(k<=1){
       int d=k?1:-1;
       if(sel==7)cfg.light=std::clamp(cfg.light+5*d,20,100);
       else if(sel==8)cfg.contrast=std::clamp(cfg.contrast+5*d,0,100);
       else if(sel==10)aspect=std::clamp(aspect+d*.005f,.72f,1.075f);
       else if(sel==11)fontScale=std::clamp(fontScale+d*.01f,.75f,1.25f);
       else notice="Fixed";
    }
    if(k==5)menu=0;
 }
 target=v[0];
 if(!menu&&!save("current"))fprintf(stderr,"Settings write failed\n");
}
using Pixel=uint32_t;
constexpr int U=800,V=448;
constexpr RGB paper{6,13,15},panel{9,18,20},lemon{255,237,54},steel{170,189,190},alert{255,64,76};
inline Pixel pack(RGB p){return 0xff000000u|(p.r<<16)|(p.g<<8)|p.b;}
inline Pixel blend(Pixel a,Pixel b,unsigned t){
 constexpr Pixel m=0xff00ff;
 Pixel l=((a&m)*(256-t)+(b&m)*t)>>8;
 Pixel h=((a&0xff00)*(256-t)+(b&0xff00)*t)>>8;
 return 0xff000000|(l&m)|(h&0xff00);
}
constexpr RGB rule{37,54,57},muted{129,151,155},aqua{85,213,220},green{99,210,140};
struct Painter {
 Display& display;
 float sx=1,sy=1;int left=0,top=0;
 std::vector<Pixel> base;
 int lastTime=-1,lit=-999,oldCursor=-1;bool lastLive=false;
 float smooth=-120,peaks[2]={-120,-120},rta[31]{},bandPeak[31]{},scale=1;
 int oldHeight[31]{},dash[31]{},level[2]{},pk[2]{},lastC[2]{};
 double bandUntil[31]{};
 std::deque<std::array<SDL_Point,64>> trace;
 uint32_t update=0,lastSeq=UINT32_MAX;
 string prev[6],lastState;
 int lamp[4]={-1,-1,-1,-1};
 struct Dot{int x,y,r;Pixel paint;};
 std::vector<Dot> sectors[240],arcs[121];
 float lastAspect=0;int lastLight=-1,lastContrast=-1;
 int lut[256];
 explicit Painter(Display&d):display(d),base(W*H){}
 Pixel* row(int y){return (Pixel*)((uint8_t*)display.canvas->pixels+display.canvas->pitch*y);}
 // Convert design coordinates only. Each pixel, glyph and stroke is rasterized at panel resolution.
 int X(float x)const{return left+int(x*sx+.5f);}
 int Y(float y)const{return top+int(y*sy+.5f);}
 RGB tone(RGB c)const{return {uint8_t(lut[c.r]),uint8_t(lut[c.g]),uint8_t(lut[c.b])};}
 void box(int x,int y,int w,int h,RGB c){fill(X(x),Y(y),X(x+w)-X(x),Y(y+h)-Y(y),tone(c));}
 void hline(int x,int y,int end,RGB c){line(X(x),Y(y),X(end),Y(y),tone(c));}
 void vertical(int x,int y,int end,RGB c){line(X(x),Y(y),X(x),Y(end),tone(c));}
 void label(int x,int y,const string& s,int size,RGB c=fg,int align=0,int maxw=800){
    int n=int(size*sy+.5f),limit=int(maxw*sx+.5f);
    while(n>9&&tw(s,n)>limit)--n;
    int at=X(x)-(tw(s,n)*align)/2,baseline=Y(y)+(n*35+50)/100;
    c=tone(c);
    for(unsigned char ch:s){
       auto g=glyph(ch,n);
       if(g.t){
          SDL_SetTextureColorMod(g.t,c.r,c.g,c.b);
          SDL_Rect r{at+g.left,baseline-g.b,g.w,g.h};
          SDL_RenderCopy(ren,g.t,nullptr,&r);
       }
       at+=g.a;
    }
 }
 void mark(int x,int y,int w,int h){damage.mark(X(x)-1,Y(y)-1,X(x+w)-X(x)+3,Y(y+h)-Y(y)+3);}
 void restorePx(int l,int t,int r,int b){
    l=std::max(0,l);t=std::max(0,t);r=std::min(W,r);b=std::min(H,b);
    if(l>=r||t>=b)return;
    for(int j=t;j<b;j++)memcpy(row(j)+l,base.data()+j*W+l,4*(r-l));
    damage.mark(l,t,r-l,b-t);
 }
 void restore(int x,int y,int w,int h){restorePx(X(x),Y(y),X(x+w),Y(y+h));}
 void circle(float cx,float cy,float r,RGB color,float stop=10){
    Pixel p=pack(tone(color));
    for(int y=Y(cy-r)-2;y<=Y(cy+std::min(r,stop*r))+2;y++){
       float dy=(y-Y(cy))/sy;if(dy>stop*r)continue;
       for(int x=X(cx-r)-2;x<=X(cx+r)+2;x++){
          float dx=(x-X(cx))/sx;
          float a=unit(1.1f-fabsf(sqrtf(dx*dx+dy*dy)-r)*sy);
          if(a>0)row(y)[x]=blend(row(y)[x],p,int(a*256));
       }
    }
 }
 void map(){
    sy=std::min(H/float(V),W/(U*aspect));sx=sy*aspect;
    left=int((W-U*sx)/2+.5f);top=int((H-V*sy)/2+.5f);
    for(int i=0;i<256;i++)lut[i]=std::clamp(int(((i-80)*(.5f+cfg.contrast*.01f)+80)*cfg.light*.01f+.5f),0,255);
    if(lastAspect==aspect&&lastLight==cfg.light&&lastContrast==cfg.contrast)return;
    lastAspect=aspect;lastLight=cfg.light;lastContrast=cfg.contrast;
    for(auto& a:arcs)a.clear();
    for(auto& s:sectors)s.clear();
    // Cache native-sized angular spans once, so a new sample updates only its wedge.
    for(int y=Y(39);y<=Y(353);y++)for(int x=X(44);x<=X(358);x++){
       float dx=(x-X(201))/sx,dy=(y-Y(196))/sy,r=sqrtf(dx*dx+dy*dy);
       if(r<26||r>154)continue;
       float a=atan2f(dx,-dy)/float(pi);
       if(r>=27&&r<=135){
          RGB c=r<54?RGB{64,202,211}:r<81?RGB{78,196,143}:r<108?RGB{147,209,76}:RGB{255,224,47};
          float g=std::min(fabsf(a*6-roundf(a*6))*r*.523599f,fabsf(r/27-roundf(r/27))*27);
          auto q=blend(pack(tone(c)),pack(tone({20,80,95})),int(167*unit(1.15f-g*sy)));
          sectors[std::clamp(int((a<0?a+2:a)*120),0,239)].push_back({x,y,int(r*16),q});
       }
       if(r>=144&&r<154&&a<=.505f){
          float z=a*80+80.5f;int idx=int(z);if(idx<0||idx>120)continue;
          float aa=unit((.38f-fabsf(z-idx-.5f))*6)*unit((r-144)*1.5f)*unit((154-r)*1.5f);
          if(aa>0)arcs[idx].push_back({x,y,int(aa*256),0});
       }
    }
 }
 void dial(){
   const int dx[]={201,117,55,31,55,117,201,286,348,371};
   const int dy[]={366,344,281,196,111,49,26,49,111,196};
   int step=v[5]?6:3;
   for(int i=-6;i<=3;i++){
      int z=(v[6]==2?0:target)+i*step;
      label(dx[i+6],dy[i+6],std::to_string(z),15,v[1]&&i*step>=v[1]?alert:fg,1,35);
   }
   label(42,25,"Peak",14);label(365,25,"Loud",14,steel,2);
   label(15,364,edited?"Edited":"Preset",13,muted);
   label(15,385,preset(),16,fg,0,155);
   label(389,320,units[v[6]],18,steel,2);
   for(int i=0;i<12;i++){
      float t=i*float(pi)/6;
      line(X(201+27*sin(t)),Y(196-27*cos(t)),X(201+135*sin(t)),Y(196-135*cos(t)),tone({25,78,92}));
   }
   for(int i=1;i<=5;i++)circle(201,196,i*27,i==4?RGB{71,150,185}:RGB{31,93,111});
 }
 void innerScale(){
   for(int j=0;j<3;j++){
      int y=88+j*27;
      string val=std::to_string((v[6]==2?0:target)-j*v[4]);
      int w=std::min(26,int(tw(val,int(12*sy+.5f))/sx)+3);
      for(int l=Y(y-7);l<Y(y+7);l++)for(int x=X(199-w);x<X(199);x++)
         row(l)[x]=blend(row(l)[x],pack(tone(paper)),207);
      label(197,y,val,12,{163,214,232},2,24);
      mark(170,y-8,30,16);
   }
 }
 void wedge(int i,bool blank=false){
    int r=blank||hist[i]<-99?0:std::clamp(int((108+27*(hist[i]-target)/v[4])*16),0,2160);
    int l=W,t=H,right=0,b=0;
    for(auto p:sectors[i]){
       auto bg=base[p.y*W+p.x];
       row(p.y)[p.x]=p.r+8<r?p.paint:p.r-8>=r?bg:blend(bg,p.paint,(r-p.r+8)*16);
       l=std::min(l,p.x);right=std::max(right,p.x);t=std::min(t,p.y);b=std::max(b,p.y);
    }
    damage.mark(l,t,right-l+1,b-t+1);
 }
 void lampAt(int id,int x,int y,bool on){
    if(lamp[id]==int(on))return;
    lamp[id]=on;box(x,y,11,11,on?alert:RGB{80,26,34});mark(x,y,11,11);
 }
 void radar(const Frame& f,bool redraw,bool live,float dt){
   if(dirty){
      if(oldCursor<0||cursor!=(oldCursor+1)%240)for(int i=0;i<240;i++)wedge(i);
      else wedge(cursor);
      if(live&&hist[cursor]>-99)wedge((cursor+1)%240,true);
      if(oldCursor<0||cursor!=(oldCursor+1)%240||cursor>=210||cursor==0){
         restore(170,79,30,72);
         for(int i=210;i<240;i++)wedge(i,live&&hist[cursor]>-99&&i==(cursor+1)%240);
         innerScale();
      }
      dirty=false;oldCursor=cursor;
   }
   smooth=redraw||!live||smooth<-95?f.M:hold?smooth:smooth+(f.M-smooth)*(1-expf(-dt*17));
   int n=std::clamp(80+int((smooth-target)*40/(v[5]?18:9)),-1,120);
   if(n!=lit){
      for(int i=0;i<=120;i++)if(lit==-999||((i<=n)!=(i<=lit))){
         int l=W,t=H,r=0,b=0;
         bool hot=v[1]&&(i-80)*(v[5]?18:9)>=v[1]*40;
         Pixel c=pack(tone(i>n?RGB{41,58,63}:hot?alert:i<80?RGB{86,159,228}:RGB{148,213,77}));
         for(auto p:arcs[i]){
            row(p.y)[p.x]=blend(base[p.y*W+p.x],c,p.r);
            l=std::min(l,p.x);r=std::max(r,p.x);t=std::min(t,p.y);b=std::max(b,p.y);
         }
         if(r>=l)damage.mark(l,t,r-l+1,b-t+1);
      }
      lit=n;
   }
   if(lastTime!=int(elapsed)){
      lastTime=int(elapsed);char t[32];snprintf(t,sizeof t,"%02d:%02d:%02d",lastTime/3600,lastTime/60%60,lastTime%60);
      restore(277,333,119,31);label(390,347,t,22,fg,2,111);
   }
   lampAt(0,23,20,elapsed<met.peakUntil);
   lampAt(1,373,20,v[1]&&f.M>=target+v[1]);
 }
 void analyzer(){
   if(page==1){
      label(10,19,"dB",13,steel);label(122,19,"Frequency",15,steel);label(245,19,"Hz",13,steel);
      label(277,19,"Level",15,steel);label(369,19,"dB",13,steel);
      int step=v[10]<=20?2:5;
      for(int i=0;i<=v[10];i+=step){
         int y=40+329*i/v[10];
         hline(30,y,382,(i/step)%2?rule:RGB{72,97,100});
         if(!((i/step)%2))label(26,y,std::to_string(v[11]-i),12,steel,2,25);
      }
      const char* freq[]={"31.5","63","125","250","500","1k","2k","4k","8k","16k"};
      for(int i=0;i<10;i++)label(30+(v[20]?(5+i*6)*352/62:(1+2*i)*352/20),384,freq[i],12,fg,1,31);
      int n=v[20]?31:10,z=zoom<0?(v[20]?10:3):std::min(zoom,n-1);
      box(30+z*352/n,40,352*(z+1)/n-z*352/n-1,329,{75,40,31});
   }else{
      label(18,16,"L",15);label(380,16,"R",15,fg,2);
      box(29,30,339,339,ink);
      if(v[17])for(int i=0;i<=336;i+=5){box(30+i,31+i,1,1,muted);box(30+i,367-i,1,1,muted);}
   }
 }
 void spectrum(const Frame& f,bool redraw,float dt){
   const char* bands[]={"20","25","31.5","40","50","63","80","100","125","160","200","250","315","400","500","630","800","1k","1.25k","1.6k","2k","2.5k","3.15k","4k","5k","6.3k","8k","10k","12.5k","16k","20k"};
   int n=v[20]?31:10,z=zoom<0?(v[20]?10:3):std::min(zoom,n-1);
   for(int i=0;i<n;i++){
      int b=v[20]?i:2+i*3;
      int lo=std::max(0,int(round(b*6.4/3-(v[20]?1.06:3.2)))),hi=std::min(64,int(round(b*6.4/3+(v[20]?1.06:3.2))));
      float power=0;for(int j=lo;j<hi;j++){if(v[13]!=2)power=std::max(power,float(f.bands[j]));if(v[13]!=1)power=std::max(power,float(f.bands[j+64]));}
      float tau=v[12]==0?1.f:v[12]==1?.125f:power>rta[i]?.035f:1.5f;
      if(redraw){rta[i]=bandPeak[i]=power;bandUntil[i]=elapsed+v[21];dash[i]=oldHeight[i]=0;}
      else if(!hold)rta[i]+=(power-rta[i])*(1-expf(-dt/tau));
      if(rta[i]>=bandPeak[i]||(v[21]<6&&elapsed>=bandUntil[i])){bandPeak[i]=rta[i];bandUntil[i]=elapsed+v[21];}
      auto height=[](float db){return int(329*unit((db-100-v[11]+v[10])/v[10]));};
      int h=height(rta[i]),old=oldHeight[i],x=30+i*352/n,w=29+(i+1)*352/n-x,peak=height(bandPeak[i]);
      if(h!=old||peak!=dash[i]||redraw){
         int a=std::min(old,h),q=std::max({old,h,peak,dash[i]});
         if(q>a)restore(x,369-q,w,q-a);
         if(h>a)box(x,369-h,w,h-a,i==z?orange:lemon);
         if(v[21]&&peak>h+1)box(x,369-peak,w,1,fg);
         oldHeight[i]=h;dash[i]=peak;
      }
   }
   if(redraw)label(240,19,bands[v[20]?z:2+3*z],17,lemon,2,39);
   string s=num(rta[z]-100);
   if(redraw||lastLevel!=s){restore(317,6,50,23);label(363,19,s,16,lemon,2,45);lastLevel=s;}
 }
 string lastLevel;
 void scope(const Frame&f,float dt,bool redraw){
   float gain=powf(10.f,std::min(24,v[15])/20.f);
   if(v[15]>24){float wanted=powf(10.f,std::clamp(-std::max(f.pl,f.pr)-1.f,0.f,24.f)/20.f);scale+=(wanted-scale)*(1-expf(-dt*(v[15]==25?9:2)));gain=scale;}
   std::array<SDL_Point,64> pts;
   for(int i=0;i<64;i++){
     float l=f.wave[2*i],r=f.wave[2*i+1];float a=(r-l)*gain/65536,b=(r+l)*gain/65536;
     pts[i]={X(198+std::clamp(a,-1.f,1.f)*167),Y(199-std::clamp(b,-1.f,1.f)*167)};
   }
   int L=W,R=0,T=H,B=0;
   auto bound=[&](auto& points){for(auto p:points){L=std::min(L,p.x);R=std::max(R,p.x);T=std::min(T,p.y);B=std::max(B,p.y);}};
   for(auto& a:trace)bound(a);
   bound(pts);restorePx(L,T,R+1,B+1);
   if(!hold||trace.empty())trace.push_front(pts);
   while(int(trace.size())>v[16])trace.pop_back();
   for(int j=int(trace.size())-1;j>=0;j--){
      RGB c=v[22]==0?aqua:v[22]==1?lime:v[22]==2?orange:fg;
      color(tone({uint8_t(c.r/(j+1)),uint8_t(c.g/(j+1)),uint8_t(c.b/(j+1))}));SDL_RenderDrawLines(ren,trace[j].data(),64);
   }
   string s=v[15]>24?val(15)+"  "+num(gain<1.0058f?0:-20*log10f(gain))+" dB":val(15);
   if(redraw||lastLevel!=s){restore(65,3,270,24);label(198,16,s,16,fg,1,254);lastLevel=s;}
 }
 void toolbar(){
   box(0,400,800,48,{9,17,20});hline(0,400,799,rule);
   const char* mainKeys[]={page==0?"":page==1?"AUTO":"1 : 1","RESET",page==0?"RTA":page==1?"SCOPE":"RADAR","LIB","SYS","EDIT"};
   const char* editKeys[]={"UP","DOWN","-","+",menu==1?"LAYOUT":"EDIT","EXIT"};
   const char* libKeys[]={"","RECALL","STORE","DOWN","UP","EXIT"};
   const char* systemKeys[]={"-","+","DEFAULT","DOWN","UP","EXIT"};
   const char* confirmKeys[]={"","","","CANCEL","STORE",""};
   auto keys=menu==0?mainKeys:menu<=2?editKeys:menu==3?libKeys:menu==4?systemKeys:confirmKeys;
   for(int i=0;i<6;i++){
      int x=53+107*i+(i>2?159:0);
      if(i==0&&((!menu&&!page)||menu==3)){
         if(hold){for(int j=0;j<20;j++)vertical(x-8+j,412+j/2,432-j/2,steel);}
         else {box(x-7,414,4,17,steel);box(x+3,414,4,17,steel);}
      }else if((menu==3||menu==4)&&(i==3||i==4)){
         int height=Y(431)-Y(414);
         for(int j=0;j<=height;j++){
            int dy=i==3?Y(431)-j:Y(414)+j,w=(X(x+10)-X(x))*j/height;
            line(X(x)-w,dy,X(x)+w,dy,tone(steel));
         }
      }else label(x,423,keys[i],19,!menu&&i==1?lemon:steel,1,97);
      if(keys[i][0]||i==0)hline(x-8,444,x+8,!menu&&i==1?lemon:rule);
   }
   if(!menu&&!page){
      label(400,412,"Target",12,muted,1);
      label(400,432,std::to_string(v[6]==2?0:target)+" "+units[v[6]],18,steel,1,145);
   }else if(!menu||menu==3)label(400,424,menu?"FOLDER":page==1?"Cursor Freq.":"Scale",17,steel,1,150);
 }
 void settings(bool live){
   box(401,0,399,400,panel);
   const char* titles[]={"","EDIT","SCREEN LAYOUT","PRESET LIBRARY","SYSTEM","STORE PRESET"};
   label(787,374,titles[menu],20,steel,2,211);
   if(menu==4){
     const char* fields[]={"USB Mode","Input","5.1 PPM Layout","Encoder","GPI 1","GPI 2","GPO 1","LCD Brightness","LCD Contrast","System Information","Pixel aspect","Font width"};
     string values[]={"USB Serial","Mac","N/A","Touch","Off","Off","Off",std::to_string(cfg.light),std::to_string(cfg.contrast),"v6.1",num(aspect,4),num(fontScale,2)};
     for(int i=0;i<12;i++){
        int y=16+i*28;
        if(i==sel)box(402,y,398,28,{55,71,75});
        label(425,y+13,std::to_string(i+1),13,muted,2,22);
        label(434,y+13,fields[i],15,fg,0,195);label(780,y+13,values[i],15,fg,2,145);
     }
     box(416,369,11,11,live?green:alert);
     label(434,375,!notice.empty()?notice:live?"Status: Locked":"Status: No Lock",15,fg,0,210);
   }else if(menu==5){
     label(418,32,"Store current settings in slot "+std::to_string(sel+1)+"?",16,fg,0,362);
     label(418,62,"This replaces the saved settings.",16,steel,0,362);
   }else{
     int total=menu==3?20:menu==2?7:rows;
     const char* editNames[]={"Radar Speed","Radar Resolution","Target Loudness","Loud Alert","Momentary Range","Channels","Resolution","Integration Time","Peak Hold","Scale Range","Scale Top","Auto Scale","Channel","Persistence","Scale","Style","Screen Layout","Loudness Max Metric","Loudness Unit","Center/Surr. Downmix","Stereo-Mono Downmix","Deviation Span","Peak Alert","Peak Alert Hold","Peak Meter Scale","PPM Alignment Level","Level Peak Hold","Peak Meter","Graticule","Auto Start"};
     for(int i=sel/10*10;i<std::min(total,sel/10*10+10);i++){
       int y=16+i%10*30;
       if(i==sel)box(402,y,398,30,{61,77,80});
       label(427,y+14,std::to_string(i+1),14,menu==3?steel:alert,2,22);
       if(menu==3){
          string n=std::to_string(i+1),file=root+"preset-"+std::to_string(folder)+"-"+std::to_string(i);
          label(437,y+14,i<5?names[i]:access(file.c_str(),F_OK)?"-":"Auto #"+n,15);
          if(i<5){box(763,y+13,11,8,fg);outline(X(765),Y(y+7),X(772)-X(765),Y(y+15)-Y(y+7),tone(fg));}
       }else{
          int id=order[i];string name=menu==1?editNames[i]:i<6?"Descriptor "+std::to_string(i+1):"Peak Meter";
          string value=menu==1?(id==-1?"L vs. R":id<0?"N/A":val(id)):i<6?labels[cfg.slots[i]]:val(9);
          label(436,y+14,name,15,fg,0,190);label(780,y+14,value,15,fg,2,148);
       }
     }
     if(menu==3)label(428,331,string("Preset folder: ")+groups[folder],15,steel);
     if(!notice.empty())label(414,348,notice,14,lemon);
   }
 }
 void rightStatic(){
   for(int i=0;i<6;i++){
      int t=cfg.slots[i],y=45+i*60;
      if(t==11)continue;
      if(t==10&&i<5){
         int cy=y+65;
         label(496,cy-60,"Mid/Side",12,steel,1);
         circle(496,cy,49,muted,.64f);hline(458,cy+31,534,muted);
         label(442,cy,"Left",11,steel,2,32);label(550,cy,"Right",11,steel,0,39);i++;continue;
      }
      if(t>=10)continue;
      bool loud=t==0||t==2||t==5||t==6||t==7;
      label(416,y+3,labels[t],14,fg,0,175);
      label(562,y+35,loud?units[v[6]]:t==1?"dBTP":t==9?"":t==4?"dB":"LU",12,steel,2,44);
      if(i<5)hline(426,y+50,563,rule);
   }
   int end=v[9]?387:263;
   label(632,12,"dBTP",11,steel,2,34);
   for(int i=0;i<2;i++){
      int x=646+24*i;
      label(x+7,12,i?"R":"L",12,fg,1);
      box(x,24,14,end-24,{32,46,49});
   }
   for(int i=0;i<=50;i++){
      int y=24+(end-24)*i/50,w=i%5?3:7;
      if(i%5==0)label(633,y,std::to_string(-6*(i/5)/(1+v[24])),12,steel,2,33);
      hline(644-w,y,644,i%5?rule:muted);hline(686,y,686+w,i%5?rule:muted);
   }
   label(746,32,"Stereo",15,fg,1);
   label(725,71,"L",14,fg,1);label(763,71,"R",14,fg,1);
   label(744,120,"Peak",12,steel,1);
   if(v[9])return;
   for(int i=0;i<2;i++){
      int y=284+i*61;
      label(611,y,i?(v[23]?"Mono Deviation (I)":"Mono Deviation (S)"):"Correlation",14,fg,0,181);
      for(int j=-2;j<=2;j++){
         int x=683+36*j;
         if(i||j%2==0)label(x,y+17,i?(j>0?"+":"")+std::to_string(j*2):j<0?"-":j==0?"0":"+",11,steel,1);
         vertical(x,y+25,y+28,steel);
      }
      label(765,y+38,i?"LU":"L/R",12,steel,0,32);
   }
 }
 void edge(int x1,int x2,int y1,int y2,Pixel c){
    int top=Y(y1),bottom=Y(y2);
    float dx=float(X(x2)-X(x1))/(bottom-top);
    for(int y=top;y<=bottom;y++){
       float x=X(x1)+(y-top)*dx;
       for(int k=int(x)-1;k<=int(x)+2;k++){
          int a=int(256*unit(1.76f-fabsf(k-x)));
          row(y)[k]=blend(row(y)[k],c,a);
       }
    }
 }
 void readings(const Frame&f,bool live,bool redraw,float dt){
   if(redraw||SDL_GetTicks()-update>=100||(demo&&f.seq%6==0)){
      update=SDL_GetTicks();
      string state=SDL_GetTicks()<feedback?(splash?"Saved":"Save failed"):stats?"DRAW "+num(renderHz)+"  RX "+num(rxHz)+"  CRC "+std::to_string(errors):hold?"Paused":live?"Mac   "+num(f.rate/1000)+" kHz":"No signal";
      if(state!=lastState||redraw){restore(409,2,186,29);box(414,11,10,10,live?green:alert);label(431,16,state,14,fg,0,159);lastState=state;}
      float data[]={f.I,f.TP,met.mx,f.LRA,f.I>-99?f.TP-f.I:-120,met.win,f.M,f.S,met.deviation,f.corr};
      for(int i=0;i<6;i++){
         int t=cfg.slots[i],y=45+i*60;
         if(t==10&&i<5){
           int cy=y+65;
           restore(444,cy-51,104,86);
           if(live&&std::max(f.rl,f.rr)>-95){
             float l=powf(10,f.rl/20),r=powf(10,f.rr/20),a=l*l+r*r;
             float corr=std::clamp(2*l*r*f.corr/(a+1e-15f),-1.f,1.f);
             int center=496+int(41*(r-l)/(r+l+1e-10f)),w=int(39*sqrtf(.5f*(1-corr)));
             int h=int(sqrtf(std::max(0.f,46.f*46-(center-496)*(center-496))));
             int lo=std::clamp(center-w,461,531),hi=std::clamp(center+w,461,531);
             auto p=tone(lemon);
             edge(center,lo,cy-h,cy+29,pack(p));edge(center,hi,cy-h,cy+29,pack(p));
             fill(X(lo),Y(cy+29)-1,std::max(1,X(hi)-X(lo)+1),3,p);
           }
           ++i;continue;
         }
         if(t>=10)continue;
         bool loud=t==0||t==2||t==5||t==6||t==7;
         string s=data[t]<-99||!live?"--":num(data[t]-(loud&&v[6]==2?target:0),t==9?2:1);
         if(s==prev[i]&&!redraw)continue;
         prev[i]=s;restore(411,y+14,104,35);label(511,y+31,s,27,lemon,2,97);
      }
   }
   int bottom=v[9]?387:263;
   auto yy=[&](float x){return Y(24)+int((Y(bottom)-Y(24))*unit(-x*(v[24]+1)/60));};
   auto off=pack(tone({32,46,49})),yellow=pack(tone(lemon)),hot=pack(tone(alert)),white=pack(tone(fg));
   for(int i=0;i<2;i++){
     float x=i?f.pr:f.pl;int col=646+24*i;
     peaks[i]=redraw||!live?x:hold?peaks[i]:std::max(x,peaks[i]-dt*38);
     int y=yy(peaks[i]),m=live?yy(met.pk[i]):Y(bottom);
     if(redraw||y!=level[i]||m!=pk[i]){
        int a=redraw?Y(24):std::min({y,m,level[i],pk[i]});
        int z=redraw?Y(bottom):std::min(Y(bottom),std::max({y,m,level[i],pk[i]})+2);
        for(int j=a;j<z;j++){
          Pixel p=j<y?off:j<yy(-3)?hot:yellow;
          if((Y(bottom)-j)%4==0)p=blend(p,pack(tone(paper)),103);
          if(j==m&&v[8])p=white;
          std::fill(row(j)+X(col),row(j)+X(col+14),p);
        }
        damage.mark(X(col),a,X(col+14)-X(col),z-a);level[i]=y;pk[i]=m;
     }
     lampAt(2+i,720+38*i,83,v[2]<=0&&x>=v[2]);
     if(!v[9]){
        int y0=i?376:315;
        float z=i?met.deviation/4:f.corr;
        int n=live&&(!i||met.deviation>-99)?int(round(std::clamp(z,-1.f,1.f)*12)):0;
        if(redraw||lastC[i]!=n){
           for(int j=-12;j<=12;j++){
              RGB c=!j?fg:j>=std::min(0,n)&&j<=std::max(0,n)?(i?green:n<0?orange:aqua):RGB{44,61,63};
              box(681+j*6,y0,4,13,c);
           }
           mark(609,y0,149,13);lastC[i]=n;
        }
     }
   }
 }
 void render(const Frame& f,bool live,float dt){
   bool redraw=invalidate||lastLive!=live;lastLive=live;invalidate=false;
   if(!hold&&live&&(f.seq!=lastSeq||demo||met.last.empty())){met.add(f);lastSeq=f.seq;}
   if(redraw){
      map();SDL_FillRect(display.canvas,nullptr,0xff000000);
      box(0,0,800,448,paper);
      if(!page)dial();else analyzer();
      if(menu)settings(live);else rightStatic();
      vertical(400,0,399,rule);toolbar();
      SDL_RenderFlush(ren);
      for(int j=0;j<H;j++)memcpy(base.data()+j*W,row(j),W*4);
      damage.full();std::fill_n(lamp,4,-1);lastTime=-1;oldCursor=-1;dirty=true;lit=-999;trace.clear();
   }
   if(!page)radar(f,redraw,live,dt);
   else if(page==1)spectrum(f,redraw,dt);
   else scope(f,dt,redraw);
   if(!menu)readings(f,live,redraw,dt);
 }
};
