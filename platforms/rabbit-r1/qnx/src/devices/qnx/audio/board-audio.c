#include "board-audio.h"
#include "../../../../physical/audio-pmic.h"
#include <libfdt.h>
#include <string.h>

static uint32_t load32(volatile uint32_t *p,unsigned off){
    uint32_t v=p[off/4];
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    return v;
}
static int range(const void *t,const char *path,const char *type,uint32_t addr,uint32_t len){
    int node=fdt_path_offset(t,path),n;
    if(node<0 || (type && fdt_node_check_compatible(t,node,type))) return 0;
    const fdt32_t *v=fdt_getprop(t,node,"reg",&n);
    if(!v || n!=16 || v[0] || v[2] || fdt32_to_cpu(v[1])!=addr || fdt32_to_cpu(v[3])!=len) return 0;
    const char *status=fdt_getprop(t,node,"status",&n);
    return !status || (n==5 && !memcmp(status,"okay",5));
}
static int lease(void *ctx){
    struct r1_audio_board *b=ctx;
    if(b->retired || b->exclusive(b->ctx)!=1 ||
       (load32(b->infra,0x94)&(1u<<25)) || (load32(b->infra,0xac)&16) ||
       (load32(b->top,0x70)&0x83000000u) || (load32(b->top,0x80)&0x83)!=1 ||
       (load32(b->afe,0)&(0x06000004u|(b->recording?0x1000000u:0)))) return 0;
    /* Only validate pins owned by the route. Never rewrite a shared mux. */
    uint32_t pins=load32(b->gpio,0x410);
    /* Check all four bits of each mux, including alternate functions. */
    uint32_t mask=b->recording?0xff0f0000u:0x0000ff0fu;
    return (pins&mask)==(0x11111111u&mask);
}
static int analog(void *c,int on){
    struct r1_audio_board *b=c;
    return !lease(b) || b->recording || r1_amp_profile(&b->amp,on);
}
static int pause_route(void *ctx,unsigned us){
    struct r1_audio_board *b=ctx;
    return b->amp_bus.delay(b->amp_bus.bus.ctx,us);
}
static uint64_t board_time(void *ctx){
    struct r1_audio_board *b=ctx;
    return b->amp_bus.bus.now_us(b->amp_bus.bus.ctx);
}
static void cut(void *ctx){
    struct r1_audio_board *b=ctx;
    b->amp_bus.power_off(b->amp_bus.bus.ctx);
    b->retired=1;
}
static int afe_io(void *ctx,unsigned off,uint32_t *v,int write){
    struct r1_audio_board *b=ctx;
    if(!v || (off&3) || off>=4096 || !lease(b)) return -1;
    if(write){
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        b->afe[off/4]=*v;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
    } else *v=load32(b->afe,off);
    return 0;
}
static int page(const volatile void *p){return p && !((uintptr_t)p&4095);}
int r1_audio_bind(struct r1_audio_board *b,const void *tree,size_t n,struct audio_endpoint *e){
    if(!b || !e || b->recording || b->retired || b->output.endpoint || !b->exclusive ||
       !page(b->top) || !page(b->infra) || !page(b->gpio) || !page(b->afe) || !page(b->sram) ||
       !tree || n<sizeof(struct fdt_header) || fdt_check_full(tree,n) ||
       !range(tree,"/audio@11220000","mediatek,audio",0x11220000,4096) ||
       !range(tree,"/mt_soc_dl1_pcm@11220000","mediatek,mt_soc_pcm_dl1",0x11220000,4096) ||
       !range(tree,"/audio_sram@11221000","mediatek,audio_sram",0x11221000,0x9000) ||
       !range(tree,"/gpio@10005000",NULL,0x10005000,4096) ||
       !range(tree,"/topckgen@10000000",NULL,0x10000000,4096) ||
       !range(tree,"/infracfg_ao@10001000",NULL,0x10001000,4096) ||
       !lease(b) || load32(b->afe,0x10) || (load32(b->afe,0x2ec)&1) ||
       r1_bind_amp(&b->amp,&b->amp_bus,tree,n)) return -1;
    b->io=(struct sound){b,lease,r1_codec_write,analog,afe_io};
    b->output=(struct r1_audio_service){
        .codec={&b->io,pause_route,r1_codec_power,0,0},
        .afe={.io=&b->io,.delay_us=pause_route},.endpoint=e,
        .physical=0x11221000,.bytes=8192,.dma=b->sram,.clock_us=board_time,.cutoff=cut
    };
    return 0;
}
int r1_input_stop(struct r1_audio_board *b){
    if(!b || !b->recording || b->retired) return -1;
    struct r1_audio_service *s=&b->output;
    int failed=r1_afe_stop(&s->afe);
    if(s->codec.active==2 && r1_record_route(&s->codec,0,NULL)) failed=1;
    if(!s->afe.quarantined && lease(b)){
        volatile int16_t *p=b->sram;
        for(unsigned i=0;i<s->bytes/2;i++) p[i]=0;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
    } else failed=1;
    s->stream.mapped=NULL;
    b->recording=0;
    if(failed || s->codec.retired){cut(b);return -1;}
    return 0;
}
int r1_input_start(struct r1_audio_board *b,int consent){
    if(!b || consent!=1 || b->recording || b->retired || !b->output.endpoint) return -1;
    struct r1_audio_service *s=&b->output;
    struct pcm p;
    if(s->kind || s->failed || s->afe.running || s->afe.quarantined ||
       s->codec.active || s->codec.retired) return -1;
    b->recording=1;
    if(!lease(b) || load32(b->afe,0x10) || (load32(b->afe,0x2ec)&1)){
        b->recording=0;return -1;
    }
    __atomic_store_n(&s->endpoint->status,0,__ATOMIC_RELEASE);
    if(r1_pcm_prepare(&b->io,&p,s->physical,s->bytes,48000,1) ||
       r1_stream_bind(&b->io,&s->stream,&p,b->sram,s->bytes,0) ||
       r1_record_route(&s->codec,1,r1_codec_trim) || r1_afe_start(&s->afe,&s->stream)){
        (void)r1_input_stop(b);
        return -1;
    }
    s->stream.last_us=b->progress=board_time(b);
    if(!b->progress || b->progress==UINT64_MAX){(void)r1_input_stop(b);return -1;}
    return 0;
}
int r1_input_read(struct r1_audio_board *b,int16_t *out,unsigned frames){
    if(!b || !b->recording || b->retired) return -1;
    uint64_t now=board_time(b);
    /* A cursor change after the deadline must not copy late microphone
     * samples into the client, even if the ring has not wrapped. */
    if(now<b->progress || now-b->progress>=20000){
        (void)r1_input_stop(b);
        return -1;
    }
    int n=r1_stream_pump(&b->io,&b->output.stream,out,frames,now);
    if(n<0){
        (void)r1_input_stop(b);
        return -1;
    }
    if(n) b->progress=now;
    return n;
}
