// clrefl.m [file.cl] - the kernel arguments as AppleMetalOpenGLRenderer reads them; compare the tablet with a Mac.
#import <Metal/Metal.h>
#import <objc/message.h>
@interface MTLCompileOptions (P) @property int sourceLanguage; @property(copy) NSString*additionalCompilerArguments; @end
@interface NSObject (P) -(id)arguments; -(id)dataTypeDescription; -(id)elementTypeDescription; -(BOOL)isConstantBuffer; -(id)reflectionWithOptions:(NSUInteger)o; @end
static const char*S="struct s{float a;int4 b;};\n"
"__kernel void one(const uint n,__global uchar*c,__global const uint*d,__constant float4*e,read_only image2d_t i,write_only image2d_t o,__local uint*l,sampler_t s,float2 v,uint3 w,struct s q,__global struct s*r,char k,read_only image2d_array_t ia,read_only image3d_t i3,__global float*unused){"
"c[0]=n+d[0]+l[0]+(uint)(e[0].x+v.x)+w.z+q.b.x+k; r[1].a=1; write_imagef(o,(int2)(0,0),read_imagef(i,s,(float2)(0,0))+read_imagef(ia,s,(float4)(0,0,0,0))+read_imagef(i3,s,(float4)(0,0,0,0)));}\n"
"__kernel void two(__global atomic_int*a){}\n__kernel void three(){}\n";
int main(int c,char**v){@autoreleasepool{
 id<MTLDevice> d=MTLCreateSystemDefaultDevice(); NSError*e=nil; MTLCompileOptions*o=[MTLCompileOptions new];
 o.sourceLanguage=1; o.languageVersion=(MTLLanguageVersion)0x20002; o.additionalCompilerArguments=@"-cl-std=CL1.2";
 NSString*src=c>1?[NSString stringWithContentsOfFile:@(v[1]) encoding:4 error:0]:@(S); if(c<2) src=[src stringByReplacingOccurrencesOfString:@"atomic_int" withString:@"int"];
 id<MTLLibrary> l=[d newLibraryWithSource:src options:o error:&e]; if(!l){printf("compile: %s\n",e.localizedDescription.UTF8String);return 1;}
 for(NSString*n in [l.functionNames sortedArrayUsingSelector:@selector(compare:)]){
  id<MTLFunction> f=[l newFunctionWithName:n]; id r=[(id)f reflectionWithOptions:3]; NSArray*a=[r arguments]; printf("%s %s: %lu arguments\n",n.UTF8String,c>2?object_getClassName(r):"",a.count);
  int i=0; for(MTLArgument*x in a){ printf(" %2d type %lu access %lu index %lu active %d %s",i++,(unsigned long)x.type,(unsigned long)x.access,(unsigned long)x.index,x.active,x.name.UTF8String);
   if(x.type==0||x.type==22) printf(" size %lu align %lu",(unsigned long)x.bufferDataSize,(unsigned long)x.bufferAlignment);
   if(x.type==0){id t=[x dataTypeDescription]; printf(" pointer type %lu constant %d dsize %lu dalign %lu",(unsigned long)[t dataType],[t isConstantBuffer],(unsigned long)[(MTLPointerType*)t dataSize],(unsigned long)[(MTLPointerType*)t alignment]); id et=[t elementTypeDescription]; printf(" element %lu",(unsigned long)[(MTLType*)et dataType]);}
   if(x.type==2) printf(" texture %lu data %lu",(unsigned long)x.textureType,(unsigned long)x.textureDataType);
   puts("");}
  id<MTLComputePipelineState> p=[d newComputePipelineStateWithFunction:f error:&e]; printf(" pipeline %s\n",p?"ok":e.localizedDescription.UTF8String);
 }}return 0;}
