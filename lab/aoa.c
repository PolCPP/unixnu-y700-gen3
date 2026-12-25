// aoa.c - a USB keyboard and touch screen for the tablet's Android (Android Open Accessory 2 HID), no USB debugging needed.
// aoa info | aoa key USAGE[+MODS] ... | aoa tap X Y | swipe X Y X2 Y2 MS | hold consumer-usage ms | type TEXT ; X, Y from 0 to 1 of the picture as shown upright
#include <libusb-1.0/libusb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static libusb_device_handle *h;
static int out(int req,int val,int idx,const void*d,int n){ int r=libusb_control_transfer(h,0x40,req,val,idx,(unsigned char*)d,n,1000); if(r<0) fprintf(stderr,"req %d: %s\n",req,libusb_error_name(r)); return r; }
static const unsigned char kbd[]={0x05,1,0x09,6,0xa1,1,0x05,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,0x95,6,0x75,8,0x15,0,0x26,0xff,0,0x05,7,0x19,0,0x29,0xff,0x81,0,0xc0};
static const unsigned char con[]={0x05,0x0c,0x09,1,0xa1,1,0x15,0,0x26,0xff,3,0x19,0,0x2a,0xff,3,0x75,16,0x95,1,0x81,0,0xc0};
static const unsigned char tch[]={0x05,0x0d,0x09,4,0xa1,1,0x09,0x22,0xa1,2,0x09,0x42,0x15,0,0x25,1,0x75,1,0x95,1,0x81,2,0x09,0x32,0x81,2,0x95,6,0x81,3,0x05,1,0x26,0xff,0x7f,0x75,16,0x95,1,0x09,0x30,0x81,2,0x09,0x31,0x81,2,0xc0,0xc0};
static void reg(int id,const unsigned char*d,int n){ out(54,id,n,0,0); out(56,id,0,d,n); }
static void key(int u,int m){ unsigned char r[8]={m,0,u}; out(57,1,0,r,8); usleep(30000); memset(r,0,8); out(57,1,0,r,8); usleep(60000); }
static void touch(double x,double y,int on){ int X=x*32767,Y=y*32767; unsigned char r[5]={on?3:0,X,X>>8,Y,Y>>8}; out(57,3,0,r,5); }
int main(int c,char**v){
  libusb_init(0); h=libusb_open_device_with_vid_pid(0,6127,32470); if(!h){puts("no device");return 1;}
  unsigned char p[2]={0}; int r=libusb_control_transfer(h,0xc0,51,0,0,p,2,1000);
  if(c<2||!strcmp(v[1],"info")){ printf("accessory protocol %d (%s)\n",p[0]|p[1]<<8,r<0?libusb_error_name(r):"ok"); return 0; }
  reg(1,kbd,sizeof kbd); reg(2,con,sizeof con); reg(3,tch,sizeof tch); usleep(900000);
  for(int i=1;i<c;i++){
    if(!strcmp(v[i],"key")){ int u=strtol(v[++i],0,0),m=0; char*q=strchr(v[i],'+'); if(q)m=strtol(q+1,0,0); key(u,m); }
    else if(!strcmp(v[i],"wait")) usleep(atoi(v[++i])*1000);
    else if(!strcmp(v[i],"tap")){ double x=atof(v[i+1]),y=atof(v[i+2]); i+=2; touch(x,y,1); usleep(60000); touch(x,y,0); usleep(100000); }
    else if(!strcmp(v[i],"swipe")){ double x=atof(v[i+1]),y=atof(v[i+2]),a=atof(v[i+3]),b=atof(v[i+4]); int ms=atoi(v[i+5]); i+=5; int n=ms/12+1; for(int k=0;k<=n;k++){touch(x+(a-x)*k/n,y+(b-y)*k/n,1);usleep(12000);} touch(a,b,0); usleep(100000); }
    else if(!strcmp(v[i],"con")){ int u=strtol(v[i+1],0,0),ms=atoi(v[i+2]); i+=2; unsigned char q[2]={u,u>>8}; out(57,2,0,q,2); usleep(ms*1000); q[0]=q[1]=0; out(57,2,0,q,2); usleep(80000); }
    else if(!strcmp(v[i],"type")){ for(char*t=v[++i];*t;t++){ int u=0,m=0; if(*t>='a'&&*t<='z')u=4+*t-'a'; else if(*t>='A'&&*t<='Z'){u=4+*t-'A';m=2;} else if(*t>='1'&&*t<='9')u=30+*t-'1'; else if(*t=='0')u=39; else if(*t==' ')u=44; if(u)key(u,m);} }
  }
  usleep(300000); for(int id=1;id<=3;id++) out(55,id,0,0,0); return 0; }
