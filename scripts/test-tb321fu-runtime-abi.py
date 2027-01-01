#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Host source-fragment regression; derived from the contributor's Y700 runtime ABI checks.
# Mocked PAC tags model address binding; they do not prove hardware PAC behavior.
"""Check the selected macOS runtime ABI repairs on a prepared XNU tree (host ASan/UBSan)."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

def function_body(text, signature):
    i = text.index(signature)
    start = text.index("{", i)
    depth = 0
    for pos in range(start, len(text)):
        if text[pos] == "{": depth += 1
        if text[pos] == "}":
            depth -= 1
            if depth == 0: return text[i:pos+1]
    raise ValueError(signature)

class XnuUpstreamBoundaryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        value=os.environ.get("TB321FU_XNU_SOURCE")
        if not value:
            raise RuntimeError("set TB321FU_XNU_SOURCE to prepared, patched XNU tree")
        cls.source=Path(value)
        if not (cls.source/"bsd/kern/k27_fd_clofork.h").is_file():
            raise RuntimeError("prepared XNU tree missing selected patch")


    def read(self,name):return (self.source/name).read_text()


    def run_c(self,source,cxx=False,extra=()):
        cc=shutil.which("clang++-20" if cxx else "clang-20") or shutil.which("clang++" if cxx else "clang")
        if not cc:raise RuntimeError("host clang absent")
        with tempfile.TemporaryDirectory() as td:
            p=Path(td)/("probe.cpp" if cxx else "probe.c");o=Path(td)/"probe";p.write_text(source)
            c=subprocess.run([cc,"-std=c++17" if cxx else "-std=c11","-O1","-fsanitize=address,undefined",*extra,str(p),"-o",str(o)],text=True,capture_output=True)
            self.assertEqual(c.returncode,0,c.stderr)
            r=subprocess.run([str(o)],text=True,capture_output=True,timeout=30,env={**os.environ,"UBSAN_OPTIONS":"halt_on_error=1"})
            self.assertEqual(r.returncode,0,r.stdout+r.stderr)


    def test_clofork_and_getfd_flags(self):
        hdr=self.read("bsd/kern/k27_fd_clofork.h")
        descrip=self.read("bsd/kern/kern_descrip.c")
        getfd=re.search(r"case F_GETFD:\s*(\*retval = .*?;)",descrip,re.S).group(1)
        self.run_c(r'''
#include <assert.h>
#include <stdint.h>
#define FP_CLOEXEC 1
#define FP_CLOFORK 2
#define FD_CLOEXEC 1
#define FD_CLOFORK 2
enum {DTYPE_VNODE=1,DTYPE_SOCKET,DTYPE_PSXSHM,DTYPE_PSXSEM,DTYPE_KQUEUE,DTYPE_PIPE,DTYPE_FSEVENTS,DTYPE_ATALK,DTYPE_NETPOLICY,DTYPE_CHANNEL,DTYPE_NEXUS};
''' + hdr + r'''
static int getfd(unsigned flags){struct {unsigned fp_flags;} f={flags},*fp=&f;int val=-1,*retval=&val;
''' + getfd + r'''
return val;}
int main(void){for(unsigned guard=0;guard<4;guard++)for(int type=0;type<14;type++)for(unsigned flags=0;flags<32;flags++)for(unsigned arg=0;arg<4;arg++){
 bool dummy=0; (void)dummy;
 int enforced=guard||type==DTYPE_KQUEUE||type==DTYPE_NETPOLICY||type==DTYPE_CHANNEL||type==DTYPE_NEXUS;
 if(enforced&&!(flags&FP_CLOFORK))continue; // valid kernel invariant on entry
 unsigned result=k27_fd_apply_setfd_clofork(flags,arg,guard,type);
 assert((result&~FP_CLOFORK)==(flags&~FP_CLOFORK));
 assert(!!(result&FP_CLOFORK)==(!!(arg&FD_CLOFORK)||!!enforced));
 assert(getfd(flags)==(int)(flags&3));
}return 0;}
'''.replace(" bool dummy=0; (void)dummy;",""))


    def test_pipe2_exact_return_slot_and_invalid_flag(self):
        fn=function_body(self.read("bsd/kern/sys_pipe.c"),"pipe2(proc_t p, struct pipe2_args *uap, int32_t *retval)")
        self.run_c(r'''
#include <assert.h>
#include <stdint.h>
#include <errno.h>
#define O_NONBLOCK 0x4
#define O_CLOEXEC 0x1000000
#define O_CLOFORK 0x8000000
typedef void* proc_t;struct pipe2_args {uintptr_t fildes;int flags;};
static unsigned calls;static int retcode,last;static int pipe_common(proc_t p,int flags,int32_t*retval){(void)p;calls++;last=flags;if(retcode)return retcode;retval[0]=12;retval[1]=13;return 0;}
int
''' +fn+r'''
int main(void){unsigned f[]={O_NONBLOCK,O_CLOEXEC,O_CLOFORK};for(unsigned m=0;m<8;m++){int flags=0;for(int i=0;i<3;i++)if(m&(1u<<i))flags|=f[i];
struct pipe2_args a={1,flags};int32_t r[2]={-1,-1};unsigned old=calls;assert(!pipe2(0,&a,r)&&r[0]==12&&r[1]==13&&calls==old+1&&last==flags);
a.flags|=0x10;r[0]=r[1]=-1;old=calls;assert(pipe2(0,&a,r)==EINVAL&&calls==old&&r[0]==-1&&r[1]==-1);
a.flags=flags;retcode=EMFILE;assert(pipe2(0,&a,r)==EMFILE&&r[0]==-1&&r[1]==-1);retcode=0;
}return 0;}
''')


    def test_persona_audit_token_authorization_and_references(self):
        src=self.read("bsd/kern/sys_persona.c")
        hdr=self.read("bsd/sys/persona.h")
        self.assertRegex(hdr,r"#define PERSONA_OP_PIDINFO_AUDIT_TOKEN\s+10\b")
        self.assertRegex(src,r"case PERSONA_OP_PIDINFO_AUDIT_TOKEN:\s*error = kpersona_pidinfo_audit_token_syscall\(idp, infop\);")
        lookup=function_body(self.read("bsd/kern/kern_proc.c"),"proc_find_audit_token(const audit_token_t token)")
        fn=function_body(src,"kpersona_pidinfo_audit_token_syscall(user_addr_t idp, user_addr_t infop)")
        self.run_c(r'''
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <errno.h>
#include <sys/types.h>
#define user_addr_t uintptr_t // macOS has a type of this name in sys/types.h
typedef struct {uint32_t val[8];} audit_token_t;
struct persona {int id;}; struct kpersona_info {int id;};
struct proc {int pid,version;struct persona *persona;};
typedef struct proc* proc_t;
#define PROC_NULL NULL
static struct persona per={123};
static struct proc self={11,34,&per}, other={12,56,&per};
static int root, faultin, faultout, refs, prefs, copies, finds, populations;
static int copyin(user_addr_t u,void* p,size_t n){if(faultin)return EFAULT;memcpy(p,(void*)u,n);return 0;}
static int get_audit_token_pid(const audit_token_t *t){return (int)t->val[5];}
static proc_t proc_find(int pid){finds++;proc_t p=pid==11?&self:pid==12?&other:0;if(p)refs++;return p;}
static int proc_pidversion(proc_t p){return p->version;}
static void proc_rele(proc_t p){assert(p&&refs==1);refs--;}
static int kauth_cred_get(void){return root;}
static int kauth_cred_issuser(int c){return c;}
static proc_t current_proc(void){return &self;}
static struct persona *proc_persona_get(proc_t p){assert(refs==1);if(p->persona)prefs++;return p->persona;}
static void persona_put(struct persona*p){assert(p==&per&&prefs==1);prefs--;}
static void kpersona_populate(struct kpersona_info*k,struct persona*p){assert(prefs==1);populations++;k->id=p->id;}
static int kpersona_copyout(struct kpersona_info*k,user_addr_t u){assert(!refs&&!prefs);copies++;if(faultout)return EFAULT;memcpy((void*)u,k,sizeof(*k));return 0;}
proc_t
''' + lookup + "\nstatic int\n" + fn + r'''
int main(void){
 int pids[]={-1,0,11,12,13}, versions[]={0,34,56,57};
 for(unsigned p=0;p<5;p++)for(unsigned v=0;v<4;v++)
 for(root=0;root<2;root++)for(faultin=0;faultin<2;faultin++)for(faultout=0;faultout<2;faultout++)for(int present=0;present<2;present++){
  self.persona=other.persona=present?&per:0;
  audit_token_t token={{0}};token.val[5]=(uint32_t)pids[p];token.val[7]=versions[v];
  struct kpersona_info output={-99};copies=finds=populations=0;
  bool match=(pids[p]==11&&versions[v]==34)||(pids[p]==12&&versions[v]==56);
  bool allow=root||pids[p]==11;
  int expect=faultin?EFAULT:!match?ESRCH:!allow?EPERM:!present?ESRCH:faultout?EFAULT:0;
  int result=kpersona_pidinfo_audit_token_syscall((user_addr_t)&token,(user_addr_t)&output);
  assert(result==expect&&!refs&&!prefs);
  bool shouldcopy=!faultin&&match&&allow&&present;
  assert(copies==shouldcopy&&populations==shouldcopy);
  assert(finds==(!faultin&&pids[p]>0));
  assert(output.id==(expect?-99:123));
 }return 0;
}
''')


    def test_work_interval_create2_admission(self):
        text=self.read("bsd/kern/sys_work_interval.c")
        hdr=self.read("bsd/sys/work_interval.h")
        defines='\n'.join(re.search(r'^#define\s+'+n+r'\s+.*$',hdr,re.M).group(0) for n in ['WORK_INTERVAL_FLAG_GROUP','WORK_INTERVAL_FLAG_UNRESTRICTED','WORK_INTERVAL_TYPE_MASK','WORK_INTERVAL_TYPE_DEFAULT','WORK_INTERVAL_TYPE_COREAUDIO','WORK_INTERVAL_TYPE_CA_CLIENT'])
        pos=text.index('case WORK_INTERVAL_OPERATION_CREATE2:')
        end=text.index('\n\t\tcreate_args =',pos)
        tail=text[pos:end]
        begin=tail.index('\n\t\tuint32_t flags =') if '\n\t\tuint32_t flags =' in tail else tail.index('\n\t\tif ((error = priv_check_cred')
        fragment=tail[begin:]
        pre=r'''#include <stdint.h>
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#define PRIV_WORK_INTERVAL 1
static int calls, notes, err;
static int kauth_cred_get(void){return 42;}
static int priv_check_cred(int cred,int priv,int flags){assert(cred==42&&priv==1&&flags==0);++calls;return err;}
static void native_wi_note(const char *s,int e,int k,uint32_t flags){assert(e==err&&k==0);++notes;}
'''
        checks=r'''
int main(void) {
 unsigned cases=0;
 for(unsigned t=0;t<16;t++)for(unsigned group=0;group<2;group++)for(unsigned unrestricted=0;unrestricted<2;unrestricted++)for(unsigned other=0;other<4;other++)for(unsigned priv=0;priv<3;priv++){
 uint32_t flags=(t<<28)|(group?WORK_INTERVAL_FLAG_GROUP:0)|(unrestricted?WORK_INTERVAL_FLAG_UNRESTRICTED:0)|(other<<8);
 calls=notes=0; err=priv==0?0:priv==1?EPERM:EACCES;
 int expected=unrestricted?((group&&(t==0||t==1||t==3))?0:EINVAL):(t==3?0:err);
 int expected_calls=!unrestricted&&t!=3;
 assert(admission(flags)==expected);
 assert(calls==expected_calls&&notes==(expected_calls&&err!=0));
 ++cases;
 }
 printf("%u admission cases pass\n",cases);return 0;
}
'''
        self.run_c(pre+defines+'\nstatic int admission(uint32_t input){int error=0;struct {uint32_t wicp_create_flags;} create_params={input};\n'+fragment+'\nreturn 0;\n}\n'+checks)


    def test_work_interval_disposal_releases_owned_group(self):
        text=self.read("osfmk/kern/work_interval.c")
        for token in ("tg = thread_group_create_and_retain(THREAD_GROUP_FLAGS_DEFAULT)", "thread_group_retain(tg);", "assert(work_interval->wi_group == NULL);", "tg = thread_group_create_and_retain(tg_flags == THREAD_GROUP_FLAGS_ABSENT ?"):
            self.assertIn(token,text)
        dealloc=function_body(text,"static inline void\nwork_interval_deallocate(")
        release=function_body(text,"static void\nwork_interval_release(")
        pre=r'''#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define KDBG_RELEASE(...) ((void)0)
#define __unused __attribute__((unused))
#define THREAD_WI_THREAD_LOCK_HELD 1u
typedef unsigned thread_work_interval_options_t;
struct thread_group {unsigned refs, drops;};
struct work_interval {unsigned wi_ref_count, wi_id, wi_recount, telemetry, freed; struct thread_group *wi_group;};
static unsigned recounts, frees, deferred;
static struct work_interval *queued;
static void thread_group_release(struct thread_group *g){assert(g && g->refs);--g->refs;++g->drops;}
static bool work_interval_telemetry_data_enabled(struct work_interval *w){return w->telemetry;}
static void recount_work_interval_deinit(unsigned *v){assert(*v==1);*v=0;++recounts;}
static unsigned os_ref_release(unsigned *v){assert(*v);return --*v;}
static void work_interval_deferred_release(struct work_interval *w){assert(!queued);queued=w;++deferred;}
#define kfree_type(type,w) do {assert(!(w)->freed);(w)->freed=1;++frees;} while(0)
'''
        check=r'''
int main(void){
 for(unsigned owned=0;owned<3;owned++)for(unsigned telemetry=0;telemetry<2;telemetry++)for(unsigned held=0;held<2;held++)for(unsigned refs=1;refs<=8;refs++){
  struct thread_group g={owned,0};struct work_interval w={refs,1,telemetry,telemetry,0,owned?&g:0};
  recounts=frees=deferred=0;queued=0;
  for(unsigned i=1;i<refs;i++){work_interval_release(&w,held);assert(!frees&&!deferred&&!g.drops&&!recounts);}
  work_interval_release(&w,held);
#if CONFIG_SCHED_AUTO_JOIN
  if(held){assert(queued==&w&&deferred==1&&!frees&&!g.drops);work_interval_deallocate(queued);queued=0;}
#endif
  assert(frees==1&&w.freed==1&&recounts==telemetry);
#if CONFIG_THREAD_GROUPS
  assert(g.drops==!!owned&&g.refs==owned-!!owned);
#else
  assert(!g.drops&&g.refs==owned);
#endif
 }
 return 0;
}
'''
        for groups in (0,1):
            for auto in (0,1):self.run_c(pre+dealloc+"\n"+release+check,extra=(f"-DCONFIG_THREAD_GROUPS={groups}",f"-DCONFIG_SCHED_AUTO_JOIN={auto}"))


    def test_signed_block_descriptors(self):
        def body(text, signature):
            fn = function_body(text, signature)
            return fn[fn.index("{"):]
        header = self.read("libkern/libkern/Block_private.h")
        runtime = self.read("libkern/libclosure/runtime.cpp")
        fixture = r"""
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <cassert>
#include <initializer_list>
#undef __has_feature
#define FEATURE_ptrauth_calls 1
#define FEATURE_ptrauth_signed_block_descriptors 0
#define __has_feature(x) FEATURE_##x
#define XNU_TARGET_OS_OSX 1
#define BLOCK_SMALL_DESCRIPTOR_SUPPORTED 0
#define _Block_descriptor_ptrauth_discriminator 0xC0BB
constexpr uintptr_t mask=0x0000ffffffffffffULL;
constexpr int ptrauth_key_asda=2;
enum{BLOCK_NEEDS_FREE=1<<24,BLOCK_IS_GLOBAL=1<<28,BLOCK_REFCOUNT_MASK=0xfffe,BLOCK_DEALLOCATING=1};
struct Block_descriptor_1 {uintptr_t reserved,size;};
struct Block_layout {void *isa;int32_t flags,reserved;void *invoke;Block_descriptor_1 *descriptor;};
static uintptr_t blend_disc(const void *p, uintptr_t d) {return (reinterpret_cast<uintptr_t>(p)&mask)^(d<<32);}
#define ptrauth_blend_discriminator(p,d) blend_disc(p,d)
static uint16_t tag(uintptr_t p,uintptr_t d) {uintptr_t x=p^(d*0x9e3779b97f4a7c15ULL); x^=x>>29;x*=0xbf58476d1ce4e5b9ULL;x^=x>>32;return uint16_t(x)|1;}
template<class T> static T* sign(T*p,uintptr_t d){auto raw=reinterpret_cast<uintptr_t>(p)&mask;return reinterpret_cast<T*>(raw|(uintptr_t(tag(raw,d))<<48));}
template<class T> static T* ptrauth_strip(T*p,int){return reinterpret_cast<T*>(reinterpret_cast<uintptr_t>(p)&mask);}
template<class T> static T* ptrauth_auth_data(T*p,int,uintptr_t d){auto raw=ptrauth_strip(p,0);if(sign(raw,d)!=p)throw std::runtime_error("auth failure");return raw;}
static unsigned resign_calls;
template<class T> static T* ptrauth_auth_and_resign(T*p,int,uintptr_t from,int,uintptr_t to){++resign_calls;return sign(ptrauth_auth_data(p,0,from),to);}
static Block_layout *block_layout_alloc(size_t n){return static_cast<Block_layout*>(malloc(n));}
static void latching_incr_int(int32_t*p){*p+=2;}
static void _Block_call_copy_helper(void*,Block_layout*){}
static void *_NSConcreteMallocBlock=nullptr;
static inline void *_Block_get_descriptor(Block_layout *aBlock) GET
size_t Block_size(void *aBlock) SIZE
void *_Block_copy(const void *arg) COPY
int main(){
 size_t cases=0;
 for(int i=0;i<256;i++){
  Block_descriptor_1 desc{0,sizeof(Block_layout)};
  for(bool signed_input:{false,true}){
   Block_layout b{};b.descriptor=&desc;
   auto old=blend_disc(&b.descriptor,_Block_descriptor_ptrauth_discriminator);
   if(signed_input)b.descriptor=sign(&desc,old);
   if(_Block_get_descriptor(&b)!=&desc){fprintf(stderr,"FAIL signed descriptor decoding\n");return 1;}
   if(Block_size(&b)!=sizeof b){fprintf(stderr,"FAIL size\n");return 2;}
   auto before=resign_calls;
   auto *copy=static_cast<Block_layout*>(_Block_copy(&b));
   if(_Block_get_descriptor(copy)!=&desc){fprintf(stderr,"FAIL copied descriptor address binding\n");return 3;}
   if(resign_calls-before!=unsigned(signed_input)){fprintf(stderr,"FAIL descriptor re-sign path\n");return 4;}
   if(!signed_input && copy->descriptor!=b.descriptor){fprintf(stderr,"FAIL unsigned descriptor changed\n");return 5;}
   assert(Block_size(copy)==sizeof b);free(copy);cases++;
  }
  Block_layout bad{};bad.descriptor=sign(&desc,blend_disc(&bad.descriptor,_Block_descriptor_ptrauth_discriminator));
  bad.descriptor=reinterpret_cast<Block_descriptor_1*>(reinterpret_cast<uintptr_t>(bad.descriptor)^(1ULL<<49));
  bool denied=false;try{(void)_Block_get_descriptor(&bad);}catch(const std::runtime_error&){denied=true;}
  if(!denied){fprintf(stderr,"FAIL invalid signature accepted\n");return 6;}cases++;
 }
 printf("PASS %zu signed/unsigned/tampered/copy tests (PAC semantics model)\n",cases);
}
"""
        fixture = fixture.replace(") GET", ") " + body(header, "_Block_get_descriptor(struct Block_layout *aBlock)"))
        fixture = fixture.replace(") SIZE", ") " + body(runtime, "Block_size(void *aBlock)"))
        fixture = fixture.replace(") COPY", ") " + body(runtime, "_Block_copy(const void *arg)"))
        self.run_c(fixture, cxx=True, extra=("-Wno-builtin-macro-redefined",))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xnu-source", required=True, type=Path)
    args = parser.parse_args()
    source = args.xnu_source.resolve()
    if not (source / "libkern/libkern/Block_private.h").is_file():
        parser.error("not a prepared XNU source tree")
    os.environ["TB321FU_XNU_SOURCE"] = str(source)
    unittest.main(argv=[__file__, "-v"])
