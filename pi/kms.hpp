#pragma once
#ifdef USE_DRM
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <sys/mman.h>
#include <poll.h>
#include <memory>
#endif
// Frame contents are composed in normal RAM. Only changed spans go to the
// write-combined scanout buffer. The back buffer is one change set behind.
struct Damage {
 int lo[H],hi[H];
 Damage(){reset();}
 void reset(){std::fill_n(lo,H,W);std::fill_n(hi,H,0);}
 void mark(int x,int y,int w,int h){
    int l=std::max(0,x),r=std::min(W,x+w);
    if(l>=r)return;
    for(int k=std::max(0,y);k<std::min(H,y+h);++k){lo[k]=std::min(lo[k],l);hi[k]=std::max(hi[k],r);}
 }
 void full(){mark(0,0,W,H);}
} damage;
struct Display {
 SDL_Surface* canvas=nullptr;
 SDL_Window* window=nullptr;
 SDL_Renderer* output=nullptr;
 SDL_Texture* image=nullptr;
 bool direct=false,synced=false;
 Damage old;
#ifdef USE_DRM
 struct Buffer { uint32_t handle=0,id=0,pitch=0;uint64_t size=0;uint8_t*addr=nullptr; } buf[2];
 int fd=-1,front=0;
 uint32_t crtc=0,connector=0;
 drmModeModeInfo mode{};
 drmModeCrtc* saved=nullptr;
 bool pending=false;
 static void flipped(int,unsigned,unsigned,unsigned,void* p){static_cast<Display*>(p)->pending=false;}
 bool allocate(Buffer &b){
    drm_mode_create_dumb d{};d.width=W;d.height=H;d.bpp=32;
    if(drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d))return false;
    b.handle=d.handle;b.size=d.size;b.pitch=d.pitch;
    if(drmModeAddFB(fd,W,H,24,32,d.pitch,d.handle,&b.id))return false;
    drm_mode_map_dumb map{};map.handle=d.handle;
    if(drmIoctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&map))return false;
    void* p=mmap(nullptr,d.size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,map.offset);
    if(p==MAP_FAILED)return false;
    b.addr=static_cast<uint8_t*>(p);return true;
 }
 void release(){
    if(fd<0)return;
    if(direct&&saved&&saved->mode_valid)
        drmModeSetCrtc(fd,crtc,saved->buffer_id,saved->x,saved->y,&connector,1,&saved->mode);
    if(saved)drmModeFreeCrtc(saved);
    saved=nullptr;
    for(auto &b:buf){
        if(b.addr)munmap(b.addr,b.size);
        if(b.id)drmModeRmFB(fd,b.id);
        if(b.handle){drm_mode_destroy_dumb d{};d.handle=b.handle;drmIoctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);}
        b=Buffer{};
    }
    close(fd);fd=-1;direct=false;
 }
 bool connect(int number){
    std::string path="/dev/dri/card"+std::to_string(number);
    fd=open(path.c_str(),O_RDWR|O_CLOEXEC);if(fd<0)return false;
    if(!drmIsMaster(fd)&&drmSetMaster(fd))return false;
    std::unique_ptr<drmModeRes,decltype(&drmModeFreeResources)> res(drmModeGetResources(fd),drmModeFreeResources);
    if(!res)return false;
    for(int i=0;i<res->count_connectors;i++){
        std::unique_ptr<drmModeConnector,decltype(&drmModeFreeConnector)> c(drmModeGetConnector(fd,res->connectors[i]),drmModeFreeConnector);
        if(!c||c->connection!=DRM_MODE_CONNECTED||c->connector_type!=DRM_MODE_CONNECTOR_HDMIA)continue;
        int choice=-1,best=999;
        for(int j=0;j<c->count_modes;j++){
            auto &m=c->modes[j];if(m.hdisplay!=W||m.vdisplay!=H||(m.flags&DRM_MODE_FLAG_INTERLACE))continue;
            int err=abs(int(m.vrefresh)-60);
            if(err<best){choice=j;best=err;}
        }
        if(choice<0)continue;
        crtc=0;
        for(int k=-1;k<c->count_encoders&&!crtc;k++){
            uint32_t id=k<0?c->encoder_id:c->encoders[k];if(!id)continue;
            auto enc=drmModeGetEncoder(fd,id);if(!enc)continue;
            crtc=enc->crtc_id;
            if(!crtc)for(int n=0;n<res->count_crtcs;n++)if(enc->possible_crtcs&(1u<<n)){crtc=res->crtcs[n];break;}
            drmModeFreeEncoder(enc);
        }
        if(!crtc)continue;
        connector=c->connector_id;mode=c->modes[choice];saved=drmModeGetCrtc(fd,crtc);
        if(!allocate(buf[0])||!allocate(buf[1]))return false;
        memset(buf[0].addr,0,buf[0].size);
        if(drmModeSetCrtc(fd,crtc,buf[0].id,0,0,&connector,1,&mode))return false;
        fprintf(stderr,"DISPLAY %dx%d @%u renderer=drm-damage %s\n",W,H,mode.vrefresh,path.c_str());
        direct=true;synced=true;old.full();return true;
    }
    return false;
 }
 void flip(){
    auto& b=buf[1-front];
    for(int y=0;y<H;y++){
        int l=std::min(damage.lo[y],old.lo[y]),r=std::max(damage.hi[y],old.hi[y]);
        if(l<r)memcpy(b.addr+y*b.pitch+l*4,(uint8_t*)canvas->pixels+y*canvas->pitch+l*4,(r-l)*4);
    }
    old=damage;
    pending=true;
    if(drmModePageFlip(fd,crtc,b.id,DRM_MODE_PAGE_FLIP_EVENT,this))throw std::runtime_error("DRM page flip");
    drmEventContext ctx{};ctx.version=2;ctx.page_flip_handler=flipped;
    while(pending){
        pollfd p{fd,POLLIN,0};int result=poll(&p,1,250);
        if(result<0&&errno==EINTR)continue;
        if(result<=0||!(p.revents&POLLIN)||drmHandleEvent(fd,&ctx))throw std::runtime_error("DRM flip timeout");
    }
    front=1-front;
 }
 ~Display(){release();}
#endif
 void init(bool test){
    canvas=SDL_CreateRGBSurfaceWithFormat(0,W,H,32,SDL_PIXELFORMAT_ARGB8888);
    if(!canvas||!(ren=SDL_CreateSoftwareRenderer(canvas)))throw std::runtime_error(SDL_GetError());
    if(test)return;
#ifdef USE_DRM
    if(!getenv("METER_SDL")&&access("/run/audiometer/use-sdl",F_OK)){
        for(int i=0;i<4;i++){if(connect(i))return;release();}
    }
#endif
    if(SDL_InitSubSystem(SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
    window=SDL_CreateWindow("Meter",0,0,W,H,SDL_WINDOW_FULLSCREEN_DESKTOP);
    if(!window)throw std::runtime_error(SDL_GetError());
    output=SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    if(!output)output=SDL_CreateRenderer(window,-1,0);
    if(!output)throw std::runtime_error(SDL_GetError());
    image=SDL_CreateTexture(output,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,W,H);
    if(!image)throw std::runtime_error(SDL_GetError());
    SDL_RendererInfo info{};SDL_GetRendererInfo(output,&info);
    synced=(info.flags&SDL_RENDERER_PRESENTVSYNC)!=0;
    SDL_DisplayMode dm{};SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window),&dm);
    fprintf(stderr,"DISPLAY %dx%d @%d renderer=SDL-%s\n",dm.w,dm.h,dm.refresh_rate,info.name);
    SDL_ShowCursor(0);
 }
 void present(){
    SDL_RenderFlush(ren);
#ifdef USE_DRM
    if(direct){flip();damage.reset();return;}
#endif
    if(output){
        if(SDL_UpdateTexture(image,nullptr,canvas->pixels,canvas->pitch)||SDL_RenderCopy(output,image,nullptr,nullptr))throw std::runtime_error(SDL_GetError());
        SDL_RenderPresent(output);
    }
    damage.reset();
 }
};
