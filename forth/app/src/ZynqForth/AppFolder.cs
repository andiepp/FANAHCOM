using System.IO;

namespace ZynqForth;

/// <summary>
/// Where the app keeps its preferences, the Help window's place and its copy of the manual: the
/// user's local application data on its own; a host (the FANAHCOM IDE) sets its own folder before it
/// opens the window.
/// </summary>
public static class AppFolder
{
    public static string Path { get; set; } = System.IO.Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "ZYNQ-DualCore-FORTH32");
}
