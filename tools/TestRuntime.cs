using System;
using System.IO;
using System.Diagnostics;
class TestRuntime {
    static int Main() {
        var session=new RuntimeSession();
        string original=session.Active;
        if(session.Pending || !original.EndsWith("oculus_openxr_64.json",StringComparison.OrdinalIgnoreCase)) return 2;
        try {
            string manifest=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86),
                @"Steam\steamapps\common\SteamVR\steamxr_win64.json");
            session.Enable(manifest).GetAwaiter().GetResult();
            Console.WriteLine("Temporary runtime: "+session.Active);
            if(!session.Owned || !session.Steam(manifest)) return 3;
        } catch(Exception e) { Console.WriteLine(e.Message); return 4; }
        finally {
            session.Restore();
            Console.WriteLine("After restore: "+session.Active);
        }
        return session.Active==original && !session.Pending?0:5;
    }
}
