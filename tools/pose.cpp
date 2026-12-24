#include <windows.h>
#include <cstdio>
#include <cmath>
#include "vendor/openvr/openvr.h"
using namespace vr;
int main(int argc,char** argv) {
    auto lib=LoadLibraryW(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\bin\\win64\\openvr_api.dll");
    if(!lib) return 1;
    auto init=(decltype(&VR_InitInternal2))GetProcAddress(lib,"VR_InitInternal2");
    auto api=(decltype(&VR_GetGenericInterface))GetProcAddress(lib,"VR_GetGenericInterface");
    auto stop=(decltype(&VR_ShutdownInternal))GetProcAddress(lib,"VR_ShutdownInternal");
    if(!init||!api||!stop) return 2;
    EVRInitError err{};
    init(&err,VRApplication_Background,nullptr);
    if(err) {printf("SteamVR error %d\n",err);return 3;}
    auto sys=(IVRSystem*)api(IVRSystem_Version,&err);
    if(!sys) {stop();return 4;}
    auto setup=(IVRChaperoneSetup*)api(IVRChaperoneSetup_Version,&err);
    auto universe=sys->GetUint64TrackedDeviceProperty(0,Prop_CurrentUniverseId_Uint64);
    printf("Universe %llu\n",universe);
    if(argc==2 && !strcmp(argv[1],"--fix-air-height")) {
        if(!setup || universe!=0x33180424) {stop();return 5;}
        TrackedDevicePose_t raw{},standing{};
        sys->GetDeviceToAbsoluteTrackingPose(TrackingUniverseRawAndUncalibrated,0,&raw,1);
        sys->GetDeviceToAbsoluteTrackingPose(TrackingUniverseStanding,0,&standing,1);
        setup->RevertWorkingCopy();
        HmdMatrix34_t origin{};
        if(!setup->GetWorkingStandingZeroPoseToRawTrackingPose(&origin) ||
           !raw.bPoseIsValid || !standing.bPoseIsValid ||
           fabs(raw.mDeviceToAbsoluteTracking.m[1][3]-1.2)>.01 ||
           fabs(origin.m[1][3]+standing.mDeviceToAbsoluteTracking.m[1][3]-1.2)>.02) {
            stop(); return 6;
        }
        printf("Standing origin Y %.4f -> 0\n",origin.m[1][3]);
        origin.m[1][3]=0;
        setup->SetWorkingStandingZeroPoseToRawTrackingPose(&origin);
        if(!setup->CommitWorkingCopy(EChaperoneConfigFile_Live)) {stop();return 7;}
        Sleep(500);
    }
    for(int i=0;i<3;i++){
        TrackedDevicePose_t p{};
        sys->GetDeviceToAbsoluteTrackingPose((ETrackingUniverseOrigin)i,0,&p,1);
        auto& m=p.mDeviceToAbsoluteTracking.m;
        printf("%s valid=%d height=%.3fm yaw=%.2f pitch=%.2f roll=%.2f\n",
            i==0?"seated":i==1?"standing":"raw",p.bPoseIsValid,m[1][3],
            atan2(m[0][2],m[2][2])*57.296,atan2(-m[1][2],hypot(m[0][2],m[2][2]))*57.296,
            atan2(m[1][0],m[1][1])*57.296);
    }
    stop();
}
