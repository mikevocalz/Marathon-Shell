#include "service.h"
#include <string.h>

/* 48 kHz mono. Two short sine notes with 5 ms attack and release.
 * Scale in software to avoid cycling the power amp as the wheel turns. */
static int16_t note(unsigned pos,unsigned volume){
    static const int16_t sine[32]={
        0,799,1567,2276,2896,3405,3784,4017,4096,4017,3784,3405,2896,2276,1567,799,
        0,-799,-1567,-2276,-2896,-3405,-3784,-4017,-4096,-4017,-3784,-3405,-2896,-2276,-1567,-799
    };
    unsigned second=pos>=9600;
    if(second) pos-=9600;
    if(pos>=7200) return 0;
    unsigned env=pos<240?pos:pos>6960?7200-pos:240;
    unsigned phase=(pos*(second?880u:660u)/1500u)%32;
    return (int16_t)((int32_t)sine[phase]*(int)env*(int)volume/24000);
}
/* App sound waiting now, then silence. Returns the frames of sound. */
static unsigned fill_app(struct r1_audio_service *s,int16_t *out,unsigned n){
    unsigned ready=pcm_peek(s->app,out,n);
    for(unsigned i=0;i<ready;i++) out[i]=(int16_t)((int32_t)out[i]*(int)s->volume/100);
    memset(out+ready,0,(n-ready)*sizeof(*out));
    return ready;
}
static void fill(struct r1_audio_service *s,int16_t *out,unsigned n,uint64_t start){
    for(unsigned i=0;i<n;i++){
        uint64_t at=start+i;
        out[i]=(s->kind==R1_PREVIEW && at>=16800)?0:note((unsigned)(at%48000),s->volume);
    }
}
static int stop(struct r1_audio_service *s){
    int rc=0;
    if(s->codec.active==1 && r1_speaker(s->codec.io,0)) rc=-1;
    if(r1_afe_stop(&s->afe)) rc=-1;
    if(!s->afe.quarantined && s->codec.active==1 && r1_lineout(&s->codec,0)) rc=-1;
    if(rc || s->codec.retired) s->cutoff(s->codec.io->ctx);
    s->stream.mapped=NULL;
    s->kind=0;
    return rc;
}
static int begin(struct r1_audio_service *s,unsigned kind,unsigned pct){
    struct pcm p;
    struct sound *io=s->codec.io;
    if(!s->dma || s->bytes!=8192 || s->codec.active || s->codec.retired ||
       s->afe.running || s->afe.quarantined || !io->owned || io->owned(io->ctx)!=1 ||
       r1_pcm_prepare(io,&p,s->physical,s->bytes,48000,0) ||
       r1_stream_bind(io,&s->stream,&p,s->dma,s->bytes,0)) return -1;
    s->volume=pct;s->kind=kind;s->played=0;s->starved=0;
    /* Binding left the ring silent. App sound that waited through a pause is old. */
    if(kind==R1_STREAM) pcm_flush(s->app);
    else fill(s,s->dma,s->bytes/2,0);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if(r1_afe_start(&s->afe,&s->stream)) return -1;
    s->stream.last_us=s->last_progress=s->clock_us(io->ctx);
    return !s->last_progress || r1_lineout(&s->codec,1) ? -1:0;
}
static int tick(struct r1_audio_service *s,uint64_t now){
    unsigned capacity=s->bytes/2;
    int16_t next[2048];
    unsigned last=s->stream.ring.last;
    unsigned ready=0;
    if(s->kind==R1_STREAM) ready=fill_app(s,next,2048);
    else fill(s,next,2048,s->played+capacity);
    int n=r1_stream_pump(s->codec.io,&s->stream,next,2048,now);
    if(n<0 || now<s->last_progress || now-s->last_progress>=40000) return -1;
    if(s->stream.ring.last!=last) s->last_progress=now;
    s->played+=(unsigned)n;
    if(s->kind==R1_STREAM){
        pcm_consume(s->app,ready<(unsigned)n?ready:(unsigned)n);
        /* An app that stopped sending without a request, such as one that
         * crashed, must not hold the amplifier on. */
        if(ready) s->starved=0;
        else if(!s->starved) s->starved=now;
        else if(now-s->starved>=2000000) return stop(s);
        return 0;
    }
    /* The fetch pointer leads the speaker by 96 frames. Limit an
     * unattended timer even if the shell disappears. */
    if(s->played>=(s->kind==R1_PREVIEW?16896u:48000u*30u)) return stop(s);
    return 0;
}
int r1_audio_step(struct r1_audio_service *s){
    if(!s || !s->endpoint || !s->codec.io || !s->clock_us || !s->cutoff ||
       s->afe.io!=s->codec.io || !s->afe.delay_us || s->failed) return -1;
    uint64_t now=s->clock_us(s->codec.io->ctx),ms=now/1000;
    uint64_t req=__atomic_load_n(&s->endpoint->request,__ATOMIC_ACQUIRE);
    /* Readiness also expires while idle. A lease can be revoked between
     * two playback requests, including while the worker is asleep. */
    if(!ms || now==UINT64_MAX || !s->codec.io->owned ||
       s->codec.io->owned(s->codec.io->ctx)!=1) goto failed;
    if(req!=s->seen){
        s->seen=req;
        unsigned kind=(req>>8)&3,vol=req&255;
        if((kind==R1_STREAM && !s->app) || vol>100 || !vol || (req>>16)>ms || ms-(req>>16)>500) kind=0;
        /* A new level for sound that is already playing leaves the ring alone. */
        if(kind==R1_STREAM && s->kind==R1_STREAM){
            s->volume=vol;
            if(tick(s,now)) goto failed;
        }else{
            if(s->kind && stop(s)) goto failed;
            if(kind && begin(s,kind,vol)) goto failed;
        }
    }else if(s->kind && tick(s,now)) goto failed;
    __atomic_store_n(&s->endpoint->status,(ms<<8)|(s->kind?R1_PLAYING:R1_READY),__ATOMIC_RELEASE);
    return 0;
failed:
    if(s->kind) (void)stop(s);
    s->failed=1;
    __atomic_store_n(&s->endpoint->status,(ms<<8)|R1_FAILED,__ATOMIC_RELEASE);
    return -1;
}
int r1_audio_end(struct r1_audio_service *s){
    if(!s || !s->endpoint) return -1;
    __atomic_store_n(&s->endpoint->status,0,__ATOMIC_RELEASE);
    return s->failed?-1:s->kind?stop(s):0;
}
