#include "air.h"
#include "telemetry.h"
#include "vendor/openvr/openvr_driver.h"
#include <thread>
#include <atomic>
#include <mutex>
using namespace vr;

class Headset final : public ITrackedDeviceServerDriver, public IVRDisplayComponent {
    std::thread worker;
    std::atomic<bool> running{false};
    std::mutex lock;
    DriverPose_t pose{};
    void track() {
        Tracker t;
        Feed feed(true);
        HANDLE request=CreateEventW(nullptr,FALSE,FALSE,L"Local\\AirXR.Center.Request");
        HANDLE applied=CreateEventW(nullptr,FALSE,FALSE,L"Local\\AirXR.Center.Applied");
        HANDLE trimFile=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,
                                          0,sizeof(LONG),L"Local\\AirXR.Pitch");
        auto trim=trimFile?static_cast<volatile LONG*>(MapViewOfFile(trimFile,FILE_MAP_WRITE,0,0,sizeof(LONG))):nullptr;
        if(trim) InterlockedExchange(trim,0);
        bool down=false;
        while(running) {
            Sample s;
            bool connected=air.read(s);
            if(connected) t.update(s);
            bool key=(GetAsyncKeyState(VK_F8)&0x8000)!=0;
            bool requested=request && WaitForSingleObject(request,0)==WAIT_OBJECT_0;
            bool reset=connected && t.ready && (requested || (key && !down));
            if(reset) {
                t.center();
                if(trim) InterlockedExchange(trim,0);
            }
            down=key;
            Tracker output=t;
            LONG degrees=trim?*trim:0;
            if(degrees && degrees>=-45 && degrees<=45)
                output.q=t.q*Rotation::pitch(degrees*0.0174532925199433);
            if(connected) feed.publish(output,s);
            DriverPose_t p{};
            p.qWorldFromDriverRotation.w=p.qDriverFromHeadRotation.w=1;
            p.qRotation={output.q.w,output.q.v.x,output.q.v.y,output.q.v.z};
            p.vecPosition[1]=1.2;
            p.vecAngularVelocity[0]=t.velocity.x;
            p.vecAngularVelocity[1]=t.velocity.y;
            p.vecAngularVelocity[2]=t.velocity.z;
            p.deviceIsConnected=connected;
            p.poseIsValid=connected && t.ready;
            p.willDriftInYaw=true;
            p.result=!connected ? TrackingResult_Running_OutOfRange :
                t.ready ? TrackingResult_Running_OK : TrackingResult_Calibrating_InProgress;
            {
                std::lock_guard guard(lock);
                pose=p;
            }
            if(reset && requested && applied) SetEvent(applied);
            if(!connected) break;
        }
        if(request) CloseHandle(request);
        if(applied) CloseHandle(applied);
        if(trim) UnmapViewOfFile(const_cast<LONG*>(trim));
        if(trimFile) CloseHandle(trimFile);
    }
public:
    Screen screen;
    Air air;
    TrackedDeviceIndex_t index=k_unTrackedDeviceIndexInvalid;
    EVRInitError Activate(TrackedDeviceIndex_t id) override {
        auto props=VRProperties();
        auto h=props->TrackedDeviceToPropertyContainer(id);
        props->SetStringProperty(h,Prop_ModelNumber_String,"XREAL Air");
        props->SetStringProperty(h,Prop_ManufacturerName_String,"XREAL");
        props->SetStringProperty(h,Prop_SerialNumber_String,"air-0424");
        props->SetUint64Property(h,Prop_CurrentUniverseId_Uint64,0x33180424);
        props->SetBoolProperty(h,Prop_WillDriftInYaw_Bool,true);
        props->SetBoolProperty(h,Prop_IsOnDesktop_Bool,true);
        props->SetBoolProperty(h,Prop_ReportsTimeSinceVSync_Bool,false);
        props->SetFloatProperty(h,Prop_UserIpdMeters_Float,0.064f);
        props->SetFloatProperty(h,Prop_DisplayFrequency_Float,float(screen.hz));
        props->SetFloatProperty(h,Prop_SecondsFromVsyncToPhotons_Float,0.5f/screen.hz);
        index=id;
        running=true;
        worker=std::thread(&Headset::track,this);
        return VRInitError_None;
    }
    void Deactivate() override {
        running=false;
        if(worker.joinable()) worker.join();
        index=k_unTrackedDeviceIndexInvalid;
    }
    DriverPose_t GetPose() override { std::lock_guard guard(lock); return pose; }
    void EnterStandby() override {}
    void DebugRequest(const char*,char* out,uint32_t n) override { if(n && out) *out=0; }
    void* GetComponent(const char* name) override {
        return !strcmp(name,IVRDisplayComponent_Version) ? static_cast<IVRDisplayComponent*>(this) : nullptr;
    }
    bool IsDisplayOnDesktop() override { return true; }
    bool IsDisplayRealDisplay() override { return true; }
    void GetWindowBounds(int32_t* x,int32_t* y,uint32_t* w,uint32_t* h) override {
        *x=screen.x; *y=screen.y; *w=3840; *h=1080;
    }
    void GetRecommendedRenderTargetSize(uint32_t* w,uint32_t* h) override { *w=1920; *h=1080; }
    void GetEyeOutputViewport(EVREye e,uint32_t* x,uint32_t* y,uint32_t* w,uint32_t* h) override {
        *x=e==Eye_Left ? 0 : 1920; *y=0;
        GetRecommendedRenderTargetSize(w,h);
    }
    void GetProjectionRaw(EVREye,float* l,float* r,float* t,float* b) override {
        *r=0.370f; *l=-*r; *b=*r*9/16; *t=-*b;
    }
    DistortionCoordinates_t ComputeDistortion(EVREye,float u,float v) override {
        return {{u,v},{u,v},{u,v}};
    }
    bool ComputeInverseDistortion(HmdVector2_t* out,EVREye,uint32_t,float u,float v) override {
        *out={{u,v}}; return true;
    }
};

class Provider final : public IServerTrackedDeviceProvider {
    Headset hmd;
public:
    EVRInitError Init(IVRDriverContext* context) override {
        VR_INIT_SERVER_DRIVER_CONTEXT(context);
        if(!hmd.screen.find() || !hmd.air.open()) {
            VRDriverLog()->Log("Air requires one secondary 3840x1080 screen and USB 3318:0424 interface 3");
            VR_CLEANUP_SERVER_DRIVER_CONTEXT();
            return VRInitError_Init_HmdNotFound;
        }
        if(!VRServerDriverHost()->TrackedDeviceAdded("air-0424",TrackedDeviceClass_HMD,&hmd)) {
            Cleanup();
            return VRInitError_Driver_Failed;
        }
        return VRInitError_None;
    }
    void Cleanup() override {
        hmd.Deactivate();
        hmd.air.close();
        VR_CLEANUP_SERVER_DRIVER_CONTEXT();
    }
    void RunFrame() override {
        if(hmd.index!=k_unTrackedDeviceIndexInvalid)
            VRServerDriverHost()->TrackedDevicePoseUpdated(hmd.index,hmd.GetPose(),sizeof(DriverPose_t));
    }
    const char* const* GetInterfaceVersions() override { return k_InterfaceVersions; }
    bool ShouldBlockStandbyMode() override { return false; }
    void EnterStandby() override {}
    void LeaveStandby() override {}
};

extern "C" __declspec(dllexport) void* HmdDriverFactory(const char* name,int* error) {
    if(!strcmp(name,IServerTrackedDeviceProvider_Version)) {
        static Provider provider;
        return &provider;
    }
    if(error) *error=VRInitError_Init_InterfaceNotFound;
    return nullptr;
}
