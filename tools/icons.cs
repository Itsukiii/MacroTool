using System;
using System.IO;
using System.Globalization;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Xml;
using System.Text.RegularExpressions;

// Small build-only renderer for the SVG elements in this asset.
public static class BrandIcons {
    static double Number(XmlElement el,string key){
        return el.HasAttribute(key)?double.Parse(el.GetAttribute(key),CultureInfo.InvariantCulture):0;
    }
    static void RectShape(DrawingContext dc,XmlElement el,Brush fill,Pen line){
        var r=new Rect(Number(el,"x"),Number(el,"y"),Number(el,"width"),Number(el,"height"));
        double rx=Number(el,"rx");
        dc.DrawRoundedRectangle(fill,line,r,rx,rx);
    }
    static byte[] Render(XmlElement svg,int n){
        const int scale=12;
        int size=n*scale;
        var visual=new DrawingVisual();
        var art=(XmlElement)svg.GetElementsByTagName("g")[0];
        var shift=Regex.Match(art.GetAttribute("transform"),@"^translate\(([\d.]+) ([\d.]+)\) scale\(([\d.]+)\)$");
        if(!shift.Success||svg.GetAttribute("viewBox")!="0 0 512 512"||
           art.GetAttribute("stroke-linecap")!="round"||art.GetAttribute("stroke-linejoin")!="round")
            throw new InvalidDataException("Unexpected SVG style");
        var converter=new BrushConverter();
        var pen=new Pen((Brush)converter.ConvertFromInvariantString(art.GetAttribute("stroke")),Number(art,"stroke-width"));
        pen.StartLineCap=pen.EndLineCap=PenLineCap.Round;
        pen.LineJoin=PenLineJoin.Round;
        using(var dc=visual.RenderOpen()){
            dc.PushTransform(new ScaleTransform(size/512.0,size/512.0));
            var bg=(XmlElement)svg.GetElementsByTagName("rect")[0];
            RectShape(dc,bg,(Brush)converter.ConvertFromInvariantString(bg.GetAttribute("fill")),null);
            var culture=CultureInfo.InvariantCulture;
            dc.PushTransform(new TranslateTransform(double.Parse(shift.Groups[1].Value,culture),double.Parse(shift.Groups[2].Value,culture)));
            double factor=double.Parse(shift.Groups[3].Value,culture);
            dc.PushTransform(new ScaleTransform(factor,factor));
            foreach(XmlElement group in art.ChildNodes)foreach(XmlElement el in group.ChildNodes){
                if(el.LocalName=="path")dc.DrawGeometry(null,pen,Geometry.Parse(el.GetAttribute("d")));
                else if(el.LocalName=="rect")RectShape(dc,el,null,pen);
                else throw new InvalidDataException(el.Name);
            }
            dc.Pop();dc.Pop();dc.Pop();
        }
        var fmt=PixelFormats.Pbgra32;
        var target=new RenderTargetBitmap(size,size,96,96,fmt);
        target.Render(visual);
        var source=new byte[size*size*4];
        target.CopyPixels(source,4*size,0);
        // Box filter in premultiplied alpha. Each size starts from vector paths.
        var result=new byte[n*n*4];
        int count=scale*scale;
        for(int y=0;y<n;y++)for(int x=0;x<n;x++)for(int c=0;c<4;c++){
            int sum=0;
            for(int j=0;j<scale;j++)for(int i=0;i<scale;i++)
                sum+=source[4*((y*scale+j)*size+x*scale+i)+c];
            result[4*(y*n+x)+c]=(byte)((sum+count/2)/count);
        }
        var img=BitmapSource.Create(n,n,96,96,fmt,null,result,4*n);
        var png=new PngBitmapEncoder();
        png.Frames.Add(BitmapFrame.Create(img));
        using(var ms=new MemoryStream()){png.Save(ms);return ms.ToArray();}
    }
    public static void Store(string svg,string dir){
        var doc=new XmlDocument();doc.XmlResolver=null;doc.Load(svg);
        Directory.CreateDirectory(dir);
        foreach(int n in new[]{50,44,150}){
            string name=n==50?"StoreLogo":"Square"+n+"x"+n+"Logo";
            File.WriteAllBytes(Path.Combine(dir,name+".png"),Render(doc.DocumentElement,n));
        }
    }
    public static void Generate(string svg,string ico){
        var doc=new XmlDocument();
        doc.XmlResolver=null;doc.Load(svg);
        int[] sizes={16,20,24,25,28,31,32,38,40,44,48,50,56,64,96,128,256};
        byte[][] frames=Array.ConvertAll(sizes,n=>Render(doc.DocumentElement,n));
        using(var w=new BinaryWriter(File.Create(ico))){
            w.Write((ushort)0);w.Write((ushort)1);w.Write((ushort)sizes.Length);
            int offset=6+16*sizes.Length;
            for(int i=0;i<sizes.Length;i++){
                byte side=(byte)(sizes[i]%256);
                w.Write(new byte[]{side,side,0,0,1,0,32,0});
                w.Write(frames[i].Length);w.Write(offset);
                offset+=frames[i].Length;
            }
            foreach(var frame in frames)w.Write(frame);
        }
    }
}
