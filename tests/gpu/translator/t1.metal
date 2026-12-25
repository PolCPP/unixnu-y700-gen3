#include <metal_stdlib>
using namespace metal;
kernel void k(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],uint i[[thread_position_in_grid]]){ O[i]=max(int(X[i])&int(2),31); }
kernel void k2(device uint*O[[buffer(0)]],device const uint*X[[buffer(1)]],uint i[[thread_position_in_grid]]){ O[i]=max(X[i]&7u,31u); }
