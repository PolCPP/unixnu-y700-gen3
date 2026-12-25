#include <metal_stdlib>
using namespace metal;
kernel void k(device int4*O[[buffer(0)]],uint i[[thread_position_in_grid]]){ O[i]=int4(subsat(short4(5,0,7,100),short4(15,32767,31,5))); }
