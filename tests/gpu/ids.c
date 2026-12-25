#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/attr.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/param.h>
int main(int c,char**v){ for(int i=1;i<c;i++){ struct stat s; struct statfs f; stat(v[i],&s); statfs(v[i],&f);
 struct attrlist a={.bitmapcount=5,.commonattr=ATTR_CMN_RETURNED_ATTRS|ATTR_CMN_DEVID|ATTR_CMN_FSID,.forkattr=ATTR_CMNEXT_REALDEVID|ATTR_CMNEXT_REALFSID};
 struct {uint32_t n; attribute_set_t r; dev_t d; fsid_t fs; dev_t rd; fsid_t rf;} __attribute__((packed)) o={0};
 int e=getattrlist(v[i],&a,&o,sizeof o,FSOPT_ATTR_CMN_EXTENDED);
 printf("%-28s st_dev %x ino %llu | statfs %x:%x flags %x sub %x %s | attr %d dev %x fsid %x real %x rfsid %x\n",v[i],s.st_dev,s.st_ino,f.f_fsid.val[0],f.f_fsid.val[1],f.f_flags,f.f_fssubtype,f.f_mntonname,e?errno:0,o.d,o.fs.val[0],o.rd,o.rf.val[0]);
 struct attrlist b={.bitmapcount=5,.volattr=ATTR_VOL_INFO|ATTR_VOL_CAPABILITIES|ATTR_VOL_UUID};
 struct {uint32_t n; vol_capabilities_attr_t c; uuid_t u;} __attribute__((packed)) w={0};
 e=getattrlist(v[i],&b,&w,sizeof w,0); printf("   caps %d %08x/%08x %08x/%08x\n",e?errno:0,w.c.capabilities[0],w.c.valid[0],w.c.capabilities[1],w.c.valid[1]);
 } 
 struct statfs m[32]; int n=getfsstat(m,sizeof m,MNT_NOWAIT); for(int i=0;i<n;i++) printf("m %x flags %08x ext %x %s\n",m[i].f_fsid.val[0],m[i].f_flags,m[i].f_flags_ext,m[i].f_mntonname);
}
