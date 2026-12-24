using System;
using System.IO;
using System.Diagnostics;
using System.Threading;
using Microsoft.Win32;

// Separate x64 helper. It never launches games, loads the driver, or accepts
// a runtime path from the unelevated panel.
class RuntimeGuard {
    const string key=@"SOFTWARE\Khronos\OpenXR\1";
    const string active="ActiveRuntime", saved="AirXRPreviousRuntime";
    static readonly string steam=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
        @"Steam\steamapps\common\SteamVR\steamxr_win64.json");
    static readonly string oculus=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
        @"Oculus\Support\oculus-runtime\oculus_openxr_64.json");
    static bool Same(string a,string b) {return string.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    static string Read(RegistryKey k,string name) {return k.GetValue(name) as string;}
    static bool Restore(RegistryKey k) {
        string original=Read(k,saved);
        if(original==null) return true;
        if(!Same(original,oculus)) return false;
        if(Same(Read(k,active),steam)) {
            if(!File.Exists(original)) return false;
            k.SetValue(active,original);
            if(!Same(Read(k,active),original)) return false;
        }
        // Respect a different selection made by the user during this session.
        k.DeleteValue(saved,false);
        k.Flush();
        return true;
    }
    static int Run(RegistryKey k,Process parent,EventWaitHandle stop) {
        if(!Restore(k)) return 2;
        if(parent==null) return 0;
        string original=Read(k,active);
        if(Same(original,steam)) return 0;
        if(!Same(original,oculus) || !File.Exists(original) || !File.Exists(steam)
            || !File.Exists(Path.Combine(Path.GetDirectoryName(steam),@"bin\vrclient_x64.dll"))) return 3;
        if(parent.HasExited || stop.WaitOne(0)) return 4;
        try {
            k.SetValue(saved,original);
            k.Flush();
            if(!Same(Read(k,active),original)) return 5;
            k.SetValue(active,steam);
            k.Flush();
            if(!Same(Read(k,active),steam)) return 6;
            while(!stop.WaitOne(200) && !parent.HasExited && Same(Read(k,active),steam)) {}
        } finally {
            if(!Restore(k)) throw new IOException("Restore failed");
        }
        return 0;
    }
    static int Main(string[] args) {
        try {
            bool recovery=args.Length==1 && args[0]=="restore";
            int pid=0;
            Guid id=Guid.Empty;
            if(!recovery && (args.Length!=2 || !int.TryParse(args[0],out pid) || !Guid.TryParseExact(args[1],"N",out id))) return 1;
            using(var parent=recovery?null:Process.GetProcessById(pid))
            using(var stop=recovery?null:EventWaitHandle.OpenExisting(@"Local\AirXR.Stop."+id.ToString("N")))
            using(var guard=new Mutex(false,@"Global\AirXR.RuntimeGuard.v1"))
            using(var k=Registry.LocalMachine.OpenSubKey(key,true)) {
                if(k==null) return 7;
                try { if(!guard.WaitOne(0)) return 8; } catch(AbandonedMutexException) {}
                try {return Run(k,parent,stop);}
                finally {guard.ReleaseMutex();}
            }
        } catch(Exception) {return 9;}
    }
}
