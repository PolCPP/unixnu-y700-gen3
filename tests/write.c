// write.c - only the writing speed, in about 4 s. Usage: write FILE (written and deleted, 512 MiB, twice)
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
static double now(void){return clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1e9;}
int main(int c,char**v){if(c<2)return 1;size_t bs=8<<20,size=512<<20;char*b=valloc(bs);arc4random_buf(b,bs);
  for(int r=0;r<2;r++){int fd=open(v[1],O_RDWR|O_CREAT|O_TRUNC,0600);if(fd<0){perror("open");return 1;}fcntl(fd,F_NOCACHE,1);
    double t=now();for(size_t o=0;o<size;o+=bs)if(pwrite(fd,b,bs,o)!=(ssize_t)bs){perror("write");return 1;}double w=now();fcntl(fd,F_FULLFSYNC);
    printf("%.0f MB/s, the flush %.0f ms  ",size/(w-t)/1e6,(now()-w)*1e3);close(fd);unlink(v[1]);}puts("");}
