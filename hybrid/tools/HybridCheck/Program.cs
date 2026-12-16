// FANAHCOM stage 4 on the board (design 3.6): the IDE's own board code (Board, HybridStream, NameTable)
// loads a patch with a digital input and a digital potentiometer, and Forth drives it on the same port.
//   dotnet run --project hybrid/tools/HybridCheck -- <serial port>
using System.Globalization;
using System.Text;
using AnalogComputer.Engine;
using AnalogComputer.Panel;

if (args.Length < 1) { Console.WriteLine("usage: HybridCheck <serial port> | --patch <file.acpatch>"); return 2; }
if (args[0] == "--forth" && args.Length >= 4)
{
    // a Forth program on the board (examples/*.fs): the patch loaded as the IDE loads it, then the
    // program typed into core 0 line by line, its output printed
    using var fb = Board.Open(args[1]);
    var fport = fb.ForthPort ?? throw new InvalidOperationException("no Forth port: not a FANAHCOM board");
    var fout = new StringBuilder();
    // Forth's output as it comes (a program that hangs shows where)
    fport.ForthReceived += x => { lock (fout) { string t = Encoding.Latin1.GetString(x.Span); fout.Append(t); Console.Write(t.Replace("\r", "")); } };
    // core 0 afresh (a program cut off earlier may still loop), with the Forth app's own request
    using (var forthLink = new ZynqForth.Protocol.ForthLink(new PortTransport(fport)))
    {
        forthLink.Open();
        new ZynqForth.Board.BoardClient(forthLink).RestartAsync(skipAutostart: true).Wait(TimeSpan.FromSeconds(10));
    }
    var fdoc = PanelFile.Load(args[2]);
    fdoc.Profile = fb.Profile;                 // compiled for the board it runs on, as the IDE does
    fb.Apply(fdoc);
    fb.IC();
    Thread.Sleep(1500);
    int errors = 0;
    bool inDefinition = false;
    foreach (var raw in File.ReadAllLines(args[3]))
    {
        string code = raw.Contains('\\') ? raw[..raw.IndexOf('\\')] : raw;
        if (code.TrimStart().StartsWith(':'))
            inDefinition = true;
        bool waitOk = !inDefinition || code.Contains(';');
        if (code.Contains(';'))
            inDefinition = false;
        int from;
        lock (fout) from = fout.Length;
        fport.WriteForth(Encoding.ASCII.GetBytes(raw + "\r"));
        // a line ends with Forth's " ok" (or nothing more for half a second inside a definition)
        var end = DateTime.UtcNow.AddSeconds(90);
        int seen = -1;
        var quiet = DateTime.UtcNow;
        while (DateTime.UtcNow < end)
        {
            string got;
            lock (fout) got = fout.ToString(from, fout.Length - from);
            if (got.Contains(" ok", StringComparison.Ordinal) || got.Contains(" ?", StringComparison.Ordinal))
                break;
            if (got.Length != seen) { seen = got.Length; quiet = DateTime.UtcNow; }
            else if (!waitOk && got.Length > 0 && (DateTime.UtcNow - quiet).TotalMilliseconds > 1500)
                break;      // inside a definition: the echo, and no " ok" until its end
            Thread.Sleep(10);
        }
        string answer;
        lock (fout) answer = fout.ToString(from, fout.Length - from);
        if (answer.Contains(" ?", StringComparison.Ordinal))
            errors++;
    }
    Thread.Sleep(300);
    if (fb.Latest is { } snap)
        Console.WriteLine("peaks: " + string.Join(", ", snap.Table.SlotNames.Where(n => !n.StartsWith('#') && snap.Has(n))
            .Select(n => $"{n} {snap.PeakOf(n):0.0000}")));
    Console.WriteLine(errors == 0 ? "\nFORTH: no errors" : $"\nFORTH: {errors} line(s) with errors");
    return errors == 0 ? 0 : 1;
}
if (args[0] == "--examples")
{
    // FANAHCOM's example patches (the IDE's library) as files beside their Forth and Python programs
    foreach (var (file, build) in new (string, Func<PanelDocument>)[]
             { ("sweep", ExampleLibrary.HybridSweep), ("shooting", ExampleLibrary.HybridShooting), ("plant", ExampleLibrary.HybridPlant),
               ("line-filter", ExampleLibrary.LineFilter) })
    {
        var d = build();
        RackPlan.Complete(d);
        File.WriteAllText(Path.Combine(args[1], file + PanelFile.Extension), PanelFile.Serialize(d));
        Console.WriteLine($"wrote {file}{PanelFile.Extension}: {d.Title}");
    }
    return 0;
}
if (args[0] == "--patch")
{
    // the same patch as a file, for the Python package's tests (python/tests)
    var file = Doc(0.3);
    file.Title = "D0 and P1 into I1";
    file.Scope.Channels[0] = "I1";
    file.Scope.Channels[1] = "D0";
    file.Run.IcSeconds = 0.001;
    file.Run.OpSeconds = 0.002;
    File.WriteAllText(args[1], PanelFile.Serialize(file));
    Console.WriteLine($"wrote {args[1]}");
    return 0;
}
using var board = Board.Open(args[0]);
var info = board.Info!;
Console.WriteLine($"hello: wrapper {info.WrapperVersion >> 16}.{info.WrapperVersion & 0xFFFF}, firmware {info.FirmwareText}, hybrid {info.IsHybrid}");
var port = board.ForthPort ?? throw new InvalidOperationException("no Forth port: not a FANAHCOM board");
var text = new StringBuilder();
port.ForthReceived += b => { lock (text) text.Append(Encoding.Latin1.GetString(b.Span)); };
int fails = 0;

string Forth(string line, string until = " ok", int ms = 5000)
{
    int from;
    lock (text) from = text.Length;
    port.WriteForth(Encoding.ASCII.GetBytes(line + "\r"));
    var end = DateTime.UtcNow.AddMilliseconds(ms);
    while (DateTime.UtcNow < end)
    {
        lock (text)
        {
            string got = text.ToString(from, text.Length - from);
            if (got.Contains(until, StringComparison.Ordinal) || got.Contains(" ?", StringComparison.Ordinal)
                || got.Contains("no patch", StringComparison.Ordinal) || got.Contains("not that kind", StringComparison.Ordinal)
                || got.Contains("not a digital", StringComparison.Ordinal) || got.Contains("has no value", StringComparison.Ordinal))
            {
                Thread.Sleep(50);
                got = text.ToString(from, text.Length - from);
                Console.WriteLine($"  {line,-44} -> {got.Replace("\r", "").Replace("\n", " ").Trim()}");
                return got;
            }
        }
        Thread.Sleep(10);
    }
    Console.WriteLine($"  {line,-44} -> TIMEOUT");
    fails++;
    return "";
}

void Check(bool ok, string what)
{
    Console.WriteLine($"{(ok ? "ok  " : "FAIL")} {what}");
    if (!ok) fails++;
}

double Number(string got)
{
    foreach (var w in got.Split([' ', '\r', '\n'], StringSplitOptions.RemoveEmptyEntries).Reverse())
        if (w != "ok" && double.TryParse(w, NumberStyles.Float, CultureInfo.InvariantCulture, out double v))
            return v;
    return double.NaN;
}

PanelDocument OnBoard(PanelDocument d)
{
    d.Profile = board.Profile;                 // the board's machine and frames (the Teensy 4.1 has its own)
    return d;
}

PanelDocument Doc(double p1)
{
    var doc = new PanelDocument();
    doc.Add(ElementType.Reference, 0, 0);
    doc.Add(ElementType.Potentiometer, 0, 0);
    doc.Add(ElementType.Integrator, 0, 0).TimeScale = 100;
    doc.Add(ElementType.Digital, 0, 0).Setting = 0.1;
    doc.Connect("R1", "P1", "in");
    doc.Connect("P1", "I1", "in1");
    doc.Connect("D0", "I1", "in2");
    doc["P1"].Digital = true;
    doc["P1"].Setting = p1;
    return doc;
}

Forth("");
Check(Forth("1 2 + .").Contains("3 ", StringComparison.Ordinal), "Forth answers on the IDE's port");
Check(Forth("165 emit").Contains('¥'), "Forth's 0xA5 arrives as one byte through the splitter");
board.Apply(OnBoard(Doc(0.3)));
Thread.Sleep(1500);                                     // the board thread loads the patch and the names
Console.WriteLine($"board: lost {board.Lost}, error {board.Error ?? "none"}, fault {board.Fault ?? "none"}");
Forth("names hex u. decimal");
Forth("names @ hex u. names 4 + @ u. decimal");
if (args.Contains("--forth-names"))
{
    // the firmware cannot reach a running core's RAM yet: the same table, written by Forth itself
    var doc0 = OnBoard(Doc(0.3));
    var table = PanelCompiler.Build(doc0).Table!;
    var names = NameTable.Build(doc0, table, board.Profile, 0, 1);
    var line = new List<string>();
    for (int at = 0; at < names.Length; at += 4)
    {
        line.Add($"${BitConverter.ToUInt32(names, at):X} names {at} + !");
        if (line.Count == 3 || at + 4 == names.Length) { Forth(string.Join(" ", line)); line.Clear(); }
    }
}
Check(Forth(".names").Contains("D0 I1 P1 R1", StringComparison.Ordinal), "the IDE's name table is in the core");
Check(Math.Abs(Number(Forth("D0 @value f.")) - 0.1) < 1e-6, "D0 has the panel's value after the load");
Check(Math.Abs(Number(Forth("0.25e D0 d! D0 @value f.")) - 0.25) < 1e-6, "d! sets D0");
Forth("0.6e P1 pot!");
Forth(": w begin done? until ;");
Forth("0.001e 0.002e single w");
double expect = -100 * (0.6 + 0.25) * 0.002;
double i1 = Number(Forth("I1 @state f."));
Check(Math.Abs(i1 - expect) < 2e-3, $"a single run with pot! and d!: I1 = {i1} (expected {expect:0.####})");
Check(Forth("overload? .").Contains("0 ", StringComparison.Ordinal), "no overload");
// a turn of the digital pot on the panel stays off the board; so does the IDE's D0
board.Apply(OnBoard(Doc(0.4)));
Thread.Sleep(800);
Forth("0.001e 0.002e single w");
i1 = Number(Forth("I1 @state f."));
Check(Math.Abs(i1 - expect) < 2e-3, $"the panel's turn leaves Forth's P1 alone: I1 = {i1}");
Check(Forth("P9 @value").Contains("P9 ?", StringComparison.Ordinal), "an unknown name stops with its name");
Check(Forth("I1 d!").Contains("not that kind", StringComparison.Ordinal), "d! on an integrator is refused");
Forth("ic");
Console.WriteLine(fails == 0 ? "PASS" : $"FAIL: {fails}");
return fails == 0 ? 0 : 1;

/// <summary>The Forth app's byte stream over the board's shared port (as the IDE's Forth window has it).</summary>
sealed class PortTransport(HybridStream port) : ZynqForth.Protocol.IByteTransport
{
    public event Action<ReadOnlyMemory<byte>>? Received;
    public event Action<Exception>? Faulted;
    public string Name => "HybridCheck";
    public void Open()
    {
        port.ForthReceived += OnReceived;
        port.Faulted += OnFaulted;
    }
    public void Write(ReadOnlySpan<byte> bytes) => port.WriteForth(bytes);
    private void OnReceived(ReadOnlyMemory<byte> b) => Received?.Invoke(b);
    private void OnFaulted(Exception e) => Faulted?.Invoke(e);
    public void Dispose()
    {
        port.ForthReceived -= OnReceived;
        port.Faulted -= OnFaulted;
    }
}
