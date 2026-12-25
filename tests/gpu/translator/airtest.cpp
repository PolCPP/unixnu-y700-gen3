// airtest FILE.mtlb... - every function of a metallib through our translator: reflection and compile, on the Mac.
#include "air_to_nir/air_to_nir_cabi.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstring>
#include <cstdlib>
int main(int c,char**v){int bad=0;bool quiet=false,dis=false;NmAirCompiler*k=nullptr;nm_air_compiler_create(0x43051401,&k);
 for(int i=1;i<c;i++){ if(!strcmp(v[i],"-q")){quiet=true;continue;} if(!strcmp(v[i],"-d")){dis=true;quiet=true;continue;} std::ifstream f(v[i],std::ios::binary);std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{});
  NmAirFunctionDesc*fs=nullptr;uint32_t n=0; if(int s=nm_air_metallib_list_functions(b.data(),b.size(),0,&fs,&n)){printf("%s: list failed %d\n",v[i],s);bad++;continue;}
  for(uint32_t j=0;j<n;j++){ NmAirInspectedReflection r{}; int s=nm_air_metallib_inspect_reflection(b.data(),b.size(),fs[j].name,nullptr,0,&r);
   if(!quiet){printf("%s: %u arguments (status %d)\n",fs[j].name,r.argument_count,s);
   for(uint32_t a=0;a<r.argument_count;a++){auto&x=r.arguments[a];printf(" %2u type %u access %u index %u active %u %s",a,x.type,x.access,x.index,x.active,x.name); if(x.type==0||x.type==22)printf(" size %u align %u",x.buffer_data_size,x.buffer_alignment); if(x.type==0){auto&t=r.types[x.pointer_type_idx];printf(" pointer constant %u",t.is_constant_buffer);} if(x.type==2)printf(" texture %u data %u",x.texture_type,x.texture_data_type); puts("");}}
   NmAirCompileRequest q{};q.metallib_bytes=b.data();q.metallib_size=b.size();q.function_name=fs[j].name;q.func_constants=nullptr;q.flags=1u|(getenv("NOBIND")?0:2u)|(dis?(1u<<2)|(1u<<3):0);NmAirCompiledShader o{};s=nm_air_compile(k,&q,&o);
   printf("%s %s: %s %d %s, %zu bytes\n",s?"FAIL":"ok  ",v[i],fs[j].name,s,o.error_detail_utf8?o.error_detail_utf8:"",o.ir3_byte_count); if(s)bad++; if(dis){if(o.nir_utf8)puts(o.nir_utf8);if(o.disasm_utf8)puts(o.disasm_utf8);} nm_air_shader_free(&o);}
 }
 printf("%d failed\n",bad);return bad!=0;}
