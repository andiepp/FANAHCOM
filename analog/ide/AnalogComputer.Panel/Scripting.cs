using System.Diagnostics;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using AnalogComputer.Engine;

namespace AnalogComputer.Panel;

/// <summary>
/// FANAHCOM (design 5, D6): what a Python script reaches through the local connection. The IDE is
/// one host (its panel, the SIM and the board it shows); <see cref="HeadlessHost"/> is the other,
/// the same machines without a window, for a script when no IDE runs.
/// </summary>
public interface IScriptHost
{
    /// <summary>"ide" or "headless".</summary>
    string Kind { get; }

    /// <summary>Runs f on the host's own thread (the IDE's window); the members below only inside it.</summary>
    T Invoke<T>(Func<T> f);

    PanelDocument Document { get; }
    string? DocumentPath { get; }

    /// <summary>The machine the display shows: the board when connected, else the SIM. Its snapshots may be read anywhere.</summary>
    IMachine Machine { get; }

    Board? Board { get; }

    /// <summary>Shows and applies a patch, in IC.</summary>
    void Load(PanelDocument doc, string? path);

    /// <summary>The document's settings, scope or run times changed: the machines and the display follow.</summary>
    void Changed();

    /// <summary>
    /// A setting changed that the board takes from the script itself (FANAHCOM's digital elements):
    /// the SIM and the display follow, the board is not given the whole panel again.
    /// </summary>
    void SettingChanged();

    /// <summary>A command for the machines (the IDE gives every change to the SIM and the board).</summary>
    void Each(Action<IMachine> action);
}

/// <summary>The requests of the local connection, one JSON object each (design 5).</summary>
public sealed class ScriptService(IScriptHost host)
{
    public const int Version = 1;

    public JsonObject Handle(JsonObject request)
    {
        string op = (string?)request["op"] ?? "";
        return op switch
        {
            "info" => Info(),
            "load" => Load(Text(request, "path")),
            "set" => Set(Text(request, "name"), Number(request, "value"), (bool?)request["settle"] ?? true),
            "get" => Get(Text(request, "name")),
            "mode" => SetMode(Text(request, "mode")),
            "run" => Run(Text(request, "kind"), Optional(request, "ic_time"), Optional(request, "op_time"),
                         (bool?)request["wait"] ?? true, Optional(request, "timeout")),
            "wait" => Wait(Number(request, "timeout")),
            "read" => Read(request["names"] as JsonArray),
            "capture" => Capture(),
            "scope" => Scope(request["channels"] as JsonArray, Optional(request, "window")),
            _ => throw new ScriptException($"unknown request '{op}'"),
        };
    }

    // ---- the patch ----------------------------------------------------------------------------

    private JsonObject Info() => host.Invoke(() =>
    {
        var m = host.Machine;
        var doc = host.Document;
        var elements = new JsonArray();
        foreach (var e in doc.Elements.OrderBy(e => e.Name, StringComparer.Ordinal))
            elements.Add(new JsonObject
            {
                ["name"] = e.Name,
                ["kind"] = e.Kind.ToString().ToLowerInvariant(),
                ["digital"] = e.Kind == ElementKind.Digital || (e.Kind == ElementKind.Potentiometer && e.Digital),
                ["setting"] = e.Setting,
            });
        return new JsonObject
        {
            ["server"] = "FANAHCOM",
            ["version"] = Version,
            ["host"] = host.Kind,
            ["machine"] = m.Name,
            ["board"] = host.Board is not null,
            ["hybrid"] = host.Board?.Hybrid ?? false,
            ["title"] = doc.Title,
            ["path"] = host.DocumentPath,
            ["error"] = m.Error,
            ["fault"] = m.Fault,
            ["frame_time"] = m.Table?.Formats.FrameSeconds,
            ["ic_time"] = doc.Run.IcSeconds,
            ["op_time"] = doc.Run.OpSeconds,
            ["channels"] = new JsonArray([.. doc.Scope.Channels.Select(c => (JsonNode?)c)]),
            ["window"] = doc.Scope.Window,
            ["elements"] = elements,
        };
    });

    private JsonObject Load(string path)
    {
        var full = Path.GetFullPath(path);
        if (!File.Exists(full))
            throw new ScriptException($"no patch file {full}");
        var doc = PanelFile.Load(full);
        var before = host.Machine.Latest;
        host.Invoke(() => { host.Load(doc, full); return 0; });
        Settle(before);
        var info = Info();
        if (info["error"] is { } error)
            throw new ScriptException($"the patch does not run: {error}");
        return info;
    }

    /// <summary>A potentiometer, digital input, input or switch, as on the panel (the panel's limits).</summary>
    private JsonObject Set(string name, double value, bool settle)
    {
        var before = host.Machine.Latest;
        var answer = SetNow(name, value);
        if (settle)
            Settle(before);     // a read that follows sees it (a controller's loop does not wait)
        return answer;
    }

    private JsonObject SetNow(string name, double value) => host.Invoke(() =>
    {
        var e = Element(name);
        double v = e.Kind switch
        {
            ElementKind.Potentiometer => Math.Clamp(value, Parameter.LowestSetting(e), 1),
            ElementKind.Digital or ElementKind.Input => Math.Clamp(value, -1, 1),
            ElementKind.Switch => value > 0 ? 1 : 0,
            _ => throw new ScriptException($"{name} is a {e.Kind.ToString().ToLowerInvariant()}: it has no setting a script can change"),
        };
        e.Setting = v;
        // FANAHCOM: the panel leaves digital elements to Forth on the board; a script writes them as Forth
        // does, the one word, which a controller's loop can do every few milliseconds
        if (host.Board is { Hybrid: true } b && (e.Kind == ElementKind.Digital || (e.Kind == ElementKind.Potentiometer && e.Digital)))
        {
            long coefficient = 0;
            if (e.Kind == ElementKind.Potentiometer && PanelCompiler.Build(host.Document).Table is { } t
                && Array.FindIndex(t.Terms, x => x.Potentiometers.Length == 1 && x.Potentiometers[0] == e.Name) is >= 0 and var i)
                coefficient = t.Terms[i].Coefficient;     // with the input's weight, as the compiler makes it
            host.SettingChanged();
            b.SetDigital(e.Name, e.Kind, v, coefficient);
        }
        else
            host.Changed();
        return new JsonObject { ["name"] = e.Name, ["value"] = v };
    });

    private JsonObject Get(string name) => host.Invoke(() =>
    {
        var e = Element(name);
        return new JsonObject { ["name"] = e.Name, ["value"] = e.Setting };
    });

    private PanelElement Element(string name) =>
        host.Document.Find(name) ?? throw new ScriptException($"{name} is not on the panel");

    private JsonObject Scope(JsonArray? channels, double? window)
    {
        var before = host.Machine.Latest;
        var answer = ScopeNow(channels, window);
        Settle(before);
        return answer;
    }

    private JsonObject ScopeNow(JsonArray? channels, double? window) => host.Invoke(() =>
    {
        var doc = host.Document;
        if (channels is not null)
        {
            if (channels.Count > 4)
                throw new ScriptException("the scope has 4 channels");
            for (int ch = 0; ch < 4; ch++)
            {
                string? n = ch < channels.Count ? (string?)channels[ch] : null;
                if (n is not null && doc.Find(n) is null)
                    throw new ScriptException($"{n} is not on the panel");
                doc.Scope.Channels[ch] = n;
            }
        }
        if (window is { } w)
            doc.Scope.Window = Math.Max(0, w);
        host.Changed();
        return new JsonObject { ["channels"] = new JsonArray([.. doc.Scope.Channels.Select(c => (JsonNode?)c)]), ["window"] = doc.Scope.Window };
    });

    // ---- modes and runs -----------------------------------------------------------------------

    private JsonObject SetMode(string mode)
    {
        var before = host.Machine.Latest;
        host.Invoke(() =>
        {
            host.Document.Run.Mode = RunMode.Manual;
            switch (mode)
            {
                case "ic": host.Each(m => m.IC()); break;
                case "op": host.Each(m => m.OP()); break;
                case "hold": host.Each(m => m.Hold()); break;
                default: throw new ScriptException($"no mode '{mode}': ic, op or hold");
            }
            return 0;
        });
        Settle(before);
        return new JsonObject { ["mode"] = mode };
    }

    /// <summary>
    /// Until the display's picture shows a command: two pictures newer than the one before it (the
    /// machines publish about 30 a second, each after the commands queued before it).
    /// </summary>
    private void Settle(Snapshot? before)
    {
        var watch = Stopwatch.StartNew();
        int fresh = 0;
        var last = before;
        while (fresh < 2 && watch.ElapsedMilliseconds < 2000)
        {
            var s = host.Machine.Latest;
            if (s is not null && !ReferenceEquals(s, last))
            {
                fresh++;
                last = s;
            }
            Thread.Sleep(2);
        }
    }

    private JsonObject Run(string kind, double? ic, double? op, bool wait, double? timeout)
    {
        var mode = kind switch
        {
            "single" => RunMode.Single,
            "rep" => RunMode.Repetitive,
            _ => throw new ScriptException($"no run '{kind}': single or rep"),
        };
        var (before, frames) = host.Invoke(() =>
        {
            var run = host.Document.Run;
            if (ic is { } i)
                run.IcSeconds = Math.Clamp(i, 1e-6, 10);
            if (op is { } o)
                run.OpSeconds = Math.Clamp(o, 1e-6, 1e4);
            run.Mode = mode;
            host.Changed();
            var s = host.Machine.Latest;
            double rate = host.Machine.Table?.Formats.FrameRate ?? 1e6;
            long n = (long)Math.Round(run.IcSeconds * rate) + (long)Math.Round(run.OpSeconds * rate);
            var settings = new RunSettings { IcSeconds = run.IcSeconds, OpSeconds = run.OpSeconds, Mode = mode, HaltOnOverload = run.HaltOnOverload };
            host.Each(m => { if (mode == RunMode.Single) m.Single(settings); else m.Repetitive(settings); });
            return ((Sweep?)s?.Finished.FirstOrDefault(), (Start: s?.Frames ?? 0, Count: n, Seconds: run.IcSeconds + run.OpSeconds));
        });
        if (mode == RunMode.Repetitive || !wait)
            return new JsonObject { ["started"] = kind };
        // a single run is over when its frames have passed and the machine holds; its sweep follows
        double limit = timeout ?? 10 + 3 * frames.Seconds;
        var watch = Stopwatch.StartNew();
        Snapshot? last = null;
        while (watch.Elapsed.TotalSeconds < limit)
        {
            last = host.Machine.Latest;
            if (last is not null && last.Frames - frames.Start >= frames.Count && last.Mode == Mode.HOLD)
                break;
            Thread.Sleep(5);
        }
        if (last is null || last.Mode != Mode.HOLD || last.Frames - frames.Start < frames.Count)
            throw new ScriptException($"the single run did not end within {limit:0.#} s ({host.Machine.Fault ?? host.Machine.Error ?? "no fault reported"})");
        var sweepWatch = Stopwatch.StartNew();
        while (sweepWatch.ElapsedMilliseconds < 500 && host.Machine.Latest?.Finished.FirstOrDefault() == before)
            Thread.Sleep(5);
        return Read(null);
    }

    private JsonObject Wait(double timeout)
    {
        // until the machine holds (a run that ends, or a halt on overload)
        var watch = Stopwatch.StartNew();
        while (watch.Elapsed.TotalSeconds < timeout)
        {
            if (host.Machine.Latest is { Mode: Mode.HOLD })
                return Read(null);
            Thread.Sleep(5);
        }
        throw new ScriptException($"the machine does not hold within {timeout:0.#} s");
    }

    // ---- reading ------------------------------------------------------------------------------

    private JsonObject Read(JsonArray? names)
    {
        var s = host.Machine.Latest ?? throw new ScriptException("the machine has no picture yet");
        var wanted = names is null ? s.Table.SlotNames.Where(n => !n.StartsWith('#')) : names.Select(n => (string?)n ?? "");
        var values = new JsonObject();
        var peak = new JsonObject();
        var overload = new JsonObject();
        foreach (var n in wanted)
        {
            if (!s.Table.HasSlot(n))
            {
                if (names is not null)
                    throw new ScriptException($"{n} has no value in this patch");
                continue;
            }
            int slot = s.Table.SlotOf(n);
            values[n] = s.Values[slot];
            peak[n] = s.Peak[slot];
            overload[n] = s.Overload[slot];
        }
        return new JsonObject
        {
            ["mode"] = s.Mode.ToString().ToLowerInvariant(),
            ["run_mode"] = s.RunMode.ToString().ToLowerInvariant(),
            ["run_time"] = s.RunTime,
            ["frames"] = s.Frames,
            ["any_overload"] = s.Overload.Any(o => o),
            ["values"] = values,
            ["peak"] = peak,
            ["overload"] = overload,
        };
    }

    /// <summary>The newest finished sweep of the scope (else the one being drawn): its channels as sample arrays.</summary>
    private JsonObject Capture()
    {
        var s = host.Machine.Latest ?? throw new ScriptException("the machine has no picture yet");
        var sweep = s.Finished.FirstOrDefault() ?? s.Current ?? throw new ScriptException("the scope has no sweep yet");
        var channels = new JsonObject();
        for (int ch = 0; ch < 4; ch++)
            if (sweep.Channels[ch] is { } n)
            {
                var a = new JsonArray();
                for (int i = 0; i < sweep.Count; i++)
                    a.Add(sweep.Samples[ch][i]);
                channels[n] = a;
            }
        return new JsonObject
        {
            ["dt"] = sweep.Dt,
            ["count"] = sweep.Count,
            ["length"] = sweep.Length,
            ["names"] = new JsonArray([.. sweep.Channels.Select(c => (JsonNode?)c)]),
            ["channels"] = channels,
        };
    }

    // ---- arguments ----------------------------------------------------------------------------

    private static string Text(JsonObject r, string key) =>
        (string?)r[key] ?? throw new ScriptException($"'{key}' is missing");

    private static double Number(JsonObject r, string key) =>
        Optional(r, key) ?? throw new ScriptException($"'{key}' is missing");

    private static double? Optional(JsonObject r, string key) =>
        r[key] is JsonValue v && v.GetValueKind() == JsonValueKind.Number
            && double.TryParse(v.ToJsonString(), NumberStyles.Float, CultureInfo.InvariantCulture, out double d) ? d : null;
}

public sealed class ScriptException(string message) : Exception(message);

/// <summary>
/// The local connection (design 5, D6): TCP on 127.0.0.1 only, one JSON object per line. A client
/// first sends {"op":"hello","token":…} with the token the server published; then requests with
/// an "id", each answered by {"id","ok","result"} or {"id","ok":false,"error"}.
/// </summary>
public sealed class ScriptServer : IDisposable
{
    private readonly ScriptService service;
    private readonly TcpListener listener = new(IPAddress.Loopback, 0);
    private readonly List<TcpClient> clients = [];
    private volatile bool running = true;
    private int connected;

    public ScriptServer(IScriptHost host)
    {
        service = new ScriptService(host);
        Token = Convert.ToHexString(RandomNumberGenerator.GetBytes(16)).ToLowerInvariant();
        listener.Start();
        Port = ((IPEndPoint)listener.LocalEndpoint).Port;
        new Thread(Accept) { IsBackground = true, Name = "SCRIPT" }.Start();
    }

    public int Port { get; }
    public string Token { get; }

    /// <summary>Clients connected now.</summary>
    public int Clients => connected;

    /// <summary>Clients that have ever said hello.</summary>
    public int Served { get; private set; }

    /// <summary>A client said hello, or went (the windowless host ends with its last one).</summary>
    public event Action? ClientsChanged;

    /// <summary>Where a script finds the IDE's server: the user's own folder (design 5).</summary>
    public static string InfoFile => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FANAHCOM", "script-server.json");

    public string InfoJson(string kind) => new JsonObject
    {
        ["port"] = Port,
        ["token"] = Token,
        ["pid"] = Environment.ProcessId,
        ["host"] = kind,
        ["exe"] = Environment.ProcessPath,
    }.ToJsonString();

    private void Accept()
    {
        while (running)
        {
            TcpClient c;
            try { c = listener.AcceptTcpClient(); }
            catch (Exception) when (!running) { return; }
            catch (SocketException) { continue; }
            lock (clients)
                clients.Add(c);
            new Thread(() => Serve(c)) { IsBackground = true, Name = "SCRIPT CLIENT" }.Start();
        }
    }

    private void Serve(TcpClient client)
    {
        bool hello = false;
        try
        {
            client.NoDelay = true;
            using var stream = client.GetStream();
            using var reader = new StreamReader(stream, new UTF8Encoding(false));
            using var writer = new StreamWriter(stream, new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };
            while (running && reader.ReadLine() is { } line)
            {
                JsonNode? id = null;
                JsonObject answer;
                try
                {
                    var request = JsonNode.Parse(line) as JsonObject ?? throw new ScriptException("a request is a JSON object");
                    id = request["id"]?.DeepClone();
                    if (!hello)
                    {
                        if ((string?)request["op"] != "hello" || (string?)request["token"] != Token)
                        {
                            writer.WriteLine(new JsonObject { ["id"] = id, ["ok"] = false, ["error"] = "hello with the server's token first" }.ToJsonString());
                            return;
                        }
                        hello = true;
                        Interlocked.Increment(ref connected);
                        Served++;
                        ClientsChanged?.Invoke();
                        answer = new JsonObject { ["server"] = "FANAHCOM", ["version"] = ScriptService.Version };
                    }
                    else
                        answer = service.Handle(request);
                    writer.WriteLine(new JsonObject { ["id"] = id, ["ok"] = true, ["result"] = answer }.ToJsonString());
                }
                catch (Exception ex) when (ex is ScriptException or JsonException or PatchException or IOException or InvalidOperationException
                                                 or FormatException or ArgumentException or NotSupportedException)
                {
                    writer.WriteLine(new JsonObject { ["id"] = id, ["ok"] = false, ["error"] = ex.Message }.ToJsonString());
                }
            }
        }
        catch (Exception ex) when (ex is IOException or ObjectDisposedException or SocketException) { }
        finally
        {
            lock (clients)
                clients.Remove(client);
            client.Dispose();
            if (hello)
            {
                Interlocked.Decrement(ref connected);
                ClientsChanged?.Invoke();
            }
        }
    }

    public void Dispose()
    {
        running = false;
        listener.Stop();
        lock (clients)
            foreach (var c in clients)
                c.Dispose();
    }
}

/// <summary>
/// The machines without a window (design 5): the SIM, or the board on a serial port, for a script
/// when no IDE runs. The IDE's executable starts it with --serve.
/// </summary>
public sealed class HeadlessHost : IScriptHost, IDisposable
{
    private readonly object gate = new();
    private readonly Simulator? sim;
    private PanelDocument doc = new() { Title = "New patch" };

    public HeadlessHost(string? port)
    {
        if (port is null)
            sim = new Simulator();
        else
        {
            Board = Board.Open(port);
            doc.Profile = Board.Profile;
        }
        RackPlan.Complete(doc);
        Machine.Apply(doc);
        Machine.IC();
    }

    public string Kind => "headless";
    public PanelDocument Document => doc;
    public string? DocumentPath { get; private set; }
    public IMachine Machine => Board ?? (IMachine)sim!;
    public Board? Board { get; }

    public T Invoke<T>(Func<T> f)
    {
        lock (gate)
            return f();
    }

    public void Load(PanelDocument d, string? path)
    {
        d.Profile = doc.Profile;
        RackPlan.Complete(d);
        doc = d;
        DocumentPath = path;
        d.Run.Mode = RunMode.Manual;
        Machine.Apply(d);
        Machine.IC();
    }

    public void Changed() => Machine.Apply(doc);

    public void SettingChanged()
    {
        if (Board is null)
            Machine.Apply(doc);
    }

    public void Each(Action<IMachine> action) => action(Machine);

    public void Dispose() => Machine.Dispose();

    /// <summary>
    /// --serve [--board PORT] [--info FILE]: serves one script session, then ends (with the last
    /// client, or after 60 s with none). The port and token go to the info file (default: stdout).
    /// </summary>
    public static int Serve(string[] args)
    {
        string? port = null, info = null;
        for (int i = 0; i < args.Length - 1; i++)
        {
            if (args[i] == "--board") port = args[i + 1];
            if (args[i] == "--info") info = args[i + 1];
        }
        HeadlessHost host;
        try
        {
            host = new HeadlessHost(port);
        }
        catch (Exception ex)
        {
            var failed = new JsonObject { ["error"] = $"the board on {port} does not answer: {ex.Message}" }.ToJsonString();
            if (info is null) Console.WriteLine(failed); else File.WriteAllText(info, failed);
            return 1;
        }
        using (host)
        using (var server = new ScriptServer(host))
        {
            using var gone = new ManualResetEventSlim();
            server.ClientsChanged += () => { if (server.Clients == 0) gone.Set(); };
            string json = server.InfoJson("headless");
            if (info is null)
                Console.WriteLine(json);
            else
            {
                File.WriteAllText(info + ".part", json);
                File.Move(info + ".part", info, overwrite: true);
            }
            // the first client within a minute; then until the last one goes
            var watch = Stopwatch.StartNew();
            while (server.Served == 0 && watch.Elapsed.TotalSeconds < 60)
                Thread.Sleep(50);
            if (server.Served > 0)
                gone.Wait();
        }
        return 0;
    }
}
