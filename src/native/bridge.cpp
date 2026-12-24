#include "telemetry.h"

#define API extern "C" __declspec(dllexport)
API int Devices(int* size) {
    Screen screen;
    bool stereo=screen.find();
    size[0]=screen.width; size[1]=screen.height; size[2]=screen.hz;
    return (Air{}.present()?1:0) | (stereo?2:0);
}
API int SwitchMode(int stereo) { return Air{}.displayMode(stereo!=0); }

struct Session { Air air; Tracker tracker; };
API Session* BeginGyro() {
    auto session=new Session;
    if(session->air.open()) return session;
    delete session;
    return nullptr;
}
API void EndGyro(Session* session) { delete session; }
API int ReadGyro(Session* session,double* values,int center) {
    Reading result{};
    if(session) {
        Sample s;
        if(!session->air.read(s)) return 0;
        if(center) session->tracker.center();
        session->tracker.update(s);
        result=measure(session->tracker,s);
    } else if(!Feed(false).read(result)) return 0;
    memcpy(values,result.data,sizeof result.data);
    return 1;
}
API int TestFeed() {
    // Never overwrite the live headset feed during a build or smoke test.
    wchar_t name[64];
    swprintf_s(name,L"Local\\AirXR.TestPose.%lu",GetCurrentProcessId());
    Feed writer(true,name);
    Tracker t;
    Sample s{10,{1,2,-3},{0,1,0}};
    writer.publish(t,s);
    Reading result{};
    return Feed(false,name).read(result) && fabs(result.data[5]+171.88734)<.001;
}
