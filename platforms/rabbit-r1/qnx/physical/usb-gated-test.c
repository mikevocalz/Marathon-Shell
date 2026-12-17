#include <stdlib.h>
int r1_model_clock(void){return 0;}
unsigned r1_model_read(unsigned a,unsigned b){(void)a;(void)b;abort();}
void r1_model_write(unsigned a,unsigned b,unsigned c){(void)a;(void)b;(void)c;abort();}
