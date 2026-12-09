#include "../v25_port/hitbox_math.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace V25Port;
using namespace V25Port::HitboxMath;
int main(){
    Ray r{{0,0,-5},{0,0,1}}; float t=0;
    assert(intersect_sphere(r,{0,0,0},1.0f,t)); assert(std::fabs(t-4.0f)<1e-4f);
    Ray miss{{2,0,-5},{0,0,1}}; assert(!intersect_sphere(miss,{0,0,0},1.0f,t));
    assert(intersect_sphere(miss,{0,0,0},2.1f,t));
    assert(std::fabs(sanitize_scale(2.0f,3.0f)-6.0f)<1e-5f);
    assert(std::fabs(sanitize_scale(100.0f,2.0f)-14.0f)<1e-5f);
    assert(std::fabs(sanitize_scale(1.0f,14.0f)-14.0f)<1e-5f);
    Matrix4x4 m{}; m.m[0]=m.m[5]=m.m[10]=m.m[15]=1.0f; m.m[12]=3; m.m[13]=4; m.m[14]=5;
    Vec3 p=multiply_point3x4(m,{1,2,3}); assert(p.x==4&&p.y==6&&p.z==8);
    std::cout<<"hitbox-math-ok\n";
}
