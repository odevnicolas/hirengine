// Made-up parts of the home screen's own classes, with the names, types and traps modulo.c meets on the console: the same
// names in UI3, colours that the theme changes when a widget goes in, a layer for the game. As /system_ex/.../Sce.PlayStation.PUI.dll.
// SPDX-License-Identifier: GPL-3.0-or-later
using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Text;

namespace Sce.PlayStation.PUI {
  public struct UIColor {
    public float R, G, B, A;
    public UIColor(float r, float g, float b, float a) { R = r; G = g; B = b; A = a; }
  }
  public class WidgetBase {}
  public class Application {
    public static long Frames;
    public static bool Covered;   // by the Control Center
    static readonly UI2.Scene game = new UI2.Scene(), other = new UI2.Scene();
    public UI2.Scene FocusActiveScene { get { return Covered ? other : game; } }
    [MethodImpl(MethodImplOptions.NoInlining)]
    public void Update() { Frames++; if(Frames < 0) throw new Exception("never"); }
  }
}
namespace Sce.PlayStation.PUI.UI3 {
  public class Panel {}
  public class Label {}
  public struct UIFont {}
}
namespace Sce.PlayStation.PUI.UI2 {
  public enum FontStyle { Regular }
  public enum FontWeight { Light = 300, Normal = 400, Bold = 700 }
  public enum HorizontalAlignment { Left, Center, Right }
  public enum VerticalAlignment { Top, Bottom, Center }
  public enum TextTrimming { None, Character, Word, EllipsisCharacter }
  public struct UIFont {
    public int Size; public FontStyle Style; public FontWeight Weight;
    public UIFont(int size, FontStyle style, FontWeight weight) { Size = size; Style = style; Weight = weight; }
  }
  public class Widget : WidgetBase {
    public static int Writes;
    public readonly List<Widget> Children = new List<Widget>();
    public Widget Parent;
    float x, y, w, h;
    public string Name { get; set; }
    public float X { get { return x; } set { x = value; Writes++; } }
    public float Y { get { return y; } set { y = value; Writes++; } }
    public float Width { get { return w; } set { w = value; Writes++; } }
    public float Height { get { return h; } set { h = value; Writes++; } }
    public bool FollowSkinBackgroundColor { get; set; }
    public virtual void Themed() {}
    public void AppendChild(Widget child) {
      if(child.Parent != null) throw new InvalidOperationException("has a parent");
      child.Parent = this;
      Children.Add(child);
      child.Themed();
    }
    public void RemoveFromParent() { Parent.Children.Remove(this); Parent = null; }
  }
  public class Panel : Widget {
    public new void AppendChild(Widget child) { throw new InvalidOperationException("not this one"); }
    public UIColor BackgroundColor { get { return back; } set { back = value; Writes++; } }
    UIColor back;
    public override void Themed() { back = new UIColor(.2f, .2f, .2f, 1); FollowSkinBackgroundColor = true; }
  }
  public class Label : Widget {
    string text = "";
    public string Text { get { return text; } set { if(value == null) throw new ArgumentNullException(); text = value; Writes++; } }
    public UIFont Font { get; set; }
    public HorizontalAlignment HorizontalAlignment { get; set; }
    public VerticalAlignment VerticalAlignment { get; set; }
    public TextTrimming TextTrimming { get; set; }
    public bool FitWidthToText { get; set; }
    public bool FitHeightToText { get; set; }
    public int MaxLineCount { get; set; }
    public bool EnableThemedColor { get; set; }
    public bool EnableThemedShadowColor { get; set; }
    public UIColor TextColor { get; set; }
    public override void Themed() { TextColor = new UIColor(0, 0, 0, 1); EnableThemedColor = EnableThemedShadowColor = true; }
  }
  public class ImageBox : Widget {
    public string Path = "";
    public int ImageScaleType { get; set; }
    public UIColor FilterColor { get; set; }
    public void LoadAsync(string path) { Path = path; Writes++; }
    public void LoadAsync(string path, object a, object b, bool c) { throw new InvalidOperationException("not this one"); }
  }
  public class Scene { public Widget RootWidget { get; set; } }
}
namespace Test {
  using Sce.PlayStation.PUI;
  using Sce.PlayStation.PUI.UI2;
  public static class Screen {
    static string Number(float f) { return ((int)(f * 1000 + (f < 0 ? -.5f : .5f))).ToString(); }   // (in thousandths: this Mono has no support for writing fractions)
    static string Colour(UIColor c) { return Number(c.R) + "\t" + Number(c.G) + "\t" + Number(c.B) + "\t" + Number(c.A); }
    static void Tell(Widget w, float x, float y, StringBuilder o) {
      x += w.X; y += w.Y;
      string place = Number(x) + "\t" + Number(y) + "\t" + Number(w.Width) + "\t" + Number(w.Height) + "\t";
      Panel p = w as Panel; Label l = w as Label; ImageBox i = w as ImageBox;
      if(p != null) o.Append("P\t" + place + Colour(p.BackgroundColor) + "\t" + p.FollowSkinBackgroundColor + "\n");
      if(l != null) o.Append("L\t" + place + Colour(l.TextColor) + "\t" + (l.EnableThemedColor || l.EnableThemedShadowColor || l.Font.Weight != FontWeight.Normal) + "\t" + l.Font.Size + "\t" + (int)l.HorizontalAlignment + "\t" + l.Text + "\n");
      if(i != null) o.Append("I\t" + place + Colour(i.FilterColor) + "\t" + i.ImageScaleType + "\t" + i.Path + "\n");
      foreach(Widget c in w.Children) Tell(c, x, y, o);
    }
    // For inicio.c: everything there is on the game's layer, one widget a line.
    public static string Dump(Scene s) {
      StringBuilder o = new StringBuilder("N\t" + Widget.Writes + "\t" + Application.Frames + "\n");
      foreach(Widget c in s.RootWidget.Children) Tell(c, 0, 0, o);
      return o.ToString();
    }
  }
}
