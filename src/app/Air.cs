using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Shapes;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using System.Web.Script.Serialization;
using Path=System.IO.Path;

class AirPanel {
    [DllImport("AirBridge.dll")] static extern int Devices([Out] int[] size);
    [DllImport("AirBridge.dll")] static extern int SwitchMode(int stereo);
    [DllImport("AirBridge.dll")] static extern IntPtr BeginGyro();
    [DllImport("AirBridge.dll")] static extern void EndGyro(IntPtr session);
    [DllImport("AirBridge.dll")] static extern int ReadGyro(IntPtr session,[Out] double[] values,int center);
    [DllImport("AirBridge.dll")] static extern int TestFeed();

    readonly Window w;
    readonly RuntimeSession session=new RuntimeSession();
    readonly string folder=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"xrealair");
    readonly string paths=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"openvr","openvrpaths.vrpath");
    string bin=@"C:\Program Files (x86)\Steam\steamapps\common\SteamVR\bin\win64";
    public class RegistryData { public string[] external_drivers {get;set;} public string[] runtime {get;set;} }
    bool registered,stereo,desktop,busy,expanded,closing,configOk,changingView;
    volatile bool vr,usb;
    volatile double[] latest;
    volatile string sensor="Waiting for USB";
    int recenter;
    bool driverReady,centering;
    Task reader;
    CancellationTokenSource cancel;
    readonly DispatcherTimer poll=new DispatcherTimer(), plot=new DispatcherTimer();
    TextBlock Text(string name) {return (TextBlock)w.FindName(name);}
    Button Btn(string name) {return (Button)w.FindName(name);}
    void Note(string s) {Text("Info").Text=s;}
    readonly string launcher=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
        @"Roberts Space Industries\RSI Launcher\RSI Launcher.exe");
    static string RuntimeName(string manifest) {
        string file=Path.GetFileName(manifest??"").ToLowerInvariant();
        if(file=="steamxr_win64.json") return "SteamVR";
        if(file=="oculus_openxr_64.json") return "Oculus";
        return file.Length==0?"Unknown":"Other";
    }
    void Pitch(int? change=null) {
        bool available=false;
        int degrees=0;
        if(driverReady) {
            try {
                using(var file=MemoryMappedFile.OpenExisting(@"Local\AirXR.Pitch",MemoryMappedFileRights.ReadWrite))
                using(var view=file.CreateViewAccessor(0,4)) {
                    degrees=view.ReadInt32(0);
                    if(change.HasValue) {
                        degrees=change.Value==0?0:Math.Max(-44,Math.Min(44,degrees+change.Value));
                        view.Write(0,degrees);
                    }
                    available=true;
                }
            } catch(IOException) {} catch(UnauthorizedAccessException) {}
        }
        Text("TrimValue").Text=available?"View pitch    "+degrees.ToString("+0;-0;0")+"°":"View pitch";
        Btn("PitchDown").IsEnabled=available && degrees> -44 && !centering;
        Btn("PitchUp").IsEnabled=available && degrees<44 && !centering;
        Btn("PitchZero").IsEnabled=available && degrees!=0 && !centering;
    }
    void StarCitizen(bool ready) {
        string runtime="Unknown";
        try {
            string manifest=Microsoft.Win32.Registry.GetValue(
                @"HKEY_LOCAL_MACHINE\SOFTWARE\Khronos\OpenXR\1","ActiveRuntime",null) as string;
            if(File.Exists(manifest)) runtime=RuntimeName(manifest);
        } catch(System.Security.SecurityException) {}
        var values=new double[7];
        bool tracking=vr && ready && ReadGyro(IntPtr.Zero,values,0)!=0 && values[6]>0;
        driverReady=tracking;
        Pitch();
        var preview=latest;
        Btn("Center").IsEnabled=!busy && !centering && (vr?tracking:expanded && preview!=null && preview[6]>0);
        Text("Runtime").Text="Default  ·  "+runtime+"     /     "+(tracking?"Air tracking live":"Air tracking pending");
        Text("Runtime").Foreground=tracking?Brushes.Turquoise:Brushes.SandyBrown;
        bool installed=File.Exists(launcher);
        bool selected=session.Steam(SteamManifest());
        Btn("Rsi").IsEnabled=installed && !busy && tracking && selected;
        Btn("RuntimeSwitch").Content=session.Pending?"Restore Oculus":"Use SteamVR";
        Btn("RuntimeSwitch").IsEnabled=!busy && (session.Pending || ready && !selected);
        Text("Session").Text=session.Owned?"Temporary SteamVR session":session.Pending?"Restore previous runtime":"Windows OpenXR  ·  "+runtime;
        Text("Guidance").Text=!installed?"RSI Launcher was not found at the default installation path.":
            !File.Exists(SteamManifest())?"SteamVR OpenXR manifest missing. Check the SteamVR installation.":
            !ready?"Turn XR on with SteamVR closed. Then start SteamVR and hold still for calibration.":
            !selected?"Click Use SteamVR before starting the game. Windows will ask for permission to change OpenXR.":
            !vr?"Start SteamVR and hold still for calibration before launching the game.":
            !tracking?"Waiting for the Air driver. Hold still and check that SteamVR detects the Air headset.":
            Running("StarCitizen")?"Game running. A runtime change requires a fresh game and launcher session.":
            Running("RSI Launcher")?"Enable VR Support for LIVE or PTU in RSI Launcher, then start the game.":
            "Open RSI Launcher and enable VR Support under Settings → Games → LIVE or PTU.";
    }
    string SteamManifest() {return Path.GetFullPath(Path.Combine(bin,@"..\..\steamxr_win64.json"));}
    ProcessStartInfo RsiStart() {
        var info=new ProcessStartInfo(launcher){WorkingDirectory=Path.GetDirectoryName(launcher),UseShellExecute=false};
        info.EnvironmentVariables.Remove("XR_RUNTIME_JSON");
        return info;
    }
    static bool Running(string name="vrserver") {
        bool active=false;
        foreach(var p in Process.GetProcessesByName(name)) { active=true; p.Dispose(); }
        return active;
    }
    void LoadPaths() {
        registered=false;
        configOk=false;
        try {
            string location=File.Exists(paths)?paths:Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),@"AppData\Local\openvr\openvrpaths.vrpath");
            var data=new JavaScriptSerializer().Deserialize<RegistryData>(File.ReadAllText(location));
            if(data.runtime!=null && data.runtime.Length>0) bin=Path.Combine(data.runtime[0],@"bin\win64");
            foreach(string dir in data.external_drivers??new string[0])
                if(String.Equals(Path.GetFullPath(dir).TrimEnd('\\'),folder,StringComparison.OrdinalIgnoreCase)) registered=true;
            configOk=File.Exists(Path.Combine(bin,"vrpathreg.exe"));
        } catch(Exception) { configOk=false; }
    }
    void Refresh() {
        var size=new int[3];
        int flags=Devices(size);
        usb=(flags&1)!=0; stereo=(flags&2)!=0;
        desktop=size[0]==1920 && size[1]==1080;
        vr=Running();
        LoadPaths();
        bool ready=registered && stereo && usb;
        StarCitizen(ready);
        Text("Usb").Text=usb?"USB connected":"USB disconnected";
        ((Ellipse)w.FindName("Dot")).Fill=usb?Brushes.Turquoise:Brushes.SandyBrown;
        Text("Display").Text=size[0]==0?"No Air display detected":String.Format("{0} × {1}   ·   {2} Hz",size[0],size[1],size[2]);
        Text("Mode").Text=busy?"Switching…":ready?(session.Steam(SteamManifest())?"XR mode on":"Stereo ready"):registered||stereo?"XR mode incomplete":"XR mode off";
        Text("Driver").Text=!configOk?"SteamVR paths unavailable":registered?"Air driver registered":"Air driver inactive";
        Btn("Toggle").Content=busy?"Please wait":registered?"Turn XR off":"Turn XR on";
        Btn("Toggle").IsEnabled=!busy && !changingView && !vr && configOk && (registered || usb && (stereo || desktop));
        Btn("Launch").Content=vr?"SteamVR running":"Start SteamVR";
        Btn("Launch").IsEnabled=ready && session.Steam(SteamManifest()) && !vr && !busy && !changingView;
        Btn("Gyro").IsEnabled=!busy && !changingView;
        if(!expanded) Text("Source").Text=driverReady?"F8 instant  ·  Button 3s":vr?"Waiting for tracking":"Show gyro for USB preview";
    }
    async Task Register(bool enable) {
        if(!configOk || Running()) throw new Exception("Close SteamVR and check the SteamVR installation.");
        if(registered==enable) return;
        var psi=new ProcessStartInfo(Path.Combine(bin,"vrpathreg.exe"),(enable?"adddriver":"removedriver")+" \""+folder+"\"");
        psi.CreateNoWindow=true; psi.UseShellExecute=false;
        await Task.Run(delegate {
            using(var p=Process.Start(psi)) {
                if(!p.WaitForExit(8000)) throw new Exception("SteamVR registration timed out. Check driver status.");
            }
        });
        LoadPaths();
        if(!configOk || registered!=enable) throw new Exception("SteamVR did not confirm the driver change. Check its installation.");
    }
    async Task Change() {
        if(busy) return;
        Refresh();
        if(!Btn("Toggle").IsEnabled) return;
        bool on=!registered;
        busy=true; Refresh();
        try {
            await StopReader();
            if(on && !File.Exists(Path.Combine(folder,@"bin\win64\driver_xrealair.dll"))) throw new Exception("Air driver missing. Run build.cmd.");
            if(!on) {session.Restore(); await Register(false);}
            if(!on && !usb) {Note("Air driver disabled. Reconnect the glasses to check desktop mode.");return;}
            if(on ? !stereo : !desktop) {
                Note("Waiting for the Air display to reconnect…");
                await Task.Run(()=>SwitchMode(on?1:0));
                for(int i=0;i<30;i++) {
                    await Task.Delay(500); Refresh();
                    if(usb && (on?stereo:desktop)) break;
                }
                if(!usb || !(on?stereo:desktop)) {
                    Note("Display change unconfirmed. Reconnect the Air and check Windows Extend mode. Use brightness + to switch manually.");
                    return;
                }
            }
            if(on) {await Register(true); await session.Enable(SteamManifest());}
            Note(on?"SteamVR selected. Keep Air XR open while playing. Exit SteamVR before turning XR off.":"XR disabled. The Air is in desktop mode.");
        } catch(Exception ex) {Note(ex.Message);}
        finally {busy=false; Refresh(); StartReader();}
    }
    void ReadLoop(CancellationToken stop) {
        while(!stop.IsCancellationRequested) {
            IntPtr handle=IntPtr.Zero;
            bool shared=vr;
            try {
                if(!shared && usb) handle=BeginGyro();
                if(shared || handle!=IntPtr.Zero) {
                    sensor=shared?"Waiting for the Air driver":"Hold still to calibrate";
                    var data=new double[7];
                    long next=0;
                    while(!stop.IsCancellationRequested && vr==shared) {
                        if(ReadGyro(handle,data,Interlocked.Exchange(ref recenter,0))==0) break;
                        long now=Stopwatch.GetTimestamp();
                        if(now>=next) {
                            latest=(double[])data.Clone();
                            next=now+Stopwatch.Frequency/60;
                        }
                        if(shared) Thread.Sleep(16);
                    }
                }
            } finally {if(handle!=IntPtr.Zero) EndGyro(handle);}
            latest=null;
            sensor=vr?"Waiting for SteamVR tracking":usb?"Waiting for sensor data":"Connect the Air via USB";
            stop.WaitHandle.WaitOne(400);
        }
    }
    void StartReader() {
        if(!expanded || busy || closing || reader!=null) return;
        cancel=new CancellationTokenSource();
        reader=Task.Run(()=>ReadLoop(cancel.Token));
    }
    async Task StopReader() {
        if(reader==null) return;
        cancel.Cancel();
        await reader;
        reader=null; cancel.Dispose(); latest=null;
    }
    void Draw() {
        if(!expanded) return;
        var d=latest;
        bool ready=d!=null && d[6]>0;
        Text("Source").Text=d==null?sensor:!ready?"Hold still to calibrate":vr?"SteamVR tracking   ·   F8 to recenter":"Live from USB";
        if(!vr) Btn("Center").IsEnabled=ready && !centering && !busy;
        for(int i=0;i<3;i++) {
            int axis=i==0?4:i==1?3:5;
            Text(new[]{"Yaw","Pitch","Roll"}[i]).Text=ready?d[i].ToString("0.0")+"°":"—";
            Text(new[]{"Y","X","Z"}[i]).Text=d==null?"— °/s":d[axis].ToString("0.0")+" °/s";
            var line=(Polyline)w.FindName(new[]{"A","B","C"}[i]);
            var pts=new PointCollection();
            if(d!=null) {
                foreach(Point p in line.Points) if(p.X>=3) pts.Add(new Point(p.X-3,p.Y));
                pts.Add(new Point(449,42-d[axis]*42/180));
            }
            line.Points=pts;
        }
    }
    static bool RequestCenter(string prefix) {
        using(var request=EventWaitHandle.OpenExisting(prefix+".Request"))
        using(var applied=EventWaitHandle.OpenExisting(prefix+".Applied")) {
            applied.Reset();
            request.Set();
            if(applied.WaitOne(1000)) return true;
            request.Reset();
            return false;
        }
    }
    async Task CenterView() {
        if(centering || busy) return;
        bool driver=vr;
        centering=true;
        Btn("Center").IsEnabled=false;
        try {
            Note(driver?"Face forward and hold still. The driver will reset your view in three seconds.":"Face forward. This resets the USB preview only.");
            for(int i=3;i>0;i--) {
                Btn("Center").Content="Center in "+i;
                await Task.Delay(1000);
                if(closing || busy || driver!=vr || (driver?!driverReady:!expanded || latest==null)) {
                    Note("Recenter cancelled because tracking changed.");
                    return;
                }
            }
            if(driver) {
                bool ok=await Task.Run(()=>RequestCenter(@"Local\AirXR.Center"));
                Note(ok?"Air driver recentered. Press F8 for an instant reset.":"Driver did not confirm the reset. Check tracking and try again.");
            } else {
                Interlocked.Exchange(ref recenter,1);
                Note("USB preview reset requested.");
            }
        } catch(WaitHandleCannotBeOpenedException) {
            Note("Restart SteamVR to load the updated Air driver. F8 works with the previous version.");
        } catch(Exception ex) {Note(ex.Message);}
        finally {
            centering=false;
            Btn("Center").Content="Recenter";
            if(!closing) Refresh();
        }
    }
    static bool TestCenter() {
        string prefix=@"Local\AirXR.Test."+Guid.NewGuid().ToString("N");
        using(var request=new EventWaitHandle(false,EventResetMode.AutoReset,prefix+".Request"))
        using(var applied=new EventWaitHandle(false,EventResetMode.AutoReset,prefix+".Applied")) {
            var test=Task.Run(()=>{if(request.WaitOne(1500)) applied.Set();});
            return RequestCenter(prefix) && test.Wait(1500);
        }
    }
    async Task Expand() {
        changingView=true; Refresh();
        expanded=!expanded;
        ((StackPanel)w.FindName("Details")).Visibility=expanded?Visibility.Visible:Visibility.Collapsed;
        Btn("Gyro").Content=expanded?"Hide gyro":"Show gyro";
        var area=SystemParameters.WorkArea;
        w.Height=Math.Min(expanded?980:720,area.Height);
        if(w.Top+w.Height>area.Bottom && w.Top>=area.Top && w.Top<area.Bottom) w.Top=area.Bottom-w.Height;
        if(expanded) {Draw();StartReader();} else await StopReader();
        changingView=false; Refresh();
    }
    async Task SwitchRuntime() {
        if(busy) return;
        busy=true; Refresh();
        try {
            if(session.Pending) {
                session.Restore();
                Note("Temporary runtime session ended. Display mode and driver registration are unchanged.");
            } else {
                await session.Enable(SteamManifest());
                Note("SteamVR is active for Windows. Keep Air XR open while playing. Restart the game to detect the Air.");
            }
        } catch(Exception ex) {Note(ex.Message);}
        finally {busy=false; Refresh();}
    }
    AirPanel(bool testMode) {
        using(var stream=typeof(AirPanel).Assembly.GetManifestResourceStream("Air.xaml")) w=(Window)XamlReader.Load(stream);
        Btn("Toggle").Click+=async (s,e)=>await Change();
        Btn("RuntimeSwitch").Click+=async (s,e)=>await SwitchRuntime();
        Btn("Rsi").Click+=(s,e)=>{
            try {
                if(Running("StarCitizen") || Running("RSI Launcher")) {
                    Note("RSI is already open. Exit any running game and launch it again with VR Support enabled.");
                    return;
                }
                Process.Start(RsiStart());
                Note("RSI Launcher → Settings → Games → LIVE or PTU → VR Support. Wait for SteamVR and live Air tracking before starting the game.");
            } catch(Exception ex) {Note(ex.Message);}
        };
        Btn("Gyro").Click+=async (s,e)=>await Expand();
        Btn("Center").Click+=async (s,e)=>await CenterView();
        Btn("PitchDown").Click+=(s,e)=>Pitch(-2);
        Btn("PitchUp").Click+=(s,e)=>Pitch(2);
        Btn("PitchZero").Click+=(s,e)=>Pitch(0);
        Btn("Launch").Click+=async (s,e)=>{
            busy=true; Refresh();
            try {
                await StopReader();
                Process.Start(Path.Combine(bin,"vrstartup.exe"));
                Note("Keep the glasses still for calibration. Exit SteamVR before switching XR off.");
                for(int i=0;i<20 && !Running();i++) await Task.Delay(500);
            } catch(Exception ex) {Note(ex.Message);}
            finally {busy=false; Refresh(); StartReader();}
        };
        w.Closing+=(s,e)=>{
            if(busy) {e.Cancel=true;return;}
            try {session.Restore();}
            catch(Exception ex) {Note(ex.Message); e.Cancel=true;return;}
            closing=true;
            if(cancel!=null) cancel.Cancel();
        };
        poll.Interval=TimeSpan.FromSeconds(1); poll.Tick+=(s,e)=>Refresh();
        plot.Interval=TimeSpan.FromMilliseconds(33); plot.Tick+=(s,e)=>Draw();
        if(!testMode) {
            Refresh();
            Note(session.Pending?"Previous runtime change detected. Click Restore Oculus to recover.":"XR mode temporarily selects SteamVR for all Windows OpenXR apps. Turning XR off or closing this panel restores the previous runtime.");
        }
    }
    [STAThread] static int Main(string[] args) {
        bool first;
        using(var mutex=new Mutex(true,args.Length==1 && args[0]=="--test"?null:@"Local\AirXR.Panel",out first)) {
            if(!first) return 2;
            try {
                var app=new Application();
                var panel=new AirPanel(args.Length==1 && args[0]=="--test");
                if(args.Length==1 && (args[0]=="--test" || args[0]=="--live-test")) {
                    panel.expanded=true;
                    ((StackPanel)panel.w.FindName("Details")).Visibility=Visibility.Visible;
                    panel.Btn("Gyro").Content="Hide gyro";
                    if(args[0]=="--live-test") {
                        panel.StartReader();
                        for(int i=0;i<120;i++) {Thread.Sleep(33);panel.Draw();}
                        panel.cancel.Cancel();
                        panel.reader.Wait(2500);
                        File.WriteAllText("build/live.txt",panel.Text("Driver").Text+" / "+panel.Text("Display").Text+" / "+panel.Text("Source").Text+" / "+panel.Text("Yaw").Text);
                        return panel.configOk && panel.Text("Yaw").Text.EndsWith("°")?0:4;
                    }
                    panel.latest=new double[]{1,2,3,4,5,6,1};
                    panel.Draw();
                    var view=(FrameworkElement)panel.w.Content;
                    view.Measure(new Size(560,940));
                    view.Arrange(new Rect(0,0,560,940));
                    view.UpdateLayout();
                    var image=new RenderTargetBitmap(560,940,96,96,PixelFormats.Pbgra32);
                    image.Render(view);
                    var png=new PngBitmapEncoder();
                    png.Frames.Add(BitmapFrame.Create(image));
                    using(var file=File.Create("build/panel.png")) png.Save(file);
                    return TestCenter() && TestFeed()==1 && panel.Text("Yaw").Text.EndsWith("°")
                        && RuntimeName("steamxr_win64.json")=="SteamVR"
                        && RuntimeName("oculus_openxr_64.json")=="Oculus"
                        && RuntimeName(null)=="Unknown"
                        && panel.RsiStart().EnvironmentVariables["XR_RUNTIME_JSON"]==null
                        && !panel.RsiStart().UseShellExecute?0:3;
                }
                if(args.Length==1 && args[0]=="--activate")
                    panel.w.ContentRendered+=async (s,e)=>{
                        if(panel.registered && panel.stereo && panel.usb && !panel.session.Pending && !panel.session.Steam(panel.SteamManifest()))
                            await panel.SwitchRuntime();
                    };
                panel.poll.Start();panel.plot.Start();
                return app.Run(panel.w);
            } catch(Exception ex) {
                if(args.Length!=0) File.WriteAllText("build/panel-error.txt",ex.ToString());
                else MessageBox.Show(ex.Message,"Air XR");
                return 1;
            }
        }
    }
}
