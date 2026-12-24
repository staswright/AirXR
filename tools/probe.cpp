#include "air.h"
#include "vendor/openvr/openvr_driver.h"
#include <cassert>
using namespace vr;

int tests() {
    uint8_t packet[65]={0,1,2};
    auto p=packet+1;
    p[12]=p[14]=p[27]=p[29]=p[39]=1;
    p[18]=p[19]=p[20]=255;
    p[24]=90;
    Sample s;
    assert(decode(packet,65,s) && s.acc.y==1 && s.gyro.x>0 && fabs(s.gyro.y-1.570796)<1e-5);
    assert(!decode(p,40,s));
    p[14]=0;
    assert(!decode(p,64,s));
    Tracker t;
    for(uint64_t i=1;i<=1600;i++) t.update({i*1000000,{0,.01,0},{0,1,0}});
    assert(t.ready && fabs(t.bias.y-.01)<1e-8);
    for(uint64_t i=1601;i<=2600;i++) t.update({i*1000000,{0,1.580796327,0},{0,1,0}});
    assert(t.q.rotate({0,0,-1}).x<-.99999);
    t.center();
    assert(t.q.w==1 && t.velocity.norm()==0);
    t.q.integrate({1,0,0},.2);
    for(uint64_t i=2601;i<=7600;i++) t.update({i*1000000,{0,.01,0},{0,1,0}});
    assert(t.q.v.norm()<.005);
    t.q.integrate({.7,.5,-.6},.4);
    Vec gravity=Rotation{t.q.w,t.q.v*(-1)}.rotate({0,1,0});
    t.center();
    for(uint64_t i=7601;i<=13600;i++) t.update({i*1000000,{0,.01,0},gravity});
    assert(t.q.v.norm()<1e-8 && t.ready && fabs(t.bias.y-.01)<1e-8);
    // Look up at a physical monitor during startup, then lower the head 30 degrees.
    Tracker tilted;
    constexpr double angle=0.523598775598;
    for(uint64_t i=1;i<=1600;i++)
        tilted.update({i*1000000,{0,0,0},{0,cos(angle),-sin(angle)}});
    assert(tilted.ready && fabs(tilted.q.rotate({0,0,-1}).y-.5)<1e-6);
    for(uint64_t i=1;i<=1000;i++) {
        double a=angle*(1-i*.001);
        tilted.update({(1600+i)*1000000,{-angle,0,0},{0,cos(a),-sin(a)}});
    }
    assert(tilted.q.v.norm()<.001);
    for(uint64_t i=2601;i<=8600;i++)
        tilted.update({i*1000000,{0,0,0},{0,1,0}});
    assert(tilted.q.v.norm()<.00001);
    puts("PASS: startup 30 degrees up, lower head, hold level for six seconds");
    auto dll=LoadLibraryW(L".\\xrealair\\bin\\win64\\driver_xrealair.dll");
    assert(dll);
    auto factory=reinterpret_cast<void*(*)(const char*,int*)>(GetProcAddress(dll,"HmdDriverFactory"));
    assert(factory && factory(IServerTrackedDeviceProvider_Version,nullptr));
    assert(!factory("invalid",nullptr));
    FreeLibrary(dll);
    puts("PASS: packet decoding, calibration, yaw, recenter, tilt correction, SteamVR DLL factory");
    return 0;
}
int main(int argc,char** argv) {
    if(argc==2 && !strcmp(argv[1],"--test")) return tests();
    if(argc==2 && !strcmp(argv[1],"--gravity")) {
        Air tap;
        if(!tap.observe()) return 1;
        Vec acc{};
        for(int i=0;i<250;i++){
            Sample s;
            if(!tap.read(s)) return 2;
            acc=acc+s.acc;
        }
        acc=acc*(1./250);
        Tracker t;
        t.up=acc*(1/acc.norm());
        t.levelFromGravity();
        auto f=t.q.rotate({0,0,-1});
        printf("Mean acceleration %.3f %.3f %.3f g, gravity pitch %.2f degrees\n",
            acc.x,acc.y,acc.z,atan2(f.y,hypot(f.x,f.z))*57.296);
        return 0;
    }
    if(argc==2 && (!strcmp(argv[1],"--stereo") || !strcmp(argv[1],"--mirror"))) {
        Air control;
        bool ok=control.displayMode(!strcmp(argv[1],"--stereo"));
        puts(ok?"Mode acknowledged.":"No success acknowledgement. Check the display resolution.");
        Sleep(4000);
        Screen{}.find(true);
        return ok ? 0 : 1;
    }
    Screen screen;
    bool stereo=screen.find(true);
    puts(stereo?"Stereo candidate found. Verify it is the Air.":"Need exactly one secondary 3840x1080 display.");
    Air air;
    if(!air.open()) {
        puts("Cannot open/start original Air USB IMU (3318:0424 MI_03). Check USB data and close tracking apps.");
        return 1;
    }
    puts("Hold still facing forward until calibrated. Then turn left, look up and tilt. Esc exits.");
    Tracker t;
    auto start=GetTickCount64(),next=start;
    Vec peak{};
    unsigned samples=0;
    while(GetTickCount64()-start<20000 && !(GetAsyncKeyState(VK_ESCAPE)&0x8000)) {
        Sample s;
        if(!air.read(s)) { puts("No valid IMU report."); return 2; }
        t.update(s);
        ++samples;
        if(GetTickCount64()>=next) {
            next=GetTickCount64()+100;
            auto f=t.q.rotate({0,0,-1}),r=t.q.rotate({1,0,0});
            double yaw=atan2(-f.x,-f.z)*57.296;
            double pitch=atan2(f.y,hypot(f.x,f.z))*57.296;
            double roll=atan2(r.y,t.q.rotate({0,1,0}).y)*57.296;
            peak={fmax(peak.x,fabs(yaw)),fmax(peak.y,fabs(pitch)),fmax(peak.z,fabs(roll))};
            printf("\r%s  gravity %.2f g   left %6.1f   up %6.1f   roll %6.1f   ",
                t.ready?"Tracking   ":"Calibrating",s.acc.norm(),yaw,pitch,roll);
            fflush(stdout);
        }
    }
    printf("\n%u reports. Peak angles in degrees: yaw %.1f, pitch %.1f, roll %.1f.\n",
        samples,peak.x,peak.y,peak.z);
    return stereo && t.ready ? 0 : 3;
}
