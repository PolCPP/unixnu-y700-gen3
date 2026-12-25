// OpenCL check: lists the devices, then compares buffer, local-memory and image work with the processor's own results.
#include <OpenCL/opencl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define N 262144
static const char *src =
"__kernel void mad3(__global const float*a,__global const uint*b,__global uint*o,uint k){size_t i=get_global_id(0);o[i]=(uint)(a[i]*2.0f)+b[i]*k+(b[i]>>3);}\n"
"__kernel void sums(__global const uint*b,__global uint*o,__local uint*t){size_t l=get_local_id(0),n=get_local_size(0);t[l]=b[get_global_id(0)];barrier(CLK_LOCAL_MEM_FENCE);uint s=0;for(size_t i=0;i<=l;i++)s+=t[i];o[get_global_id(0)]=s;}\n"
"__kernel void img(__read_only image2d_t s,__write_only image2d_t d){const sampler_t p=CLK_NORMALIZED_COORDS_FALSE|CLK_ADDRESS_CLAMP_TO_EDGE|CLK_FILTER_NEAREST;int2 c=(int2)(get_global_id(0),get_global_id(1));float4 v=read_imagef(s,p,c);write_imagef(d,c,(float4)(v.z,v.y,v.x,1.0f));}\n";
#define OK(x) do{cl_int e_=(x);if(e_){printf("FAIL line %d: error %d\n",__LINE__,e_);return 1;}}while(0)
int main(void){cl_platform_id p;cl_uint n=0,m=0;cl_device_id d[8];cl_int e;OK(clGetPlatformIDs(1,&p,&n));e=clGetDeviceIDs(p,CL_DEVICE_TYPE_ALL,8,d,&m);printf("devices %u, error %d\n",m,e);if(e||!m)return 1;
 for(cl_uint k=0;k<m;k++){char s[256]={0},v[256]={0};cl_ulong mem=0;size_t wg=0;cl_uint cu=0;clGetDeviceInfo(d[k],CL_DEVICE_NAME,255,s,0);clGetDeviceInfo(d[k],CL_DEVICE_VERSION,255,v,0);clGetDeviceInfo(d[k],CL_DEVICE_GLOBAL_MEM_SIZE,8,&mem,0);clGetDeviceInfo(d[k],CL_DEVICE_MAX_WORK_GROUP_SIZE,sizeof wg,&wg,0);clGetDeviceInfo(d[k],CL_DEVICE_MAX_COMPUTE_UNITS,4,&cu,0);printf("  %s | %s| %llu MB, group %zu, units %u\n",s,v,mem>>20,wg,cu);}
 cl_context c=clCreateContext(0,1,d,0,0,&e);OK(e);cl_command_queue q=clCreateCommandQueue(c,d[0],0,&e);OK(e);
 cl_program g=clCreateProgramWithSource(c,1,&src,0,&e);OK(e);e=clBuildProgram(g,1,d,"",0,0);if(e){char l[4000]={0};clGetProgramBuildInfo(g,d[0],CL_PROGRAM_BUILD_LOG,3999,l,0);printf("FAIL build %d: %s\n",e,l);return 1;}
 float*a=malloc(4*N);cl_uint*b=malloc(4*N),*o=malloc(4*N);for(int i=0;i<N;i++){a[i]=i%1000;b[i]=i*2654435761u>>8;}
 cl_mem A=clCreateBuffer(c,CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,4*N,a,&e);OK(e);cl_mem B=clCreateBuffer(c,CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,4*N,b,&e);OK(e);cl_mem O=clCreateBuffer(c,CL_MEM_WRITE_ONLY,4*N,0,&e);OK(e);
 size_t G=N,L=64;int bad=0;cl_kernel k=clCreateKernel(g,"mad3",&e);OK(e);
 for(cl_uint r=1;r<=20;r++){OK(clSetKernelArg(k,0,sizeof A,&A));OK(clSetKernelArg(k,1,sizeof B,&B));OK(clSetKernelArg(k,2,sizeof O,&O));OK(clSetKernelArg(k,3,4,&r));OK(clEnqueueNDRangeKernel(q,k,1,0,&G,0,0,0,0));OK(clEnqueueReadBuffer(q,O,CL_TRUE,0,4*N,o,0,0,0));for(int i=0;i<N;i++)bad+=o[i]!=(cl_uint)(a[i]*2)+b[i]*r+(b[i]>>3);}
 printf("buffers: %d wrong of %d\n",bad,20*N);
 bad=0;k=clCreateKernel(g,"sums",&e);OK(e);OK(clSetKernelArg(k,0,sizeof B,&B));OK(clSetKernelArg(k,1,sizeof O,&O));OK(clSetKernelArg(k,2,4*L,0));OK(clEnqueueNDRangeKernel(q,k,1,0,&G,&L,0,0,0));OK(clEnqueueReadBuffer(q,O,CL_TRUE,0,4*N,o,0,0,0));
 for(int i=0,s=0;i<N;i++){if(i%64==0)s=0;s+=b[i];bad+=o[i]!=(cl_uint)s;}printf("local memory: %d wrong of %d\n",bad,N);
 bad=0;cl_image_format f={CL_RGBA,CL_UNORM_INT8};cl_mem S=clCreateImage2D(c,CL_MEM_READ_ONLY|CL_MEM_COPY_HOST_PTR,&f,512,512,0,b,&e);OK(e);cl_mem D=clCreateImage2D(c,CL_MEM_WRITE_ONLY,&f,512,512,0,0,&e);OK(e);k=clCreateKernel(g,"img",&e);OK(e);OK(clSetKernelArg(k,0,sizeof S,&S));OK(clSetKernelArg(k,1,sizeof D,&D));
 size_t W[2]={512,512},z[3]={0,0,0},R[3]={512,512,1};OK(clEnqueueNDRangeKernel(q,k,2,0,W,0,0,0,0));OK(clEnqueueReadImage(q,D,CL_TRUE,z,R,0,0,o,0,0,0));
 for(int i=0;i<N;i++){cl_uint v=b[i];bad+=o[i]!=((v>>16&255)|(v&0xff00)|(v&255)<<16|0xff000000u);}printf("images: %d wrong of %d\n",bad,N);puts("finished");}
