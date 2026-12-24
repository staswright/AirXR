#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

struct Vec {
    double x,y,z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(double k) const { return {x*k,y*k,z*k}; }
    double norm() const { return sqrt(x*x+y*y+z*z); }
    Vec cross(Vec b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
};
struct Rotation {
    double w=1;
    Vec v{};
    Rotation operator*(Rotation b) const {
        return {w*b.w-v.x*b.v.x-v.y*b.v.y-v.z*b.v.z,
                b.v*w+v*b.w+v.cross(b.v)};
    }
    static Rotation pitch(double angle) {
        return {cos(angle/2),{sin(angle/2),0,0}};
    }
    Vec rotate(Vec a) const { return a+v.cross(a*w+v.cross(a))*2; }
    void integrate(Vec rate,double dt) {
        Vec d=rate*(dt/2);
        double scalar=w-v.x*d.x-v.y*d.y-v.z*d.z;
        v=v+d*w+v.cross(d);
        double n=sqrt(scalar*scalar+v.norm()*v.norm());
        w=scalar/n;
        v=v*(1/n);
    }
};

struct Sample { uint64_t ns; Vec gyro,acc; };
template<class T> T little(const uint8_t* p) {
    T result;
    memcpy(&result,p,sizeof result);
    return result; // Windows x64
}
inline int signed24(const uint8_t* p) {
    return p[0]+256*p[1]+65536*int(int8_t(p[2]));
}
inline bool decode(const uint8_t* p,size_t len,Sample& s) {
    if(len==65 && !*p) { ++p; --len; }
    if(len!=64 || p[0]!=1 || p[1]!=2) return false;
    s.ns=little<uint64_t>(p+4);
    auto read=[](const uint8_t* b,Vec& out,double unit) {
        auto div=little<uint32_t>(b+2);
        auto mul=little<uint16_t>(b);
        if(!div || !mul) return false;
        // SteamVR axes are right, up, back.
        out=Vec{-double(signed24(b+6)),double(signed24(b+12)),double(signed24(b+9))}*(unit*mul/div);
        return true;
    };
    return read(p+12,s.gyro,0.0174532925199433) && read(p+27,s.acc,1) && s.gyro.norm()<40;
}

struct Tracker {
    Rotation q;
    Vec bias{},up{},velocity{};
    uint64_t last=0;
    double elapsed=0;
    int count=0;
    bool ready=false;
    void levelFromGravity() {
        // Choose zero heading, but preserve actual pitch/roll at startup.
        // For q = pitch * roll, q^-1 * worldUp is the measured acceleration.
        double pitch=atan2(-up.z,hypot(up.x,up.y));
        double roll=atan2(up.x,up.y);
        q=Rotation::pitch(pitch)*Rotation{cos(roll/2),{0,0,sin(roll/2)}};
        up={0,1,0};
    }
    void center() {
        // Express gravity in the new reference frame as well, otherwise
        // tilt correction slowly undoes a pitch or roll reset.
        up=Rotation{q.w,q.v*(-1)}.rotate(up);
        q={};
        velocity={};
    }
    void update(Sample s) {
        if(last && s.ns<=last) return;
        double dt=last ? (s.ns-last)*1e-9 : 0;
        last=s.ns;
        double g=s.acc.norm();
        if(!ready) {
            if(dt>0.05 || s.gyro.norm()>0.08 || fabs(g-1)>0.12) {
                *this=Tracker{};
                return;
            }
            bias=bias+s.gyro;
            up=up+s.acc;
            ++count;
            elapsed+=dt;
            if(elapsed>=1.5 && count>=100 && up.norm()>0.8*count) {
                bias=bias*(1.0/count);
                up=up*(1/up.norm());
                levelFromGravity();
                ready=true;
            }
            return;
        }
        if(dt>0.05) { velocity={}; return; }
        Vec rate=s.gyro-bias;
        velocity=q.rotate(rate);
        // Use gravity for slow tilt correction only near 1 g.
        if(fabs(g-1)<0.06) {
            Rotation inverse{q.w,q.v*(-1)};
            rate=rate+s.acc.cross(inverse.rotate(up))*(0.7/g);
        }
        q.integrate(rate,dt);
    }
};
