using System;
using System.IO;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32;

sealed class RuntimeSession {
    const string key=@"HKEY_LOCAL_MACHINE\SOFTWARE\Khronos\OpenXR\1";
    Process helper;
    EventWaitHandle stop;
    static string Get(string name) {
        return Registry.GetValue(key,name,null) as string;
    }
    public string Active {get {return Get("ActiveRuntime");}}
    public bool Pending {get {return Get("AirXRPreviousRuntime")!=null;}}
    public bool Owned {get {return helper!=null && !helper.HasExited;}}
    public bool Steam(string manifest) {
        return String.Equals(Active,manifest,StringComparison.OrdinalIgnoreCase) && File.Exists(manifest);
    }
    Process Start(string args) {
        var path=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"AirRuntime.exe");
        return Process.Start(new ProcessStartInfo(path,args) {
            UseShellExecute=true,Verb="runas",WorkingDirectory=Path.GetDirectoryName(path)
        });
    }
    void Release() {
        if(stop!=null) stop.Dispose();
        if(helper!=null) helper.Dispose();
        stop=null; helper=null;
    }
    public async Task Enable(string manifest) {
        if(Steam(manifest) && (!Pending || Owned)) return;
        if(Owned) throw new Exception("The previous runtime session is still closing.");
        Release();
        string id=Guid.NewGuid().ToString("N");
        stop=new EventWaitHandle(false,EventResetMode.ManualReset,@"Local\AirXR.Stop."+id);
        try {
            helper=Start(Process.GetCurrentProcess().Id+" "+id);
            for(int i=0;i<100;i++) {
                if(Steam(manifest) && Pending && Owned) return;
                if(helper.HasExited) break;
                await Task.Delay(100);
            }
            throw new Exception("SteamVR switch failed. Verify Oculus and SteamVR are installed at their default paths.");
        } catch {
            if(stop!=null) stop.Set();
            if(!Owned) Release();
            throw;
        }
    }
    public void Restore() {
        if(stop!=null) stop.Set();
        if(Owned && !helper.WaitForExit(4000)) throw new Exception("Still restoring OpenXR. Please retry.");
        Release();
        if(Pending) {
            using(var repair=Start("restore")) {
                if(!repair.WaitForExit(4000) || repair.ExitCode!=0 || Pending)
                    throw new Exception("OpenXR restoration failed. Retry or select Oculus in Meta Quest Link.");
            }
        }
    }
}
