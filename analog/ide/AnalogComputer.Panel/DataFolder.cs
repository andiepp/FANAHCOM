using System.IO;

namespace AnalogComputer.Panel;

/// <summary>
/// FANAHCOM keeps its own files (window settings, the script server's connection file) beside its
/// program, so that nothing lands on the system drive: the IDE's folder, or, where that folder
/// cannot be written (an installation under Program Files), the user's local application data.
/// </summary>
public static class DataFolder
{
    private static readonly Lazy<string> folder = new(Find);

    public static string Path => folder.Value;

    /// <summary>The folder's file of that name.</summary>
    public static string File(string name) => System.IO.Path.Combine(Path, name);

    private static string Find()
    {
        string beside = AppContext.BaseDirectory;
        try
        {
            string probe = System.IO.Path.Combine(beside, $".fanahcom-write-{Environment.ProcessId}");
            System.IO.File.WriteAllText(probe, "");
            System.IO.File.Delete(probe);
            return beside;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            string local = System.IO.Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FANAHCOM");
            Directory.CreateDirectory(local);
            return local;
        }
    }
}
