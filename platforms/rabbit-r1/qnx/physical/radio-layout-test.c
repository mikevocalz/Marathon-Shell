/* Execute the board loader allocation logic on a local, disposable DT copy. */
#include <libfdt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#define FB_BASE 0x7efe0000ULL
#include "checks.h"
/* Keep the framebuffer API unavailable. Normal placement must stay silent. */
static _Alignas(8) unsigned char local[262144],input[262144];
#include "private-test.h"
int main(int argc,char **argv){
    if(argc!=3) return 1;
    FILE *fp=fopen(argv[1],"rb");if(!fp)return 2;
    size_t size=fread(input,1,sizeof input,fp);fclose(fp);
    if(fdt_check_full(input,size) || fdt_open_into(input,local,sizeof local))return 3;
    struct placement chosen[16]={0};
    uint64_t v[23]={0x40080000,0x47880000,size,1,0,13000000,1,1,1};
    int result=plan(input,v,chosen);
    if(result || v[15]!=6 || !model(input,chosen) || fdt_pack(local)) {
        fprintf(stderr,"loader model rejected map %d, requests %llu\n",result,(unsigned long long)v[15]);
        return 4;
    }
    fp=fopen(argv[2],"wb");if(!fp)return 5;
    if(fwrite(local,1,fdt_totalsize(local),fp)!=fdt_totalsize(local) || fclose(fp))return 6;
    puts("PASS board loader placed all six requests, retained fixed reservations and verified image spans");
}
