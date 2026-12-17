#ifndef MARATHON_RTC_H
#define MARATHON_RTC_H
#include <stdint.h>
/* MT6357 registers in the Rabbit kernel, rtc-mt6358.c, epoch 1968.
 * Only read UTC. Reject a sample crossing a second, impossible dates
 * and a battery-reset default. No clock or PMIC register writes. */
static int64_t rtc_seconds(const int *p) {
  int sec=p[0]&63,min=p[1]&63,h=p[2]&31,d=p[3]&31,m=p[4]&15,y=1968+(p[5]&127);
  if(y<2026 || y>2095 || sec!=(p[6]&63) || sec>59 || min>59 || h>23 || !m || m>12 || !d)return 0;
  const int days[]={31,28+(y%4==0),31,30,31,30,31,31,30,31,30,31};
  if(d>days[m-1])return 0;
  int n=d-1;
  for(int i=1970;i<y;i++)n+=365+(i%4==0);
  for(int i=1;i<m;i++)n+=days[i-1];
  return (int64_t)n*86400+h*3600+min*60+sec;
}
#endif
