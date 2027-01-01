#!/usr/bin/env python3
"""Exercise the real prepared IOWorkLoop classifier under both pointer models.
Run: python3 tests/test-pm-workloop-queues.py PREPARED_XNU
No hardware access and no production source changes.
"""
from pathlib import Path
import subprocess,sys,tempfile
x=Path(sys.argv[1])/'iokit/Kernel/IOWorkLoop.cpp'
source=x.read_text()
i=source.index('IOWorkLoop::eventSourcePerformsWork(')
start=source.rfind('bool\n',0,i)
j=source.index('{',i)
depth=1
k=j+1
while depth:
    depth+=(source[k]=='{')-(source[k]=='}')
    k+=1
actual=source[start:k].replace('__has_feature(ptrauth_member_function_pointer_type_discrimination)','PAC_CASE')
template='#include <initializer_list>\n\n#include <cstdio>\n#include <cstring>\nstruct IOEventSource{enum{kPassive=1,kActive=2};unsigned flags=0;const char*name="";void*thunk=nullptr;bool metaCast(const char*s){return !strcmp(name,s);} bool checkForWork(){return false;}};\n#define OSMemberFunctionCast(type,obj,member) ((type)(obj)->thunk)\nstruct IOWorkLoop{IOEventSource*controlG;bool eventSourcePerformsWork(IOEventSource*);};\nACTUAL\nint main(){IOEventSource control{0,"IOCommandGate",(void*)1};IOWorkLoop l{&control};int fails=0,n=0;\nauto ck=[&](const char*name,unsigned flags,void*ptr,bool expected){IOEventSource e{flags,name,ptr};bool got=l.eventSourcePerformsWork(&e);++n;if(got!=expected){printf("FAIL %s flags=%u actual=%d expected=%d\\n",name,flags,got,expected);fails++;}};\nfor(const char*name:{"IOPMPowerStateQueue","IOPMWorkQueue","IOPMRequestQueue","IOPMCompletionQueue"}) {\n ck(name,0,(void*)1,PAC_CASE); ck(name,1,(void*)1,false); ck(name,2,(void*)1,true);ck(name,0,(void*)2,true);\n}\nck("IOCommandGate",0,(void*)1,false);ck("UnrelatedPassive",1,(void*)2,false);ck("UnrelatedActive",2,(void*)1,true);ck("UnrelatedBase",0,(void*)1,false);ck("UnrelatedOverride",0,(void*)2,true);\nprintf("%d checks, %d failures, PAC_CASE=%d\\n",n,fails,PAC_CASE);return fails?1:0;}\n'
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp); f=d/'test.cpp'; f.write_text(template.replace('ACTUAL',actual))
    for case in (0,1):
        exe=d/f'test-{case}'
        subprocess.run(['clang++','-std=c++17','-O2','-Wall','-Wextra',f'-DPAC_CASE={case}',str(f),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
