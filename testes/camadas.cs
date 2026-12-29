// The made-up Sce.Vsh.ShellUI.AppSystem.dll: which layer has the screen (see tela.cs). SPDX-License-Identifier: GPL-3.0-or-later
using Sce.PlayStation.PUI.UI2;
namespace Sce.Vsh.ShellUI.AppSystem {
  public class LayerManager {
    public enum FocusLayer { None, TopMenu = 3, ShellApp, Game = 7, SystemOverlay }
    static FocusLayer s_curFocusLayer = FocusLayer.TopMenu;
    static readonly Scene game = new Scene { RootWidget = new Panel { Width = 1920, Height = 1080 } };
    public static Scene FindContainerSceneByPath(string path) { return path == "Game" ? game : null; }
    public static void Focus(int layer) { s_curFocusLayer = (FocusLayer)(layer % 100); Sce.PlayStation.PUI.Application.Covered = layer >= 100; System.GC.Collect(); }
    public static string Dump() { try { return Test.Screen.Dump(game); } catch(System.Exception e) { return "\n" + e + "\n"; } }
  }
}
