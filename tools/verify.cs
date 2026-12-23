using System;
using System.Text;
using System.Threading;
using System.Drawing;
using System.Runtime.InteropServices;
using H=System.IntPtr;

public static class UI {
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
    [DllImport("user32")] static extern H GetDlgItem(H h,int id);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern H SendMessageW(H h,int m,H w,string text);
    public static void Edit(H dialog,int id,string value){
        if(SendMessageW(GetDlgItem(dialog,id),12,H.Zero,value)==H.Zero)throw new Exception("Edit failed");
    }
    [DllImport("user32")] public static extern bool PostMessage(H h,int m,int w,int l);
    [DllImport("user32")] static extern H SendMessageTimeoutW(H h,int m,H w,H l,int flags,int ms,out H answer);

    public static void Start(string dir){folder=dir; SetThreadDpiAwarenessContext(new H(-4));}
    public static int Dpi(){return GetDpiForWindow(main);}
    static int Px(int n){return (int)Math.Round(n*Dpi()/96.0);}
    public static H Find(string cls){
        H result=H.Zero;
        EnumWindows(delegate(H h,H p){
            int id;
            GetWindowThreadProcessId(h,out id);
            if(id!=pid || !IsWindowVisible(h))return true;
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
    public static void Resize(int w,int b){
        SetWindowPos(main,H.Zero,15,15,Px(w),Px(b),20);
        Thread.Sleep(150);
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
    public static void Button(H dlg,int id){
        H c=GetDlgItem(dlg,id);
        if(c==H.Zero)throw new Exception("Missing button "+id);
        PostMessage(c,245,0,0);
        Thread.Sleep(150);
    }
    public static void Shot(H h,string name){
        Thread.Sleep(150);
        Rect r;
        GetClientRect(h,out r);
        using(var bmp=new Bitmap(r.r,r.b)){
            using(var g=Graphics.FromImage(bmp)){
                H dc=g.GetHdc();
                try{if(!PrintWindow(h,dc,1))throw new Exception("PrintWindow failed");}
                finally{g.ReleaseHdc(dc);}
            }
            bmp.Save(folder+"\\"+name+".png",System.Drawing.Imaging.ImageFormat.Png);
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
