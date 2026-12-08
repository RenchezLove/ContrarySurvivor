#include "meshoptimizer.h"
extern "C" __declspec(dllexport) size_t reduce_gear(unsigned int* dst, const unsigned int* indices, size_t count,const float* xyz,size_t vertices,const float* attributes,const unsigned char* locks,size_t goal) {
  const float weights[5]={.25f,.25f,.045f,.045f,.045f};
  return meshopt_simplifyWithAttributes(dst,indices,count,xyz,vertices,12,attributes,20,weights,5,locks,goal,1e1f,meshopt_SimplifyPermissive,0);
}
