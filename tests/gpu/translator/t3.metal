#include <metal_stdlib>
using namespace metal;
kernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],device const short*H[[buffer(2)]],uint i[[thread_position_in_grid]]){
 int v2=X[i&1023]; short v1=H[(i+5)&1023]; short s=H[(i*2+1)&1023];
 O[i]=int(short(short(uint(popcount(short(v2)))*uint(short(uint(v1)<<(uint(s)&15))))^reverse_bits(short(uint(v1)*uint(reverse_bits(v1))))));}
