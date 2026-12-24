#pragma once
#include "air.h"

struct Reading {
    double data[7]; // yaw, pitch, roll, X/Y/Z degrees per second, ready
    ULONGLONG time;
};
inline Reading measure(const Tracker& t,const Sample& s) {
    auto f=t.q.rotate({0,0,-1}),r=t.q.rotate({1,0,0});
    constexpr double deg=57.295779513;
    auto rate=s.gyro*deg;
    return {{atan2(-f.x,-f.z)*deg,atan2(f.y,hypot(f.x,f.z))*deg,
             atan2(r.y,t.q.rotate({0,1,0}).y)*deg,rate.x,rate.y,rate.z,
             t.ready?1.:0.},GetTickCount64()};
}

// Single driver writer. Readers retry if the sequence changes during a copy.
class Feed {
    struct Block { volatile LONG seq; Reading sample; };
    HANDLE file=nullptr;
    Block* view=nullptr;
public:
    explicit Feed(bool writer,const wchar_t* name=L"Local\\AirXR.Pose.v1") {
        file=writer ? CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Block),name)
                    : OpenFileMappingW(FILE_MAP_READ,FALSE,name);
        if(file) view=(Block*)MapViewOfFile(file,writer?FILE_MAP_WRITE:FILE_MAP_READ,0,0,sizeof(Block));
        if(writer && view) InterlockedExchange(&view->seq,0);
    }
    ~Feed() { if(view) UnmapViewOfFile(view); if(file) CloseHandle(file); }
    void publish(const Tracker& t,const Sample& s) {
        if(!view) return;
        InterlockedIncrement(&view->seq);
        view->sample=measure(t,s);
        InterlockedIncrement(&view->seq);
    }
    bool read(Reading& out) {
        if(!view) return false;
        for(int i=0;i<4;i++) {
            auto before=view->seq;
            if(!before || before%2) continue;
            MemoryBarrier();
            out=view->sample;
            MemoryBarrier();
            if(before==view->seq) return GetTickCount64()-out.time<500;
        }
        return false;
    }
};
