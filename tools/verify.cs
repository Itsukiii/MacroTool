using System;
using System.Text;
using System.Threading;
using System.Drawing;
using System.Runtime.InteropServices;
using H=System.IntPtr;

public static class UI {
    [DllImport("user32",SetLastError=true)] static extern bool RegisterHotKey(H h,int id,int mods,int key);
    [DllImport("user32")] static extern bool UnregisterHotKey(H h,int id);
    public static bool Reserved(int key){
        if(RegisterHotKey(H.Zero,73,7,key)){
            if(!UnregisterHotKey(H.Zero,73))throw new Exception("Could not release probe");
            return false;
        }
        if(Marshal.GetLastWin32Error()!=1409)throw new Exception("Hotkey probe failed");
        return true;
    }
    public static int pid;
    public static H main;
    static string folder;
    delegate bool Visit(H h,H p);
    [StructLayout(LayoutKind.Sequential)] struct Rect { public int l,t,r,b; }
    [DllImport("user32")] static extern H GetForegroundWindow();
    [DllImport("user32")] static extern bool EnumWindows(Visit v,H p);
    [DllImport("user32")] static extern int GetWindowThreadProcessId(H h,out int id);
    [DllImport("user32")] static extern bool IsWindowVisible(H h);
    [DllImport("user32")] public static extern bool IsIconic(H h);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetClassName(H h,StringBuilder s,int n);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetWindowText(H h,StringBuilder s,int n);
    [DllImport("user32")] static extern bool GetWindowRect(H h,out Rect r);
    [DllImport("user32")] static extern bool GetClientRect(H h,out Rect r);
    [DllImport("user32")] static extern int GetWindowLongW(H h,int i);
    [DllImport("user32")] static extern H SetThreadDpiAwarenessContext(H mode);
    [DllImport("user32")] static extern int GetDpiForWindow(H h);
    [DllImport("user32")] static extern bool PrintWindow(H h,H dc,int flags);
    [DllImport("user32")] static extern bool SetWindowPos(H h,H z,int x,int y,int w,int b,int options);
    public static H folderEdit;
    public static bool SetFolder(H picker,string path){
        folderEdit=FindWindowEx(picker,H.Zero,"Edit",null);
        return folderEdit!=H.Zero && SendMessageW(folderEdit,12,H.Zero,path)!=H.Zero;
    }
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern H FindWindowEx(H parent,H after,string cls,string name);
    public static bool Visible(H h,int id){return IsWindowVisible(GetDlgItem(h,id));}
    [DllImport("user32")] static extern H GetDlgItem(H h,int id);
    public static void FocusKey(int key) {
        GuiInfo info=new GuiInfo(); int id;
        info.size=Marshal.SizeOf(info);
        if(!GetGUIThreadInfo(GetWindowThreadProcessId(main,out id),ref info) || info.focus==H.Zero)
            throw new Exception("No keyboard focus");
        PostMessage(info.focus,256,key,1);
        PostMessage(info.focus,257,key,1);
        Thread.Sleep(100);
    }
    [StructLayout(LayoutKind.Sequential)] struct GuiInfo {
        public int size,flags;
        public H active,focus,capture,menu,move,caret;
        public Rect r;
    }
    [DllImport("user32")] static extern bool GetGUIThreadInfo(int tid,ref GuiInfo info);
    public static int FocusID(H dlg){
        GuiInfo info=new GuiInfo(); int id;
        info.size=Marshal.SizeOf(info);
        if(!GetGUIThreadInfo(GetWindowThreadProcessId(dlg,out id),ref info) || info.focus==H.Zero)return -1;
        return GetWindowLongW(info.focus,-12);
    }
    [DllImport("user32")] static extern H GetThreadDesktop(uint tid);
    [DllImport("kernel32")] static extern uint GetCurrentThreadId();
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern bool GetUserObjectInformation(H h,int n,StringBuilder data,int bytes,out int actual);
    [DllImport("user32")] static extern uint GetGuiResources(H process,int kind);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern H CreateWindowEx(int exStyle,string cls,string name,uint style,int x,int y,int w,int b,H owner,H menu,H inst,H param);
    [DllImport("user32")] static extern bool DestroyWindow(H h);
    [DllImport("dwmapi")] static extern int DwmIsCompositionEnabled(out int on);
    [DllImport("dwmapi")] static extern int DwmGetWindowAttribute(H h,int attr,out int value,int bytes);
    [StructLayout(LayoutKind.Sequential)] struct Anim { public int size,on; }
    [DllImport("user32")] static extern bool SystemParametersInfo(int action,int bytes,ref Anim anim,int flags);
    [DllImport("user32")] static extern H MonitorFromWindow(H h,uint flags);
    [StructLayout(LayoutKind.Sequential)] struct MonitorInfo { public int size; public Rect bounds,work; public int flags; }
    [DllImport("user32")] static extern bool GetMonitorInfoW(H monitor,ref MonitorInfo m);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern H SendMessageW(H h,int m,H w,string text);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern H SendMessageW(H h,int m,H w,StringBuilder text);
    public static void Edit(H dialog,int id,string value){
        if(SendMessageW(GetDlgItem(dialog,id),12,H.Zero,value)==H.Zero)throw new Exception("Edit failed");
    }
    public static string Read(H dialog,int id){
        var text=new StringBuilder(256);
        SendMessageW(GetDlgItem(dialog,id),13,new H(text.Capacity),text);
        return text.ToString();
    }
    [DllImport("user32")] public static extern bool PostMessage(H h,int m,int w,int l);
    [DllImport("user32")] static extern H SendMessageTimeoutW(H h,int m,H w,H l,int flags,int ms,out H answer);

    public static void Start(string dir){folder=dir; SetThreadDpiAwarenessContext(new H(-4));}
    public static int Dpi(){return GetDpiForWindow(main);}
    public static string Desktop(){
        var s=new StringBuilder(256); int actual;
        GetUserObjectInformation(GetThreadDesktop(GetCurrentThreadId()),2,s,s.Capacity*2,out actual);
        return s.ToString();
    }
    public static string Resources(H process){
        return String.Format("GDI={0} USER={1}",GetGuiResources(process,0),GetGuiResources(process,1));
    }
    static string WindowStyle(H h){
        int disabled;
        int hr=DwmGetWindowAttribute(h,3,out disabled,4);
        return String.Format("style=0x{0:X8} exstyle=0x{1:X8} transitionsDisabled={2} (hr={3:X8})",
            GetWindowLongW(h,-16),GetWindowLongW(h,-20),hr==0 ? disabled.ToString() : "NA",hr);
    }
    public static bool InsideWorkArea(H h){
        MonitorInfo m=new MonitorInfo();
        m.size=Marshal.SizeOf(m);
        Rect r;
        return GetMonitorInfoW(MonitorFromWindow(h,2),ref m)&&GetWindowRect(h,out r)&&r.l>=m.work.l&&r.t>=m.work.t&&r.r<=m.work.r&&r.b<=m.work.b;
    }
    public static string AnimationCheck(){
        var info=new Anim{size=8};
        int dwm;
        if(!SystemParametersInfo(0x48,8,ref info,0)||DwmIsCompositionEnabled(out dwm)!=0)
            throw new Exception("Cannot query minimize settings");
        // A regular WS_OVERLAPPEDWINDOW for comparison, only on the test desktop.
        H basic=CreateWindowEx(0,"STATIC","Window probe",0x10cf0000,30,30,360,200,H.Zero,H.Zero,H.Zero,H.Zero);
        if(basic==H.Zero)throw new Exception("No reference window");
        try {
            string result=String.Format("Desktop={0} minAnimate={1} dwm={2}\nBasic {3}\nApp {4}",Desktop(),info.on,dwm,WindowStyle(basic),WindowStyle(main));
            foreach(H h in new[]{basic,main}){
                foreach(int cmd in new[]{0xf020,0xf120}){
                    H answer;
                    if(SendMessageTimeoutW(h,274,new H(cmd),H.Zero,2,3000,out answer)==H.Zero || IsIconic(h)!=(cmd==0xf020) || !IsWindowVisible(h))
                        throw new Exception("SC_MINIMIZE/RESTORE failed");
                }
            }
            return result+"\nSC_MINIMIZE and SC_RESTORE passed";
        }finally{DestroyWindow(basic);}
    }
    static int Px(int n){return (int)Math.Round(n*Dpi()/96.0);}
    public static H Find(string cls){
        return Find(cls,false);
    }
    static H Find(string cls,bool skipTransparent){
        H result=H.Zero;
        EnumWindows(delegate(H h,H p){
            int id;
            GetWindowThreadProcessId(h,out id);
            if(id!=pid || !IsWindowVisible(h))return true;
            if(skipTransparent && (GetWindowLongW(h,-20)&0x20)!=0)return true;
            var name=new StringBuilder(128);
            GetClassName(h,name,128);
            if(name.ToString()!=cls)return true;
            result=h;
            return false;
        },H.Zero);
        return result;
    }
    public static H Wait(string cls,int ms){
        var timer=System.Diagnostics.Stopwatch.StartNew();
        do {
            H h=Find(cls);
            if(h!=H.Zero)return h;
            Thread.Sleep(2);
        }while(timer.ElapsedMilliseconds<ms);
        return H.Zero;
    }
    public static string Title(H h){
        var name=new StringBuilder(128);
        GetWindowText(h,name,128);
        return name.ToString();
    }
    public static int Sync(H h,int msg,int param){
        H answer;
        if(SendMessageTimeoutW(h,msg,H.Zero,new H(param),2,3000,out answer)==H.Zero)
            throw new Exception("Window unresponsive");
        return (int)answer;
    }
    public static void MoveOnly(int x,int y){
        if(!SetWindowPos(main,H.Zero,x,y,0,0,21))throw new Exception("Move failed");
        Thread.Sleep(140);
    }
    public static void ResizeHere(int w,int h){
        if(!SetWindowPos(main,H.Zero,0,0,Px(w),Px(h),22))throw new Exception("Resize failed");
    }
    public static string WindowIcons(H h){
        var sizes=new int[2];
        for(int i=0;i<2;i++){
            H icon;
            if(SendMessageTimeoutW(h,127,new H(i),H.Zero,2,3000,out icon)==H.Zero||icon==H.Zero)
                return "class defaults";
            using(var borrowed=Icon.FromHandle(icon))sizes[i]=borrowed.Width;
        }
        return sizes[0]+"/"+sizes[1];
    }
    public static string Geometry(){
        Rect a,b; GetWindowRect(main,out a); GetClientRect(main,out b);
        return String.Format("{0} {1},{2} {3}x{4} {5}x{6}",Dpi(),a.l,a.t,a.r-a.l,a.b-a.t,b.r,b.b)+" icons="+WindowIcons(main);
    }
    public static void Resize(int w,int b){
        SetWindowPos(main,H.Zero,15,15,Px(w),Px(b),20);
        Thread.Sleep(150);
    }
    public static double ToggleTime(){
        Rect r;GetClientRect(main,out r);
        int p=Pack(r.r-Px(300),Px(193));
        H result;
        var clock=System.Diagnostics.Stopwatch.StartNew();
        if(SendMessageTimeoutW(main,513,new H(1),new H(p),2,3000,out result)==H.Zero)
            throw new Exception("Toggle timeout");
        Sync(main,514,p);
        return clock.Elapsed.TotalMilliseconds;
    }
    public static void Click(int x,int y){Click(x,y,false);}
    static void Click(int x,int y,bool monitor){
        Rect r;
        GetClientRect(main,out r);
        int p=Pack(Px(x)+(x<0?r.r:0),Px(y)+(y<0?r.b:0));
        PostMessage(main,513,1,p);
        PostMessage(main,514,0,p);
        if(!monitor){ Thread.Sleep(120); return; }
        H focus=GetForegroundWindow();
        var watch=System.Diagnostics.Stopwatch.StartNew();
        while(watch.ElapsedMilliseconds<120){
            if(!IsWindowVisible(main)||GetForegroundWindow()!=focus)
                throw new Exception("Pin visibility or foreground changed");
            Thread.Sleep(2);
        }
    }
    static int Pack(int x,int y){return (x&65535)|(y<<16);}
    [DllImport("user32")] static extern H GetDC(H h);
    [DllImport("user32")] static extern int ReleaseDC(H h,H dc);
    [DllImport("gdi32")] static extern uint GetPixel(H dc,int x,int y);
    static void SampleRows(string stage){
        Thread.Sleep(250);
        H dc=GetDC(main);
        try{
            var pixels=new StringBuilder();
            for(int i=0;i<20;i++)pixels.AppendFormat(" {0:X6}",GetPixel(dc,Px(578),Px(235+i*34)));
            Console.WriteLine(stage+pixels);
        }finally{ReleaseDC(main,dc);}
    }
    public static void Sweep(){
        for(int j=0;j<40;j++){
            Sync(main,512,Pack(Px(808),Px(235+(j<20?j:39-j)*34)));
            Thread.Sleep(6);
        }
        SampleRows("stop");
        Sync(main,512,Pack(Px(1147),Px(235)));
        Sync(main,512,Pack(Px(800),Px(100)));
        SampleRows("outside");
        Sync(main,512,Pack(Px(808),Px(235)));
        PostMessage(main,522,-120<<16,Pack(Px(810),Px(300)));
        SampleRows("scroll");
        Sync(main,675,0);
        SampleRows("leave");
        Shot(main,"hover-exit");
    }
    public static void TestPicking(H dlg) {
        foreach(int key in new[]{27,2,1}){
            Button(dlg,25);
            H layer=Find("MacroTool.Aim",true);
            if(layer==H.Zero)throw new Exception("Missing input overlay");
            Rect r;
            GetWindowRect(layer,out r);
            int p=Pack(453-r.l,367-r.t);
            PostMessage(layer,512,0,Pack(820-r.l,708-r.t));
            if(key==27)PostMessage(layer,256,key,0);
            else {
                PostMessage(layer,key==1?513:516,key,p);
                PostMessage(layer,key==1?514:517,0,p);
            }
            Thread.Sleep(180);
            if(Find("MacroTool.Aim")!=H.Zero||Read(dlg,23)!=(key==1?"453":"-40")||Read(dlg,24)!=(key==1?"367":"88"))
                throw new Exception("Pick result mismatch for "+key);
        }
    }
    public static void Button(H dlg,int id){
        H c=GetDlgItem(dlg,id);
        if(c==H.Zero)throw new Exception("Missing button "+id);
        PostMessage(c,245,0,0);
        Thread.Sleep(150);
    }
    // A disabled segment still needs its own centered label. Hit tests alone
    // cannot detect two labels painted into the first slot.
    static void CheckTriggerLabels(Bitmap bmp,bool narrow){
        foreach(int center in narrow ? new[]{613,796} : new[]{797,1037}){
            int y=narrow ? 212 : 351;
            int pixels=0;
            for(int row=Px(y-12);row<Px(y+12);row++)
                for(int col=Px(center-20);col<Px(center+20);col++)
                    if(bmp.GetPixel(col,row).G>85)++pixels;
            if(pixels<15)throw new Exception("Missing trigger label near "+center+", "+y);
        }
    }
    public static void Shot(H h,string name){
        Thread.Sleep(230);
        Rect r;
        GetClientRect(h,out r);
        using(var bmp=new Bitmap(r.r,r.b)){
            using(var g=Graphics.FromImage(bmp)){
                H dc=g.GetHdc();
                try{if(!PrintWindow(h,dc,1))throw new Exception("PrintWindow failed");}
                finally{g.ReleaseHdc(dc);}
            }
            if(name=="click-default"||name=="click-low"||name=="click-unbound-small"||name=="click-custom")
                CheckTriggerLabels(bmp,name=="click-unbound-small");
            bmp.Save(folder+"\\"+name+".png",System.Drawing.Imaging.ImageFormat.Png);
        }
    }
    public static void DialogShot(H dialog,string name){
        Rect owner,popup; GetWindowRect(main,out owner);GetWindowRect(dialog,out popup);
        using(var image=new Bitmap(owner.r-owner.l,owner.b-owner.t)){
            using(var g=Graphics.FromImage(image)){
                H dc=g.GetHdc();
                try{if(!PrintWindow(main,dc,0))throw new Exception("owner");}
                finally{g.ReleaseHdc(dc);}
                using(var part=new Bitmap(popup.r-popup.l,popup.b-popup.t)){
                    using(var p=Graphics.FromImage(part)){
                        dc=p.GetHdc();
                        try{if(!PrintWindow(dialog,dc,0))throw new Exception("dialog");}
                        finally{p.ReleaseHdc(dc);}
                    }
                    g.DrawImageUnscaled(part,popup.l-owner.l,popup.t-owner.t);
                }
            }
            image.Save(System.IO.Path.Combine(folder,name+".png"),System.Drawing.Imaging.ImageFormat.Png);
        }
    }
    public static void Compare(string name){
        // Preserve both captures at their original pixel dimensions, with no resizing.
        using(var a=new Bitmap(System.IO.Path.Combine(folder,"before",name+".png")))
        using(var b=new Bitmap(System.IO.Path.Combine(folder,name+".png"))){
            using(var pair=new Bitmap(a.Width+b.Width+16,Math.Max(a.Height,b.Height))){
                using(var g=Graphics.FromImage(pair)){
                    g.Clear(Color.FromArgb(18,18,18));
                    g.DrawImageUnscaled(a,0,0);
                    g.DrawImageUnscaled(b,a.Width+16,0);
                }
                pair.Save(System.IO.Path.Combine(folder,"compare-"+name+".png"),System.Drawing.Imaging.ImageFormat.Png);
            }
        }
    }
    public static void PinTest(){
        Rect a,b;
        GetWindowRect(main,out a);
        int[] hits={13,12,14,10,1,11,16,15,17};
        int i=0;
        foreach(int y in new[]{a.t+1,(a.b+a.t)/2,a.b-1})
            foreach(int x in new[]{a.l+1,(a.r+a.l)/2,a.r-1})
                if(Sync(main,132,Pack(x,y))!=hits[i++])throw new Exception("Hit test "+i);
        if(Sync(main,132,Pack(a.l+Px(100),a.t+Px(20)))!=2)throw new Exception("Caption");
        for(i=0;i<20;i++){
            Click(-108,20,true);
            GetWindowRect(main,out b);
            if(!b.Equals(a)||Find("MacroTool.Main")!=main||(GetWindowLongW(main,-20)&8)!=(i%2==0?8:0))
                throw new Exception("Pin test "+i);
            if(i==0)Shot(main,"pinned");
        }
    }
}
