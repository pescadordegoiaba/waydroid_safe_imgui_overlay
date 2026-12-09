#include "../v25_port/hitbox_math.hpp"
using namespace V25Port; using namespace V25Port::HitboxMath;
using HitFn=bool(*)(void*,Ray,Vec3*,float*,const void*);
extern "C" __attribute__((noinline)) bool dispatch_hit(HitFn fn,void*self,Ray ray,Vec3*p,float*d,const void*mi){return fn(self,ray,p,d,mi);}
int main(){return 0;}
