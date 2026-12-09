#include "../v25_port/hitbox_math.hpp"
#include <cassert>
#include <iostream>
using namespace V25Port;
using namespace V25Port::HitboxMath;
static Matrix4x4 inv_scale(float s){
    Matrix4x4 m{};
    m.m[0]=m.m[5]=m.m[10]=1.0f/s; m.m[15]=1.0f;
    return m;
}
static bool native_like(float scale){
    Ray world{{1.5f,0.0f,-5.0f},{0.0f,0.0f,1.0f}};
    auto m=inv_scale(scale);
    Ray local{multiply_point3x4(m,world.origin), normalize(multiply_vector(m,world.direction))};
    float t=0.0f;
    return intersect_sphere(local,{0,0,0},1.0f,t);
}
int main(){
    assert(!native_like(1.0f));
    assert(native_like(2.0f));
    Vec3 base{0.8f,1.2f,1.0f}; float mult=2.25f;
    Vec3 target{base.x*mult,base.y*mult,base.z*mult};
    assert(target.x>base.x && target.y>base.y && target.z>base.z);
    std::cout << "native-scale-hitbox-ok\n";
}
