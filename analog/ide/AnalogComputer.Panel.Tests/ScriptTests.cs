using System.Net.Sockets;
using System.Text;
using System.Text.Json.Nodes;
using AnalogComputer.Engine;
using AnalogComputer.Panel;
using Xunit;

namespace AnalogComputer.Panel.Tests;

/// <summary>FANAHCOM (design 5): the requests a Python script sends, on the windowless SIM.</summary>
public class ScriptTests
{
    private static string PatchFile()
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
        doc.Scope.Channels[0] = "I1";
        var file = Path.Combine(Path.GetTempPath(), $"fanahcom-script-test-{Guid.NewGuid():N}.acpatch");
        PanelFile.Save(doc, file);
        return file;
    }

    private static JsonObject Ask(ScriptService s, string op, params (string Key, JsonNode? Value)[] args)
    {
        var r = new JsonObject { ["op"] = op };
        foreach (var (k, v) in args)
            r[k] = v;
        return s.Handle(r);
    }

    [Fact]
    public void AScriptLoadsSetsAndRunsThePatch()
    {
        var file = PatchFile();
        try
        {
            using var host = new HeadlessHost(null);
            var s = new ScriptService(host);
            var info = Ask(s, "load", ("path", file));
            Assert.Equal("SIM", (string?)info["machine"]);
            Assert.Equal(["D0", "I1", "P1", "R1"], info["elements"]!.AsArray().Select(e => (string)e!["name"]!));
            Assert.True((bool)info["elements"]![2]!["digital"]!);
            Assert.Equal(1.0, (double)Ask(s, "set", ("name", "P1"), ("value", 1.7))["value"]!);
            Assert.Equal(-1.0, (double)Ask(s, "set", ("name", "D0"), ("value", -4))["value"]!);
            Ask(s, "set", ("name", "D0"), ("value", 0.25));
            Ask(s, "set", ("name", "P1"), ("value", 0.6));
            var r = Ask(s, "run", ("kind", "single"), ("ic_time", 0.001), ("op_time", 0.002));
            Assert.Equal("hold", (string?)r["mode"]);
            Assert.Equal(-0.17, (double)r["values"]!["I1"]!, 6);
            var c = Ask(s, "capture");
            Assert.True((int)c["count"]! > 1000);
            Assert.Equal(-0.17, (double)c["channels"]!["I1"]!.AsArray()[^1]!, 3);
        }
        finally
        {
            File.Delete(file);
        }
    }

    [Fact]
    public void WrongRequestsAreRefusedWithTheirReason()
    {
        var file = PatchFile();
        try
        {
            using var host = new HeadlessHost(null);
            var s = new ScriptService(host);
            Ask(s, "load", ("path", file));
            Assert.Contains("X9 is not on the panel", Assert.Throws<ScriptException>(() => Ask(s, "set", ("name", "X9"), ("value", 0.1))).Message);
            Assert.Contains("no setting a script can change", Assert.Throws<ScriptException>(() => Ask(s, "set", ("name", "I1"), ("value", 0.1))).Message);
            Assert.Contains("no mode", Assert.Throws<ScriptException>(() => Ask(s, "mode", ("mode", "fast"))).Message);
            Assert.Contains("unknown request", Assert.Throws<ScriptException>(() => Ask(s, "frobnicate")).Message);
            Assert.Contains("no patch file", Assert.Throws<ScriptException>(() => Ask(s, "load", ("path", file + ".gone"))).Message);
        }
        finally
        {
            File.Delete(file);
        }
    }

    [Fact]
    public void TheServerAnswersOnlyAfterAHelloWithItsToken()
    {
        using var host = new HeadlessHost(null);
        using var server = new ScriptServer(host);
        string Talk(params string[] lines)
        {
            using var c = new TcpClient("127.0.0.1", server.Port);
            using var st = c.GetStream();
            using var w = new StreamWriter(st, new UTF8Encoding(false)) { AutoFlush = true, NewLine = "\n" };
            using var rd = new StreamReader(st, Encoding.UTF8);
            var answers = new StringBuilder();
            foreach (var l in lines)
            {
                w.WriteLine(l);
                answers.Append(rd.ReadLine()).Append('\n');
            }
            return answers.ToString();
        }
        Assert.Contains("token first", Talk("""{"id":1,"op":"info"}"""));
        Assert.Contains("token first", Talk("""{"id":1,"op":"hello","token":"wrong"}"""));
        string ok = Talk($$"""{"id":1,"op":"hello","token":"{{server.Token}}"}""", """{"id":2,"op":"info"}""");
        Assert.Contains("\"ok\":true", ok);
        Assert.Contains("\"machine\":\"SIM\"", ok);
    }
}
