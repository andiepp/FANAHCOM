using System.IO;
using System.Windows;
using System.Windows.Controls;
using AnalogComputer.Engine;
using AnalogComputer.Panel;

namespace AnalogComputer.Ide;

// FANAHCOM (design 5, D6): the IDE serves Python scripts on a local connection, and opens the Python window.
public partial class MainWindow
{
    private ScriptServer? scripts;
    private bool scriptDocument;     // the patch shown was loaded by a script, and the user has not changed it since
    private bool scriptChanging;
    private Window? pythonWindow;
    private bool published;

    /// <summary>
    /// The IDE's Python test (--pythontest): this window's server, unpublished, and the Python window
    /// running one script through it; the script's exit code and output.
    /// </summary>
    public Task<(int Code, string Output)> RunPythonTest(string script)
    {
        StartScripts(publish: false);
        var done = new TaskCompletionSource<(int, string)>();
        var w = new PythonWindow(scripts!.Port, scripts.Token)
        {
            ShowInTaskbar = false, ShowActivated = false, WindowStartupLocation = WindowStartupLocation.Manual, Left = -30000, Top = 0,
        };
        w.Finished += (code, text) => done.TrySetResult((code, text));
        w.Show();
        w.OpenScript(script);
        w.RunScript();
        pythonWindow = w;
        return done.Task;
    }

    /// <summary>Starts the local connection and publishes it for scripts (not in the self-test or a picture).</summary>
    public void StartScripts(bool publish = true)
    {
        try
        {
            scripts = new ScriptServer(new IdeHost(this));
            if (!publish)
                return;
            Directory.CreateDirectory(Path.GetDirectoryName(ScriptServer.InfoFile)!);
            File.WriteAllText(ScriptServer.InfoFile, scripts.InfoJson("ide"));
            published = true;
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or System.Net.Sockets.SocketException)
        {
            MessageText.Text = $"no connection for Python scripts: {ex.Message}";
        }
    }

    private void StopScripts()
    {
        if (scripts is null)
            return;
        if (published)
        try
        {
            // the file is this IDE's only while it names this process
            if (File.Exists(ScriptServer.InfoFile) && File.ReadAllText(ScriptServer.InfoFile).Contains($"\"pid\":{Environment.ProcessId},", StringComparison.Ordinal))
                File.Delete(ScriptServer.InfoFile);
        }
        catch (IOException) { }
        scripts.Dispose();
        scripts = null;
    }

    private void AddPythonMenu()
    {
        var python = new MenuItem
        {
            Header = "_Python window (scripts for the SIM and the board)",
            IsEnabled = scripts is not null && doc.Profile == BoardProfile.ArtyZ7,
        };
        python.Click += (_, _) => OpenPython();
        MachineMenu.Items.Add(python);
    }

    private void OpenPython()
    {
        if (pythonWindow is { IsLoaded: true } w)
        {
            if (w.WindowState == WindowState.Minimized)
                w.WindowState = WindowState.Normal;
            w.Activate();
            return;
        }
        if (scripts is null)
            return;
        pythonWindow = new PythonWindow(scripts.Port, scripts.Token) { Owner = null };
        pythonWindow.Show();
    }

    private void ScriptLoad(PanelDocument d, string? file)
    {
        if (dirty && !scriptDocument)
            throw new ScriptException("the IDE's patch has changes that are not saved: save or discard them first");
        Load(d, file, start: false);
        scriptDocument = true;
        MessageText.Text = $"a script opened {(file is null ? d.Title : Path.GetFileName(file))}";
    }

    private void ScriptChanged()
    {
        scriptChanging = true;
        try
        {
            loading = true;
            IcBox.Text = (doc.Run.IcSeconds * 1000).ToString("0.###", System.Globalization.CultureInfo.InvariantCulture);
            OpBox.Text = doc.Run.OpSeconds.ToString("0.###", System.Globalization.CultureInfo.InvariantCulture);
            ShowScopeSettings();
            loading = false;
            OnChanged();
        }
        finally
        {
            loading = false;
            scriptChanging = false;
        }
    }

    /// <summary>A digital element a script wrote on the board itself: the SIM and the panel follow.</summary>
    private void ScriptSettingChanged()
    {
        dirty = true;
        sim.Apply(doc);
        UpdateTitle();
        Panel.InvalidateVisual();
    }

    /// <summary>The IDE as the scripts' host: everything on the window's thread.</summary>
    private sealed class IdeHost(MainWindow w) : IScriptHost
    {
        public string Kind => "ide";
        public T Invoke<T>(Func<T> f) => w.Dispatcher.Invoke(f);
        public PanelDocument Document => w.doc;
        public string? DocumentPath => w.path;
        public IMachine Machine => w.Machine;
        public Board? Board => w.board;
        public void Load(PanelDocument doc, string? path) => w.ScriptLoad(doc, path);
        public void Changed() => w.ScriptChanged();
        public void SettingChanged() => w.ScriptSettingChanged();
        public void Each(Action<IMachine> action) => w.Each(action);
    }
}
