using System.Globalization;
using System.Windows;

namespace AnalogComputer.Ide;

public partial class App : Application
{
    protected override void OnStartup(StartupEventArgs e)
    {
        base.OnStartup(e);
        // the hosted Forth window keeps its files in FANAHCOM's data folder, beside the IDE
        ZynqForth.AppFolder.Path = AnalogComputer.Panel.DataFolder.Path;
        // --render <example index | .acpatch file> <png> [seconds] [peaks] [op] [eq|scaling] [rack] [dvm=NAME]: a picture after a run, then exit
        if (e.Args.Length >= 3 && e.Args[0] == "--render")
        {
            var w = new MainWindow { ShowInTaskbar = false, ShowActivated = false, WindowStartupLocation = WindowStartupLocation.Manual, Left = -30000, Top = 0 };
            w.Show();
            double seconds = e.Args.Length >= 4 ? double.Parse(e.Args[3], CultureInfo.InvariantCulture) : 2;
            bool peaks = e.Args.Skip(4).Contains("peaks");
            bool op = e.Args.Skip(4).Contains("op");
            bool rack = e.Args.Skip(4).Contains("rack");
            string? probe = e.Args.Skip(4).FirstOrDefault(x => x.StartsWith("dvm=", StringComparison.Ordinal))?[4..];
            double? zoom = e.Args.Skip(4).FirstOrDefault(x => x.StartsWith("zoom=", StringComparison.Ordinal)) is { } zs
                ? double.Parse(zs[5..], CultureInfo.InvariantCulture) : null;
            w.Dispatcher.InvokeAsync(() =>
            {
                string? tab = e.Args.Skip(4).FirstOrDefault(x => x is "eq" or "scaling");
                w.RenderExample(e.Args[1], e.Args[2], seconds, peaks, op, tab, rack, probe, zoom);
                Shutdown();
            }, System.Windows.Threading.DispatcherPriority.Loaded);
            return;
        }
        // --forthboard <board> <png> [values]: the Forth window's picture of a board (arty-z7-20, pynq-z2, teensy-4.1,
        // pico-2-w), with sample values of the analog machine or without, then exit
        if (e.Args.Length >= 3 && e.Args[0] == "--forthboard")
        {
            var sample = new Dictionary<string, string>
            {
                ["mode"] = "OP", ["A.name"] = "I1", ["A"] = "+0.412", ["B.name"] = "S12", ["B"] = "−0.250",
                ["C1"] = "in use", ["A0"] = "+0.031", ["A1"] = "−1.000", ["LED0"] = "+0.700",
            };
            ZynqForth.Hosting.RenderBoard(e.Args[1], e.Args.Length >= 4 ? sample : null, e.Args[2]);
            Shutdown();
            return;
        }
        // --icon <file.ico> [preview.png]: draw the program's icon (all sizes), then exit
        if (e.Args.Length >= 2 && e.Args[0] == "--icon")
        {
            IconMaker.Write(e.Args[1]);
            if (e.Args.Length >= 3)
                System.IO.File.WriteAllBytes(e.Args[2], IconMaker.Preview());
            Shutdown();
            return;
        }
        // --selftest <result file>: the editing logic without clicking, then exit
        if (e.Args.Length >= 2 && e.Args[0] == "--selftest")
        {
            var w = new MainWindow { ShowInTaskbar = false, ShowActivated = false, WindowStartupLocation = WindowStartupLocation.Manual, Left = -30000, Top = 0 };
            w.Show();
            w.Dispatcher.InvokeAsync(() =>
            {
                var fails = w.SelfTest();
                System.IO.File.WriteAllText(e.Args[1], fails.Count == 0 ? "PASS\n" : "FAIL\n" + string.Join("\n", fails) + "\n");
                w.DiscardChanges();     // the test's patch: no question on closing
                w.Close();
                Shutdown(fails.Count == 0 ? 0 : 1);
            }, System.Windows.Threading.DispatcherPriority.Loaded);
            return;
        }
        // --pythontest <script.py> <result file>: the Python window runs the script through this IDE's server, then exit
        if (e.Args.Length >= 3 && e.Args[0] == "--pythontest")
        {
            var w = new MainWindow { ShowInTaskbar = false, ShowActivated = false, WindowStartupLocation = WindowStartupLocation.Manual, Left = -30000, Top = 0 };
            w.Show();
            w.Dispatcher.InvokeAsync(async () =>
            {
                var (code, output) = await w.RunPythonTest(e.Args[1]);
                System.IO.File.WriteAllText(e.Args[2], $"exit {code}\n{output}");
                w.DiscardChanges();
                w.Close();
                Shutdown(code);
            }, System.Windows.Threading.DispatcherPriority.Loaded);
            return;
        }
        // --serve [--board PORT] [--info FILE]: the machines without a window for one Python script session (design 5)
        if (e.Args.Length >= 1 && e.Args[0] == "--serve")
        {
            ShutdownMode = ShutdownMode.OnExplicitShutdown;
            var args = e.Args;
            new Thread(() =>
            {
                int code = AnalogComputer.Panel.HeadlessHost.Serve(args);
                Dispatcher.Invoke(() => Shutdown(code));
            }) { IsBackground = true, Name = "SERVE" }.Start();
            return;
        }
        var main = new MainWindow();
        main.Show();
        main.StartScripts();
    }
}
