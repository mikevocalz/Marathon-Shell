#if !defined(R1_INPUT_TEST) || !defined(R1_GADGET_APPS) || defined(R1_PHYSICAL)
#error Use only with the isolated panel and system call fixtures
#endif
static void box(int x,int y,int w,int h,unsigned color){
    (void)x;(void)y;(void)w;(void)h;(void)color;
}
#define main legacy_input_checks
#include "board-input-test.c"
#undef main
static void touch_at(int x,int y){
    send_point(x,y);
    send_point(-1,0);
    run(120);
}
static void refresh_frame(void){
    SEND(mb->ready,READ(mb->ready)+1);
    run(100);
}
int main(void){
    static struct bridge simulated;
    mb=&simulated;
    (void)debug_log;
    refresh_frame();
    run(160);
    wheel_step=1;run(20);
    assert(mb->writer && mb->q[0].kind==3 && mb->q[0].x==1);
    press(1300);
    assert(nav.dialog==R1_CHOOSE && !shutdowns && !restarts);
    touch_at(240,550);
    assert(!nav.dialog);
    for(unsigned off=0;off<=1;off++){
        refresh_frame();
        SEND(mb->showPower,1);
        run(50);
        assert(nav.dialog==R1_CHOOSE && !READ(mb->showPower));
        touch_at(off?340:110,202);
        assert(nav.dialog==R1_VERIFY && nav.requested==(off?R1_OFF:R1_REBOOT));
        touch_at(240,550);
        assert(!nav.dialog && !shutdowns && !restarts);
    }
    refresh_frame();
    SEND(mb->showPower,1);
    run(50);
    touch_at(110,202);
    touch_at(200,438);
    assert(nav.dialog==R1_DELAY && !restarts);
    wheel_step=1;run(20);
    assert(!nav.dialog && !restarts && !shutdowns);
    puts("PASS Marathon wheel, side hold, Settings power request, restart and power-off confirmation, Cancel and delay cancellation");
    return 0;
}
