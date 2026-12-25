# exactmath.py - make acctest's twin that runs exact_math.inc as a shader: python3 exactmath.py; ./exacttest
import re,os
I=os.path.expanduser('~/unixnu-tb321fu/ws/NativeMetal-preview/cpp/air-to-nir/src/exact_math.inc')
H='''#include <metal_stdlib>
using namespace metal;
#define FN static
#define F float
#define U uint
#define I int
#define B bool
static U bitsU(F x){return as_type<uint>(x);} static F fromU(U x){return as_type<float>(x);} static U toU(I x){return uint(x);} static U asU(I x){return uint(x);} static I asI(U x){return int(x);} static F toF(U x){return float(x);} static F toFi(I x){return float(x);} static I toI(F x){return int(x);} static U toUf(F x){return uint(x);}
static U clz_(U x){return clz(x);} static U mulhi(U a,U b){return mulhi(a,b);}
template<typename T> static T sel(B c,T a,T b){return c?a:b;} template<typename T> static T imm(T a){return a;} static B either(B a,B b){return a||b;} static B both(B a,B b){return a&&b;}
static F abs_(F x){return fabs(x);} static F rint_(F x){return rint(x);} static F floor_(F x){return floor(x);} static F min_(F a,F b){return a<b?a:b;} static F max_(F a,F b){return a>b?a:b;}
static F sqrt_(F x){return fast::sqrt(x);} static F rsqrt_(F x){return fast::rsqrt(x);} static F rcp_(F x){return 1.0f/x;} static F log2_(F x){return log2(x);}
'''
H=H.replace('static U mulhi(U a,U b){return mulhi(a,b);}','static U mulhi_(U a,U b){return metal::mulhi(a,b);}\n#define mulhi mulhi_')
src=H+open(I).read()
t=open('acctest.m').read()
lit=''.join('"%s\\n"\n'%l.replace('\\','\\\\').replace('"','\\"') for l in src.split('\n'))
t=t.replace('int main(int c','static const char *LIB =\n'+lit+';\nint main(int c',1)
t=t.replace('@"#include <metal_stdlib>\\nusing namespace metal;kernel','@"%s\\n#undef F\\n#undef U\\n#undef I\\n#undef B\\nkernel').replace('o[i]=%s;}", T[k].e]','o[i]=%s;}", LIB, T[k].e]')
for n in 'rsqrt sqrt exp10 powr pow exp sinpi cospi tanpi sin cos tan asinh acosh atanh asin acos atan2 atan sinh cosh tanh'.split(): t=re.sub(r'"%s\((x|x,y)\)"'%n, lambda m:'"x_%s(%s)"'%('pow' if n=='powr' else n,m.group(1)),t)
t=t.replace('"1.0/x"','"x_div(1.0f,x)"').replace('"x/y"','"x_div(x,y)"')
t=re.sub(r'\{"(log|ceil|floor|rint|trunc|fmod)[^{}]*\},? ?','',t)
open('exacttest.m','w').write(t)
