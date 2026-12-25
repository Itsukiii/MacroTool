param([string]$Exe='dist/0.10.0-final/MacroTool/MacroTool.exe')
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class IconResource {
    [DllImport("kernel32",CharSet=CharSet.Unicode)]public static extern IntPtr LoadLibraryEx(string p,IntPtr file,int flags);
    [DllImport("kernel32")]public static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32",CharSet=CharSet.Unicode)]static extern IntPtr FindResource(IntPtr m,IntPtr name,IntPtr type);
    [DllImport("kernel32")]static extern IntPtr LoadResource(IntPtr m,IntPtr res);
    [DllImport("kernel32")]static extern IntPtr LockResource(IntPtr data);
    [DllImport("kernel32")]static extern int SizeofResource(IntPtr m,IntPtr res);
    public static byte[] Read(IntPtr module,int id,int type){
        var r=FindResource(module,new IntPtr(id),new IntPtr(type));
        if(r==IntPtr.Zero)throw new Exception("Missing icon "+id);
        var result=new byte[SizeofResource(module,r)];
        Marshal.Copy(LockResource(LoadResource(module,r)),result,0,result.Length);
        return result;
    }
}
"@
$module=[IconResource]::LoadLibraryEx((Resolve-Path $Exe).Path,[IntPtr]::Zero,2)
$ico=[IO.File]::ReadAllBytes("$PWD/assets/MacroTool.ico")
$sheet=[Drawing.Bitmap]::new(1080,520)
$draw=[Drawing.Graphics]::FromImage($sheet)
$draw.Clear([Drawing.Color]::FromArgb(30,31,33))
$label=[Drawing.Font]::new('Segoe UI',10)
$heading=[Drawing.Font]::new('Segoe UI',17,[Drawing.FontStyle]::Bold)
$ink=[Drawing.Brushes]::White
$draw.DrawString('MacroTool   /   0.10.0',$heading,$ink,32,24)
$draw.DrawString('EXE    +    RT_ICON    /    32-bit RGBA    /    1:1 pixels',$label,[Drawing.Brushes]::LightGray,34,72)
$seen=@()
try{
    $group=[IconResource]::Read($module,101,14)
    $count=[BitConverter]::ToUInt16($group,4)
    if($count -ne [BitConverter]::ToUInt16($ico,4)){throw 'Frame count mismatch'}
    $x=36
    foreach($i in 0..($count-1)){
        $k=6+14*$i
        $id=[BitConverter]::ToUInt16($group,$k+12)
        $png=[IconResource]::Read($module,$id,3)
        $off=[BitConverter]::ToUInt32($ico,6+16*$i+12)
        if($png.Length -ne [BitConverter]::ToUInt32($ico,6+16*$i+8) -or
           [Convert]::ToBase64String($png) -cne [Convert]::ToBase64String($ico,$off,$png.Length)){throw "EXE differs at $id"}
        $stream=[IO.MemoryStream]::new($png)
        $bmp=[Drawing.Bitmap]::new($stream)
        $n=$bmp.Width
        if($n -ne $bmp.Height -or $n%256 -ne $group[$k] -or $png[25] -ne 6){throw "Dimensions or format $id"}
        $seen+=$n
        $corner=0
        foreach($cx in 0,($n-1)){foreach($cy in 0,($n-1)){
            $corner=[math]::Max($corner,[int]$bmp.GetPixel($cx,$cy).A)
        }}
        if($corner -gt 12 -or $bmp.GetPixel($n/2,0).A -lt 245){throw "Alpha $id corner=$corner"}
        "RT_ICON $id size=$n bytes=$($png.Length) cornerAlphaMax=$corner exact=True"
        if($n -le 56){
            $draw.DrawImageUnscaled($bmp,($x+(56-$n)/2),(157-$n/2))
            $draw.DrawString("$n",$label,$ink,($x+17),204)
            $x+=80
            if($n -eq 56){$x=34}
        }else{
            $draw.DrawImageUnscaled($bmp,$x,(370-$n/2))
            $draw.DrawString("$n px",$label,$ink,($x+$n/2-20),470)
            $x+=$n+125
        }
        $bmp.Dispose();$stream.Dispose()
    }
    foreach($n in 16,20,24,32,40,48,64,96,128,256){if($n -notin $seen){throw "Missing $n"}}
    $dst=(New-Item -Type Directory -Force build/screenshots).FullName
    $sheet.Save("$dst/icons.png",[Drawing.Imaging.ImageFormat]::Png)
}finally{
    $draw.Dispose();$sheet.Dispose();$label.Dispose();$heading.Dispose()
    $null=[IconResource]::FreeLibrary($module)
}
