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
    // Inject the same contact packets the CST328 supplies to the Qt bridge.
    // Movement on the lift packet is significant even if there was no move.
    unsigned at = READ(mb->writer);
    send_point(86,410);
    panel_event = (struct r1_touch){.count=1,.points={{202,410,1,1,0}}};
    injected=1; run(10);
    assert(READ(mb->writer)==at+3 && mb->q[at].kind==1 &&
           mb->q[at+1].kind==1 && mb->q[at+1].x==202 && mb->q[at+2].kind==2);
    at=READ(mb->writer);
    send_point(100,410);
    panel_event=(struct r1_touch){.count=2,.points={{100,410,1,1,1},{225,410,1,2,1}}};
    injected=1; run(10);
    send_point(225,410);
    send_point(-1,0);
    assert(READ(mb->writer)==at+2 && mb->q[at+1].kind==4);
    at=READ(mb->writer);
    send_point(100,410);
    panel_event=(struct r1_touch){.count=1,.points={{100,410,1,2,0}}};
    injected=1; run(10);
    assert(READ(mb->writer)==at+2 && mb->q[at+1].kind==4);
    at=READ(mb->writer);
    touch_at(113,405);
    assert(READ(mb->writer)==at+2 && mb->q[at].kind==1 && mb->q[at+1].kind==2);
    puts("PASS touch release position, multi-touch, changed finger, next clean tap");
    SEND(mb->reader,READ(mb->writer));
    at = READ(mb->writer);
    send_point(113,405);
    for(int i=0; i<80; ++i) send_point(i%2 ? 116 : 154,405);
    send_point(-1,0);
    assert(READ(mb->writer)-at==63 && mb->q[(at+62)%64].kind==4);
    SEND(mb->reader,READ(mb->writer));
    touch_at(115,408);
    assert(mb->q[(at+63)%64].kind==1 && mb->q[at%64].kind==2);
    SEND(mb->reader,READ(mb->writer));
    puts("PASS saturated input queue cancels held key and recovers");
    press(1300);
    assert(nav.dialog==R1_CHOOSE && !shutdowns && !restarts);
    touch_at(240,550);
    assert(!nav.dialog);
    // A failed sensor read must not look like tapping Cancel. Require a
    // clean lift before trying again. Never infer a tap from the error.
    refresh_frame();
    SEND(mb->showPower,1);
    run(50);
    send_point(125,209);
    injected=-1;
    run(10);
    assert(nav.dialog==R1_CHOOSE && nav.blocked && !nav.down && !nav.requested);
    send_point(125,209);
    send_point(-1,0);
    assert(nav.dialog==R1_CHOOSE && !nav.blocked);
    touch_at(125,209);
    assert(nav.dialog==R1_VERIFY && nav.requested==R1_REBOOT);
    // A spurious trailing interrupt must not dismiss a valid selection.
    injected=-1;
    run(10);
    assert(nav.dialog==R1_VERIFY && nav.blocked && !nav.down);
    send_point(240,437);
    send_point(-1,0);
    assert(nav.dialog==R1_VERIFY && !nav.blocked && !restarts);
    touch_at(240,550);
    assert(!nav.dialog && !shutdowns && !restarts);
    // The Power menu used to give up when an in-bounds tap straddled
    // the inactivity deadline. The confirmation must still time out.
    refresh_frame();
    SEND(mb->showPower,1);
    run(50);
    nav.deadline=now+15;
    send_point(124,207);
    send_point(-1,0);
    assert(nav.dialog==R1_VERIFY && nav.requested==R1_REBOOT);
    run(10050);
    assert(!nav.dialog && !shutdowns && !restarts);
    puts("PASS Settings power sensor fault, lift barrier, deadline tap and confirmation timeout");
    // A corrupt report on the destructive button or during the delay
    // must disarm the operation, even if the next report is a clean up.
    for(int delay=0; delay<=1; ++delay){
        refresh_frame();
        SEND(mb->showPower,1);
        run(50);
        touch_at(125,209);
        send_point(240,437);
        if(delay) send_point(-1,0);
        assert(nav.dialog==(delay?R1_DELAY:R1_VERIFY));
        injected=-1;
        run(10);
        assert(!nav.dialog && !nav.requested && nav.blocked);
        send_point(-1,0);
        run(3600);
        assert(!nav.blocked && !restarts && !shutdowns);
    }
    puts("PASS confirmation and countdown abort on sensor faults");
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
    // A short press can drift a few millimetres within the wide Restart
    // choice before its up report. This step only opens confirmation.
    refresh_frame();
    SEND(mb->showPower,1);
    run(50);
    send_point(110,202);
    send_point(129,211);
    send_point(-1,0);
    assert(nav.dialog==R1_VERIFY && nav.requested==R1_REBOOT && !restarts);
    // Do not extend the same tolerance to the destructive second step.
    send_point(230,435);
    send_point(249,444);
    send_point(-1,0);
    run(100);
    assert(nav.dialog==R1_VERIFY && !restarts);
    touch_at(240,550);
    assert(!nav.dialog && !restarts);

    refresh_frame();
    SEND(mb->showPower,1);
    run(50);
    send_point(128,210);
    send_point(246,210);
    send_point(128,210);
    send_point(-1,0);
    assert(nav.dialog==R1_CHOOSE && !nav.requested);
    touch_at(128,210);
    assert(nav.dialog==R1_VERIFY && !restarts);
    touch_at(240,438);
    assert(nav.dialog==R1_DELAY && !restarts);
    run(3100);
    assert(!restarts);
    run(450);
    assert(restarts==1 && !shutdowns);
    run(500);
    assert(restarts==1);
    puts("PASS Restart small movement, bounds, strict confirmation, cancellation and single reset call");
    puts("PASS Marathon wheel, side hold, Settings power request, restart and power-off confirmation, Cancel and delay cancellation");
    return 0;
}
