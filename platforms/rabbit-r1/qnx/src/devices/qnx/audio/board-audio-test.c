#if !defined(R1_CAM_BUS_MODEL) || !defined(R1_SIDEKEY_TEST)
#error Only run in the isolated register model
#endif
#include "board-audio.h"
#include "amp-fixture.h"
#include "../../../../physical/pmic-fixture.h"
static _Alignas(4096) uint32_t afe[1024],top[1024],infra[1024],gpio[1024];
static _Alignas(4096) int16_t sram[4096];
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t n=fread(tree,1,sizeof tree,f);fclose(f);
    struct r1_audio_board b={.ctx=&st,.exclusive=ready,
        .amp_bus={{page,0x11007000,4096,&st,ready,tick,0},amp_pause,disable,ready},
        .afe=afe,.top=top,.infra=infra,.gpio=gpio,.sram=sram};
    struct audio_endpoint e={0};
    st.now=3000000;
    reg[10]=0x5710;reg[0x219e]=0x1213;reg[0x208c]=0x66;reg[0x221e]=0x10;
    top[0x80/4]=1;
    assert(r1_audio_bind(&b,tree,n,&e));
    gpio[0x410/4]=0x11011101;
    infra[0x94/4]=1u<<25;
    assert(r1_audio_bind(&b,tree,n,&e));
    infra[0x94/4]=0;
    afe[0]=1<<25;
    assert(r1_audio_bind(&b,tree,n,&e));
    afe[0]=0;
    assert(r1_audio_bind(&b,tree,n-1,&e));
    assert(!writes && !st.commands && !r1_audio_bind(&b,tree,n,&e));
    assert(!r1_audio_step(&b.output) && audio_send(&e,R1_TIMER,40,st.now/1000));
    assert(!r1_audio_step(&b.output) && st.commands && writes && afe[4]==3);
    assert(afe[0x40/4]==0x11221000 && afe[0x48/4]==0x11222fff);
    assert(r1_input_start(&b,1));
    assert(audio_send(&e,R1_QUIET,0,st.now/1000));
    assert(!r1_audio_step(&b.output) && !afe[4] && reg[0x208c]==0x66 && !st.disabled);
    unsigned before=writes;
    assert(r1_input_start(&b,0) && writes==before);
    gpio[0x410/4]=0x1101;
    assert(r1_input_start(&b,1) && writes==before);
    gpio[0x410/4]=0x11011101;
    assert(!r1_input_start(&b,1) && afe[4]==9 && !audio_status(&e,st.now/1000));
    int16_t samples[480];
    for(unsigned i=0;i<15;i++){
        for(int j=0;j<480;j++) sram[(480*i+j)%4096]=j%2?321:-123;
        st.now+=5000;
        afe[0x8c/4]=0x11221000+(960*(i+1))%8192;
        assert(r1_input_read(&b,samples,240)==240);
        for(int j=0;j<480;j++) assert(samples[j]==(i<12?0:j%2?321:-123));
    }
    assert(!r1_input_stop(&b) && !afe[4] && !b.retired);
    for(int j=0;j<4096;j++) assert(!sram[j]);
    assert(!r1_input_start(&b,1));
    for(int j=0;j<480;j++) samples[j]=777;
    afe[0x8c/4]=0x11221000+960;
    st.now+=20000;
    assert(r1_input_read(&b,samples,240)<0 && !b.recording && !afe[4]);
    for(int j=0;j<480;j++) assert(samples[j]==777);
    assert(!r1_input_start(&b,1));
    st.now+=30000;
    assert(r1_input_read(&b,samples,240)<0 && !b.recording && !afe[4]);
    assert(!r1_audio_end(&b.output));
    puts("PASS R1 tree, audio SRAM, clocks, codec, amplifier, recording consent, separate mic channels, timeout and sample erase");
    return 0;
}
