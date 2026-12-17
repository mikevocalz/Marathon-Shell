#include "bridge.h"
static struct bridge *mb;
static unsigned last_frame;
static uint64_t last_ms;
static int active(uint64_t ms){
 if(!mb)mb=connect_panel(0);
 if(!mb || !READ(mb->ready))return 0;
 if(last_frame!=READ(mb->ready)){last_frame=READ(mb->ready);last_ms=ms;}
 return ms-last_ms<3000;
}
static void queue_cmd(int kind,int x,int y){
 unsigned w=READ(mb->writer);
 if(w-READ(mb->reader)>=64)return;
 mb->q[w%64]=(struct command){kind,x,y};SEND(mb->writer,w+1);
}
static void debug_log(void){
 FILE *f=fopen("/dev/shmem/marlog","r");if(!f)return;
 char s[46];int y=26;box(0,0,480,640,0x06121f);
 while(y<640 && fgets(s,sizeof s,f)){
  s[strcspn(s,"\r\n")]=0;word(10,y,16,0xffffff,s);y+=21;
 }
 fclose(f);
}
