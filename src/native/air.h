#pragma once
#define NOMINMAX
#include <windows.h>
#include <cfgmgr32.h>
extern "C" {
#include <hidsdi.h>
}
#include <vector>
#include <cstdio>
#include "tracking.h"

struct Screen {
    int x=0,y=0,hz=60;
    int width=0,height=0;
    bool find(bool verbose=false) {
        width=height=0;
        int matches=0;
        DISPLAY_DEVICEW d{sizeof d};
        for(DWORD i=0;EnumDisplayDevicesW(nullptr,i,&d,0);++i) {
            DEVMODEW m{};
            m.dmSize=sizeof m;
            if(!(d.StateFlags&DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) ||
               !EnumDisplaySettingsW(d.DeviceName,ENUM_CURRENT_SETTINGS,&m)) continue;
            bool primary=d.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE;
            if(verbose) printf("%ls %lux%lu %lu Hz at %ld,%ld%s\n",d.DeviceName,
                m.dmPelsWidth,m.dmPelsHeight,m.dmDisplayFrequency,m.dmPosition.x,m.dmPosition.y,primary?" primary":"");
            DISPLAY_DEVICEW monitor{sizeof monitor};
            if(!EnumDisplayDevicesW(d.DeviceName,0,&monitor,0)) continue;
            if(_wcsnicmp(monitor.DeviceID,L"MONITOR\\MRG",11) &&
               _wcsicmp(monitor.DeviceString,L"Air") && !wcsstr(monitor.DeviceString,L"(Air)")) continue;
            width=m.dmPelsWidth;
            height=m.dmPelsHeight;
            hz=m.dmDisplayFrequency>1 ? m.dmDisplayFrequency : 60;
            if(!primary && width==3840 && height==1080) {
                ++matches;
                x=m.dmPosition.x;
                y=m.dmPosition.y;
                hz=m.dmDisplayFrequency>1 ? m.dmDisplayFrequency : 60;
            }
        }
        return matches==1;
    }
};

class Air {
    HANDLE device=INVALID_HANDLE_VALUE;
    HANDLE event=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    DWORD transfer(uint8_t* data,bool write) {
        OVERLAPPED op{};
        op.hEvent=event;
        ResetEvent(event);
        DWORD n=0;
        BOOL ok=write ? WriteFile(device,data,65,&n,&op) : ReadFile(device,data,65,&n,&op);
        if(!ok) {
            if(GetLastError()!=ERROR_IO_PENDING) return 0;
            if(WaitForSingleObject(event,250)!=WAIT_OBJECT_0) {
                CancelIoEx(device,&op);
                GetOverlappedResult(device,&op,&n,TRUE);
                return 0;
            }
            if(!GetOverlappedResult(device,&op,&n,FALSE)) return 0;
        }
        return n;
    }
public:
    Air()=default;
    Air(const Air&)=delete;
    Air& operator=(const Air&)=delete;
    ~Air() { close(); if(event) CloseHandle(event); }
    void close() {
        if(device!=INVALID_HANDLE_VALUE) CloseHandle(device);
        device=INVALID_HANDLE_VALUE;
    }
private:
    bool connect(const wchar_t* id,bool checkOnly=false,DWORD access=GENERIC_READ|GENERIC_WRITE) {
        close();
        GUID guid;
        HidD_GetHidGuid(&guid);
        ULONG size=0;
        if(!event || CM_Get_Device_Interface_List_SizeW(&size,&guid,nullptr,0)!=CR_SUCCESS || !size) return false;
        std::vector<wchar_t> list(size);
        if(CM_Get_Device_Interface_ListW(&guid,nullptr,list.data(),size,0)!=CR_SUCCESS) return false;
        for(auto p=list.data();*p;p+=wcslen(p)+1) {
            CharLowerBuffW(p,DWORD(wcslen(p)));
            if(!wcsstr(p,id)) continue;
            if(checkOnly) return true;
            device=CreateFileW(p,access,FILE_SHARE_READ|FILE_SHARE_WRITE,
                nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
            if(device!=INVALID_HANDLE_VALUE) return true;
        }
        return false;
    }
public:
    bool present() { return connect(L"vid_3318&pid_0424&mi_03",true); }
    bool observe() { return connect(L"vid_3318&pid_0424&mi_03",false,GENERIC_READ); }
    bool open() {
        if(!connect(L"vid_3318&pid_0424&mi_03")) return false;
        uint8_t start[65]={0,0xaa,0xc5,0xd1,0x21,0x42,4,0,0x19,1};
        return transfer(start,true)==65;
    }
    bool displayMode(bool stereo) {
        if(!connect(L"vid_3318&pid_0424&mi_04")) return false;
        // Air MCU command 8, full stereo 60 Hz or mirror 120 Hz.
        uint8_t buf[65]={0,0xfd,0,0,0,0,18,0,0x37,0x13};
        buf[16]=8;
        buf[23]=stereo ? 3 : 11;
        uint32_t crc=0xffffffff;
        for(int i=6;i<24;i++) {
            crc^=buf[i];
            for(int bit=0;bit<8;bit++) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
        }
        crc=~crc;
        memcpy(buf+2,&crc,4);
        if(transfer(buf,true)!=65) return false;
        for(int i=0;i<16;i++) {
            DWORD n=transfer(buf,false);
            if(n<64) break;
            auto p=buf+(n==65);
            if(p[0]==0xfd && little<uint16_t>(p+15)==8 && p[5]>=18) return p[22]==0;
        }
        return false;
    }
    bool read(Sample& s) {
        uint8_t data[65];
        for(int i=0;i<16;i++) {
            DWORD n=transfer(data,false);
            if(!n) return false;
            if(decode(data,n,s)) return true;
        }
        return false;
    }
};
