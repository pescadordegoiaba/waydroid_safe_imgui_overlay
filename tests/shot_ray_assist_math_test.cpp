#include "../v25_port/hitbox_math.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace V25Port;
using namespace V25Port::HitboxMath;

int main(){
    Ray r{{0.0f,0.0f,-10.0f},{1.5f,0.0f,10.0f}};
    float t=0.0f;
    assert(!intersect_sphere(r,{0,0,0},1.0f,t));
    assert(intersect_sphere(r,{0,0,0},2.0f,t));
    Vec3 corrected{}; float angle=0.0f;
    assert(minimal_unit_sphere_steer(r,{0,0,0},2.0f,corrected,angle));
    Ray rr{r.origin,corrected};
    assert(intersect_sphere(rr,{0,0,0},1.0f,t));
    assert(angle>0.0f && angle<0.2f);

    // A native hit must not be modified.
    Ray native{{0,0,-10},{0.5f,0,10}};
    assert(intersect_sphere(native,{0,0,0},1.0f,t));
    assert(!minimal_unit_sphere_steer(native,{0,0,0},3.0f,corrected,angle));

    // Outside the selected expanded aperture remains untouched.
    Ray far{{0,0,-10},{4.0f,0,10}};
    assert(!intersect_sphere(far,{0,0,0},2.0f,t));
    assert(!minimal_unit_sphere_steer(far,{0,0,0},2.0f,corrected,angle));
    std::cout << "shot-ray-assist-math-ok\n";
}
