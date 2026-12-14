using System.Diagnostics;
using System.IO;
using System.Text;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using Microsoft.Win32;

namespace AnalogComputer.Ide;

/// <summary>
/// FANAHCOM (design 5, D6): Python scripts for the machine the IDE shows. A script runs in the
/// external CPython (python.exe on the PATH, or the one chosen here) with the package fanahcom, which
/// reaches this IDE through the local connection named in its environment.
/// </summary>
public sealed class PythonWindow : Window
{
    private const string Example =
        "# A FANAHCOM script: the package fanahcom drives the machine the IDE shows (SIM or board).\n" +
        "from fanahcom import Board\n" +
        "\n" +
        "b = Board.connect()                 # this IDE\n" +
        "print(b.machine, b.names)\n" +
        "# b.load(\"patch.acpatch\")          # a patch file, shown and run by the IDE\n" +
        "# b.d[\"D0\"] = 0.25                 # a digital input\n" +
        "# b.pot[\"P1\"] = 0.4                # a potentiometer\n" +
        "# r = b.single(ic=0.01, op=1.0)     # a single run; returns when it holds\n" +
        "# print(b.value[\"I1\"], b.overload)\n" +
        "# x = r.capture[\"I1\"]              # a scope channel as a numpy array\n";

    private static string PreferencesFile => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FANAHCOM", "python-preferences.txt");

    private readonly int port;
    private readonly string token;
    private readonly TextBox editor = new();
    private readonly TextBox output = new();
    private readonly TextBox interpreter = new();
    private readonly TextBlock status = new();
    private readonly Button run = new() { Content = "▶ Run (F5)" };
    private readonly Button stop = new() { Content = "■ Stop", IsEnabled = false };
    private string? file;
    private bool dirty;
    private Process? process;

    public PythonWindow(int port, string token)
    {
        this.port = port;
        this.token = token;
        Width = 900;
        Height = 700;
        FontFamily = new FontFamily("Segoe UI");
        var mono = new FontFamily("Consolas");

        foreach (var box in new[] { editor, output })
        {
            box.FontFamily = mono;
            box.FontSize = 13;
            box.AcceptsReturn = true;
            box.TextWrapping = TextWrapping.NoWrap;
            box.HorizontalScrollBarVisibility = ScrollBarVisibility.Auto;
            box.VerticalScrollBarVisibility = ScrollBarVisibility.Auto;
        }
        editor.AcceptsTab = true;
        editor.Text = Example;
        editor.TextChanged += (_, _) => { dirty = true; UpdateTitle(); };
        output.IsReadOnly = true;
        output.Background = new SolidColorBrush(Color.FromRgb(0x1E, 0x1E, 0x1E));
        output.Foreground = new SolidColorBrush(Color.FromRgb(0xDC, 0xDC, 0xDC));

        interpreter.Width = 260;
        interpreter.Text = LoadPython();
        interpreter.ToolTip = "The Python interpreter (python.exe); it needs numpy";
        interpreter.LostFocus += (_, _) => SavePython();

        var bar = new ToolBar();
        bar.Items.Add(MakeButton("New", New));
        bar.Items.Add(MakeButton("Open…", Open));
        bar.Items.Add(MakeButton("Save", () => Save(false)));
        bar.Items.Add(MakeButton("Save as…", () => Save(true)));
        bar.Items.Add(new Separator());
        run.Click += (_, _) => Run();
        stop.Click += (_, _) => Stop();
        bar.Items.Add(run);
        bar.Items.Add(stop);
        bar.Items.Add(new Separator());
        bar.Items.Add(new TextBlock { Text = "Python ", VerticalAlignment = VerticalAlignment.Center });
        bar.Items.Add(interpreter);
        bar.Items.Add(MakeButton("…", Browse));
        bar.Items.Add(new Separator());
        bar.Items.Add(status);

        var grid = new Grid();
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(3, GridUnitType.Star) });
        grid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(5) });
        grid.RowDefinitions.Add(new RowDefinition { Height = new GridLength(2, GridUnitType.Star) });
        Grid.SetRow(bar, 0);
        Grid.SetRow(editor, 1);
        var splitter = new GridSplitter { Height = 5, HorizontalAlignment = HorizontalAlignment.Stretch, ResizeDirection = GridResizeDirection.Rows };
        Grid.SetRow(splitter, 2);
        Grid.SetRow(output, 3);
        grid.Children.Add(bar);
        grid.Children.Add(editor);
        grid.Children.Add(splitter);
        grid.Children.Add(output);
        Content = grid;

        InputBindings.Add(new KeyBinding(new Command(Run), Key.F5, ModifierKeys.None));
        InputBindings.Add(new KeyBinding(new Command(Stop), Key.F5, ModifierKeys.Shift));
        InputBindings.Add(new KeyBinding(new Command(() => Save(false)), Key.S, ModifierKeys.Control));
        dirty = false;
        UpdateTitle();
        status.Text = "ready";
    }

    private static Button MakeButton(string text, Action action)
    {
        var b = new Button { Content = text, Padding = new Thickness(6, 1, 6, 1) };
        b.Click += (_, _) => action();
        return b;
    }

    private void UpdateTitle() =>
        Title = $"FANAHCOM Python — {(file is null ? "untitled" : Path.GetFileName(file))}{(dirty ? " *" : "")}";

    // ---- files --------------------------------------------------------------------------------

    private bool ConfirmDiscard()
    {
        if (!dirty)
            return true;
        var r = MessageBox.Show(this, "The script has changes that are not saved. Save them?", "FANAHCOM Python",
            MessageBoxButton.YesNoCancel, MessageBoxImage.Question);
        return r == MessageBoxResult.No || (r == MessageBoxResult.Yes && Save(false));
    }

    private void New()
    {
        if (!ConfirmDiscard())
            return;
        file = null;
        editor.Text = Example;
        dirty = false;
        UpdateTitle();
    }

    private void Open()
    {
        if (!ConfirmDiscard())
            return;
        var dlg = new OpenFileDialog { Filter = "Python script (*.py)|*.py|All files|*.*" };
        if (dlg.ShowDialog(this) != true)
            return;
        file = dlg.FileName;
        editor.Text = File.ReadAllText(file);
        dirty = false;
        UpdateTitle();
    }

    private bool Save(bool saveAs)
    {
        if (file is null || saveAs)
        {
            var dlg = new SaveFileDialog { Filter = "Python script (*.py)|*.py", FileName = file is null ? "script.py" : Path.GetFileName(file) };
            if (dlg.ShowDialog(this) != true)
                return false;
            file = dlg.FileName;
        }
        File.WriteAllText(file, editor.Text, new UTF8Encoding(false));
        dirty = false;
        UpdateTitle();
        return true;
    }

    // ---- the interpreter ----------------------------------------------------------------------

    private static string LoadPython()
    {
        try
        {
            if (File.Exists(PreferencesFile) && File.ReadAllText(PreferencesFile).Trim() is { Length: > 0 } p)
                return p;
        }
        catch (IOException) { }
        return FindPython() ?? "python";
    }

    private void SavePython()
    {
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(PreferencesFile)!);
            File.WriteAllText(PreferencesFile, interpreter.Text.Trim());
        }
        catch (IOException) { }
    }

    /// <summary>python.exe on the PATH (not the Store's stub), else the py launcher.</summary>
    public static string? FindPython()
    {
        foreach (var dir in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator))
        {
            if (dir.Length == 0 || dir.Contains("WindowsApps", StringComparison.OrdinalIgnoreCase))
                continue;
            try
            {
                var p = Path.Combine(dir.Trim('"'), "python.exe");
                if (File.Exists(p))
                    return p;
            }
            catch (ArgumentException) { }
        }
        var py = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "py.exe");
        return File.Exists(py) ? py : null;
    }

    private void Browse()
    {
        var dlg = new OpenFileDialog { Filter = "Python (python.exe)|python.exe;py.exe|All programs|*.exe" };
        if (dlg.ShowDialog(this) != true)
            return;
        interpreter.Text = dlg.FileName;
        SavePython();
    }

    // ---- running ------------------------------------------------------------------------------

    /// <summary>The package as installed beside the IDE (python\fanahcom).</summary>
    public static string PackageFolder => Path.Combine(AppContext.BaseDirectory, "python");

    /// <summary>The environment a script gets: this IDE's connection and the package.</summary>
    public static void Prepare(ProcessStartInfo psi, int port, string token)
    {
        psi.Environment["FANAHCOM_SERVER"] = $"127.0.0.1:{port}";
        psi.Environment["FANAHCOM_TOKEN"] = token;
        psi.Environment["PYTHONUNBUFFERED"] = "1";
        psi.Environment["PYTHONIOENCODING"] = "utf-8";
        string? old = psi.Environment.TryGetValue("PYTHONPATH", out var v) ? v : null;
        psi.Environment["PYTHONPATH"] = string.IsNullOrEmpty(old) ? PackageFolder : PackageFolder + Path.PathSeparator + old;
    }

    /// <summary>A script's own process ended: its exit code and everything it printed (the IDE's Python test).</summary>
    public event Action<int, string>? Finished;

    /// <summary>Opens a script file, as Open… does.</summary>
    public void OpenScript(string path)
    {
        file = Path.GetFullPath(path);
        editor.Text = File.ReadAllText(file);
        dirty = false;
        UpdateTitle();
    }

    /// <summary>Runs the script, as Run does.</summary>
    public void RunScript() => Run();

    private void Run()
    {
        if (process is not null)
            return;
        string script;
        if (file is not null)
        {
            Save(false);
            script = file;
        }
        else
        {
            // an untitled script runs from a file of its own in the user's folder
            script = Path.Combine(Path.GetDirectoryName(PreferencesFile)!, "untitled.py");
            Directory.CreateDirectory(Path.GetDirectoryName(script)!);
            File.WriteAllText(script, editor.Text, new UTF8Encoding(false));
        }
        SavePython();
        var psi = new ProcessStartInfo(interpreter.Text.Trim())
        {
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true,
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8,
            WorkingDirectory = file is not null ? Path.GetDirectoryName(file)! : Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
        };
        psi.ArgumentList.Add("-u");
        psi.ArgumentList.Add(script);
        Prepare(psi, port, token);
        output.Clear();
        Append($"▶ {Path.GetFileName(script)}\n");
        var watch = Stopwatch.StartNew();
        try
        {
            var p = new Process { StartInfo = psi, EnableRaisingEvents = true };
            p.OutputDataReceived += (_, e) => { if (e.Data is not null) Dispatcher.BeginInvoke(() => Append(e.Data + "\n")); };
            p.ErrorDataReceived += (_, e) => { if (e.Data is not null) Dispatcher.BeginInvoke(() => Append(e.Data + "\n")); };
            p.Exited += (_, _) => Dispatcher.BeginInvoke(() =>
            {
                int code = p.ExitCode;
                p.WaitForExit();     // the last lines of output first
                Append($"■ ended with {code} after {watch.Elapsed.TotalSeconds:0.0} s\n");
                status.Text = code == 0 ? "done" : $"exit code {code}";
                Finished?.Invoke(code, output.Text);
                process = null;
                p.Dispose();
                run.IsEnabled = true;
                stop.IsEnabled = false;
            });
            p.Start();
            p.BeginOutputReadLine();
            p.BeginErrorReadLine();
            process = p;
            run.IsEnabled = false;
            stop.IsEnabled = true;
            status.Text = "running";
        }
        catch (Exception ex) when (ex is System.ComponentModel.Win32Exception or InvalidOperationException)
        {
            Append($"Python does not start ({psi.FileName}): {ex.Message}\nChoose python.exe with the … button.\n");
            status.Text = "no Python";
        }
    }

    private void Stop()
    {
        try { process?.Kill(entireProcessTree: true); }
        catch (InvalidOperationException) { }
    }

    private void Append(string text)
    {
        output.AppendText(text);
        output.ScrollToEnd();
    }

    protected override void OnClosing(System.ComponentModel.CancelEventArgs e)
    {
        if (!ConfirmDiscard())
            e.Cancel = true;
        base.OnClosing(e);
    }

    protected override void OnClosed(EventArgs e)
    {
        Stop();
        base.OnClosed(e);
    }

    private sealed class Command(Action action) : ICommand
    {
        public event EventHandler? CanExecuteChanged { add { } remove { } }
        public bool CanExecute(object? parameter) => true;
        public void Execute(object? parameter) => action();
    }
}
