#pragma once
#include <cstdlib>
#include <utility>
#include <functional>
#include <algorithm>
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#include <dirent.h>
#endif
// Touch screens only. Never grab an input device; another device can be hot-plugged.
struct Touch {
    int fd=-1;
    using Callback=std::function<void(float,float)>;
#ifdef __linux__
    input_absinfo ax{},ay{};
    int x=0,y=0,slot=0;
    bool mt=false,down=false,emitted=false;
    Uint32 nextScan=0;
    bool openScreen(const char* path){
        int d=open(path,O_RDONLY|O_CLOEXEC|O_NONBLOCK);
        if(d<0)return false;
        unsigned char props[(INPUT_PROP_MAX+8)/8]={};
        unsigned char keys[(KEY_MAX+8)/8]={};
        ioctl(d,EVIOCGPROP(sizeof(props)),props);
        ioctl(d,EVIOCGBIT(EV_KEY,sizeof(keys)),keys);
        bool direct=props[INPUT_PROP_DIRECT/8]&(1<<(INPUT_PROP_DIRECT%8));
        bool contact=keys[BTN_TOUCH/8]&(1<<(BTN_TOUCH%8));
        bool pad=props[INPUT_PROP_POINTER/8]&(1<<(INPUT_PROP_POINTER%8));
        if(!direct&&(!contact||pad)){close(d);return false;}
        auto axes=[&](int h,int v){
            return ioctl(d,EVIOCGABS(h),&ax)>=0 && ioctl(d,EVIOCGABS(v),&ay)>=0 &&
                ax.maximum>ax.minimum && ay.maximum>ay.minimum;
        };
        mt=axes(ABS_MT_POSITION_X,ABS_MT_POSITION_Y);
        if(!mt&&!axes(ABS_X,ABS_Y)){close(d);return false;}
        fd=d;slot=0;down=emitted=false;x=ax.value;y=ay.value;
        char name[128]={};ioctl(d,EVIOCGNAME(sizeof(name)-1),name);
        fprintf(stderr,"TOUCH evdev %s %s MT=%d X=%d..%d Y=%d..%d\n",path,name,mt,ax.minimum,ax.maximum,ay.minimum,ay.maximum);
        return true;
    }
    void scan(){
        DIR* dir=opendir("/dev/input");
        if(!dir)return;
        while(auto e=readdir(dir)){
            if(strncmp(e->d_name,"event",5))continue;
            if(openScreen((std::string("/dev/input/")+e->d_name).c_str()))break;
        }
        closedir(dir);
    }
    void poll(const Callback& click){
        if(fd<0 && SDL_GetTicks()>=nextScan){scan();nextScan=SDL_GetTicks()+2500;}
        if(fd<0)return;
        input_event ev[48];
        for(int i=0;i<8;i++){
            ssize_t n=read(fd,ev,sizeof ev);
            if(n<=0){
                if(n==0||(errno!=EAGAIN&&errno!=EINTR)){close(fd);fd=-1;}
                return;
            }
            for(int k=0;k<int(n/sizeof(input_event));++k){
                auto &e=ev[k];
                if(e.type==EV_KEY&&e.code==BTN_TOUCH)down=e.value!=0;
                if(e.type==EV_ABS){
                    if(e.code==ABS_MT_SLOT)slot=e.value;
                    if(mt&&slot!=0)continue;
                    if(mt&&e.code==ABS_MT_TRACKING_ID)down=e.value>=0;
                    if(e.code==(mt?ABS_MT_POSITION_X:ABS_X))x=e.value;
                    if(e.code==(mt?ABS_MT_POSITION_Y:ABS_Y))y=e.value;
                }
                if(e.type==EV_SYN&&e.code==SYN_REPORT){
                    if(down&&!emitted)click(float(x-ax.minimum)/(ax.maximum-ax.minimum),float(y-ay.minimum)/(ay.maximum-ay.minimum));
                    emitted=down;
                }
            }
        }
    }
    ~Touch(){if(fd>=0)close(fd);}
#else
    void poll(const Callback&){}
#endif
};
