#include "heartbeat.h"
#include "panel-handoff.h"
#include <screen/screen.h>
#include <errno.h>
static volatile uint32_t *fb;
static void diagnostic(int line){
    int error=errno; char buf[96];unsigned row=1;
    fprintf(stderr,"line %d errno %d\n",line,error);
    snprintf(buf,sizeof buf,"SCREEN L%d ERR %d",line,error);
    if(!fb)return;
    band(fb,0,buf,0xff2222ab);
    for(int i=0;i<3;i++){
        FILE *f=fopen(i==0?"/dev/shmem/app":i==1?"/dev/shmem/wlog":"/dev/shmem/slog","r");
        if(f){while(row<15 && fgets(buf,33,f)) {buf[strcspn(buf,"\r\n")]=0;band(fb,row++,buf,0xff262015);} fclose(f);}
    }
}
#define TRY(call) do{if((call)!=0){diagnostic(__LINE__);return 1;}}while(0)
static int mirror(void){
    screen_context_t ctx;
    screen_display_t disp;
    screen_pixmap_t pix;
    screen_buffer_t buf;
    int size[2]={0},fmt=SCREEN_FORMAT_RGBA8888,usage=SCREEN_USAGE_READ|SCREEN_USAGE_NATIVE;
    TRY(screen_create_context(&ctx,SCREEN_DISPLAY_MANAGER_CONTEXT));
    int count=0;TRY(screen_get_context_property_iv(ctx,SCREEN_PROPERTY_DISPLAY_COUNT,&count));if(count!=1){diagnostic(__LINE__);return 1;}
    TRY(screen_get_context_property_pv(ctx,SCREEN_PROPERTY_DISPLAYS,(void**)&disp));
    TRY(screen_get_display_property_iv(disp,SCREEN_PROPERTY_SIZE,size));
    if(size[0]!=480||size[1]!=640){char msg[64];snprintf(msg,64,"DISPLAY %d X %d",size[0],size[1]);band(fb,1,msg,0xff2222ab);return 1;}
    TRY(screen_create_pixmap(&pix,ctx));
    TRY(screen_set_pixmap_property_iv(pix,SCREEN_PROPERTY_USAGE,&usage));
    TRY(screen_set_pixmap_property_iv(pix,SCREEN_PROPERTY_FORMAT,&fmt));
    TRY(screen_set_pixmap_property_iv(pix,SCREEN_PROPERTY_BUFFER_SIZE,size));
    TRY(screen_create_pixmap_buffer(pix));
    TRY(screen_get_pixmap_property_pv(pix,SCREEN_PROPERTY_RENDER_BUFFERS,(void**)&buf));
    void *pixels=NULL;int stride=0;
    TRY(screen_get_buffer_property_pv(buf,SCREEN_PROPERTY_POINTER,&pixels));
    TRY(screen_get_buffer_property_iv(buf,SCREEN_PROPERTY_STRIDE,&stride));
    if(!pixels||stride<1920||stride>16384)return 1;
    for(;;){
        TRY(screen_read_display(disp,buf,0,NULL,0));
        for(int y=0;y<640;y++){
            const uint32_t *src=(const uint32_t*)((unsigned char*)pixels+stride*y);
            for(int x=0;x<480;x++){uint32_t c=src[x];fb[y*480+x]=0xff000000|((c&255)<<16)|(c&0xff00)|((c>>16)&255);}
        }
        if(fb[0]&0xffffff) {
            static int handed_off;
            if (!handed_off) {
                handed_off = 1;
                (void)r1_panel_handoff(FB_BASE);
            }
            on_frame();
        }
        r1_wait_for_post();
    }
}
static unsigned copied_frame;
#include "dashboard.h"
/* This surface owns Home, tiles and the keyboard. Register it with the
 * existing Screen manager as the launcher so it does not place a second,
 * non-interactive task switcher handle above Marathon's bottom row. */
static void r1_register_launcher(screen_context_t ctx, screen_window_t window) {
    static const char request[] = "can_close=N=Launcher=Y";
    const int type = SCREEN_EVENT_MANAGER;
    screen_display_t display = NULL;
    screen_event_t event = NULL;
    if (screen_get_window_property_pv(window, SCREEN_PROPERTY_DISPLAY, (void **)&display) ||
        !display || screen_create_event(&event)) return;
    if (screen_set_event_property_iv(event, SCREEN_PROPERTY_TYPE, &type) ||
        screen_set_event_property_pv(event, SCREEN_PROPERTY_WINDOW, (void **)&window) ||
        screen_set_event_property_cv(event, SCREEN_PROPERTY_USER_DATA, sizeof request - 1, request) ||
        screen_inject_event(display, event) || screen_flush_context(ctx, 0))
        fprintf(stderr, "Screen launcher registration failed: %d\n", errno);
    screen_destroy_event(event);
}

static int panel(void){
    if(setup())return 2;
    struct r1_nav nav={0};
    screen_event_t event;
    TRY(screen_create_event(&event));
    usleep(500000);fprintf(stderr,"panel start\n");
    screen_context_t ctx;
    screen_window_t w;
    int usage=SCREEN_USAGE_WRITE|SCREEN_USAGE_NATIVE,fmt=SCREEN_FORMAT_RGBA8888,size[]={480,640},visible=1;
    TRY(screen_create_context(&ctx,SCREEN_APPLICATION_CONTEXT));
    TRY(screen_create_window(&w,ctx));
    TRY(screen_set_window_property_cv(w,SCREEN_PROPERTY_ID_STRING,6,"System"));
    TRY(screen_set_window_property_iv(w,SCREEN_PROPERTY_USAGE,&usage));
    TRY(screen_set_window_property_iv(w,SCREEN_PROPERTY_FORMAT,&fmt));
    TRY(screen_set_window_property_iv(w,SCREEN_PROPERTY_SIZE,size));
    TRY(screen_set_window_property_iv(w,SCREEN_PROPERTY_BUFFER_SIZE,size));
    TRY(screen_create_window_buffers(w,2));
    TRY(screen_set_window_property_iv(w,SCREEN_PROPERTY_VISIBLE,&visible));
    for(unsigned j=0;;j++){
        screen_buffer_t buffers[2];
        uint32_t *p=NULL;int stride=0;
        TRY(screen_get_window_property_pv(w,SCREEN_PROPERTY_RENDER_BUFFERS,(void**)buffers));
        TRY(screen_get_buffer_property_pv(buffers[0],SCREEN_PROPERTY_POINTER,(void**)&p));
        TRY(screen_get_buffer_property_iv(buffers[0],SCREEN_PROPERTY_STRIDE,&stride));
        if(!p||stride<1920||stride>16384)return 1;
        dashboard(&nav);
        for(int y=0;y<640;y++)memcpy((char*)p+stride*y,canvas[y],1920);
        int rect[]={0,0,480,640};
        TRY(screen_post_window(w,buffers[0],1,rect,0));
        on_frame();
        if(j==0){
            r1_register_launcher(ctx, w);
            int ready=shm_open("/marathon-display-ready",O_CREAT|O_RDWR,0600);
            if(ready>=0)close(ready);
        }
        /* Continue sampling input while idle. Only the frame copied under
         * the bridge lock counts as displayed. active() also observes posts. */
        const int polls=mb && copied_frame && !nav.dialog ? 400 : 125;
        for(int poll=0;poll<polls;poll++){
            if (buttons(&nav)) break;
            if (mb && READ(mb->ready)!=copied_frame) break;
            TRY(screen_get_event(ctx,event,2000000));
        }
    }
}
