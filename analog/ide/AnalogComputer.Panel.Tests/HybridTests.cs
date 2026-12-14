using AnalogComputer.Engine;
using AnalogComputer.Panel;
using H = AnalogComputer.Engine.HardwareImage;

namespace AnalogComputer.Panel.Tests;

using Engine = AnalogComputer.Engine.Engine;

/// <summary>FANAHCOM (design 3.6): digital inputs D0..D7 and digital potentiometers, set by the Forth cores.</summary>
public class HybridTests
{
    [Fact]
    public void DigitalInputsAreNamedD0ToD7AndOnlyTheArtyHasThem()
    {
        var doc = new PanelDocument();
        for (int n = 0; n < 8; n++)
            Assert.Equal($"D{n}", doc.Add(ElementType.Digital, 0, 0).Name);
        Assert.Throws<PatchException>(() => doc.Add(ElementType.Digital, 0, 0));
        Assert.Equal(0, ElementType.Digital.Count(BoardProfile.Max1000.Capacity));
    }

    [Fact]
    public void ADigitalInputIsAnEngineInputAsAnAnalogOneIs()
    {
        var doc = new PanelDocument();
        var a = doc.Add(ElementType.Input, 0, 0);
        var d = doc.Add(ElementType.Digital, 0, 0);
        var i = doc.Add(ElementType.Integrator, 100, 0);
        doc.Connect(a.Name, i.Name, "in1");
        doc.Connect(d.Name, i.Name, "in2");
        d.Setting = 0.5;
        var (table, error) = PanelCompiler.Build(doc);
        Assert.Null(error);
        Assert.True(table!.HasSlot("D0"));
        // its value drives the integrator: I1 = -(A0 + D0) t
        var e = new Engine(table);
        e.SetInput("D0", 0.5);
        e.SetMode(Mode.IC);
        e.Step();
        e.SetMode(Mode.OP);
        e.Step(100_000);
        Assert.Equal(-0.05, e.Read("I1"), 3);
    }

    [Fact]
    public void DigitalInputsAndPotentiometersSurviveTheFile()
    {
        var doc = new PanelDocument();
        var d = doc.Add(ElementType.Digital, 0, 0);
        d.Setting = -0.25;
        var p = doc.Add(ElementType.Potentiometer, 0, 0);
        p.Digital = true;
        var q = doc.Add(ElementType.Potentiometer, 0, 0);
        var back = PanelFile.Parse(PanelFile.Serialize(doc));
        Assert.Equal(-0.25, back["D0"].Setting);
        Assert.True(back[p.Name].Digital);
        Assert.False(back[q.Name].Digital);
    }

    [Fact]
    public void ADigitalPotentiometerHasItsOwnTermWordAndSoHasThePotFeedingIt()
    {
        // R1 -> P1 -> P2 (digital) -> I1, and R1 -> P3 -> I1: P2 alone in its word, P1 not folded into it
        var doc = new PanelDocument();
        doc.Add(ElementType.Reference, 0, 0);
        var p1 = doc.Add(ElementType.Potentiometer, 0, 0);
        var p2 = doc.Add(ElementType.Potentiometer, 0, 0);
        var p3 = doc.Add(ElementType.Potentiometer, 0, 0);
        doc.Add(ElementType.Integrator, 0, 0);
        doc.Connect("R1", "P1", "in");
        doc.Connect("P1", "P2", "in");
        doc.Connect("P2", "I1", "in1");
        doc.Connect("R1", "P3", "in");
        doc.Connect("P3", "I1", "in2");
        p1.Setting = 0.5;
        p2.Setting = 0.3;
        p3.Setting = 0.7;
        p2.Digital = true;
        var (table, error) = PanelCompiler.Build(doc);
        Assert.Null(error);
        Assert.True(table!.HasSlot("P1"));
        Assert.True(table.HasSlot("P2"));
        Assert.False(table.HasSlot("P3"));                       // an ordinary one is still folded
        var own = table.Terms.Where(t => t.Potentiometers.Contains("P2")).ToArray();
        Assert.Single(own);
        Assert.Equal(["P2"], own[0].Potentiometers);
        Assert.Equal((long)Math.Round(0.3 * (1 << 20), MidpointRounding.AwayFromZero), own[0].Coefficient);
        // its term word: only the coefficient bits change with the setting
        var turned = table.Terms.Select(t => t.Potentiometers.Contains("P2") ? table.Formats.ToCoefficient(0.9) : t.Coefficient).ToArray();
        var changed = H.Coefficients(table, turned, 0);
        Assert.Single(changed);
        Assert.True(changed[0].Address >= H.Word0 && changed[0].Address < H.Info);
        var before = H.Load(table, 0).Single(w => w.Address == changed[0].Address);
        Assert.Equal(before.Data & ~0x1FF_FFFFUL, changed[0].Data & ~0x1FF_FFFFUL);
        Assert.Equal((ulong)table.Formats.ToCoefficient(0.9), changed[0].Data & 0x1FF_FFFFUL);
    }

    [Fact]
    public void DigitalInputsSitInRackModules()
    {
        var doc = new PanelDocument();
        for (int n = 0; n < 5; n++)
            doc.Add(ElementType.Digital, 0, 0);
        var rack = RackPlan.ForPatch(doc);
        var held = rack.Modules.Where(m => m.Kind.Kind == ElementKind.Digital).SelectMany(m => m.Elements).ToList();
        Assert.Equal(["D0", "D1", "D2", "D3", "D4"], held);
        Assert.Contains(rack.Modules, m => m.Type == "digitals4");
        // the MAX1000 has none
        var max = new PanelDocument { Profile = BoardProfile.Max1000 };
        Assert.Equal(0, RackPlan.Left(max, RackModuleType.Get("digitals4")));
    }

    [Fact]
    public void TheNameTableTellsForthTheSlotsUnitsAndTheDigitalWord()
    {
        var doc = new PanelDocument();
        doc.Add(ElementType.Reference, 0, 0);
        doc.Add(ElementType.Potentiometer, 0, 0);
        doc.Add(ElementType.Integrator, 0, 0);
        doc.Add(ElementType.Digital, 0, 0);
        doc.Add(ElementType.Comparator, 0, 0);
        doc.Connect("R1", "P1", "in");
        doc.Connect("P1", "I1", "in1");
        doc.Connect("D0", "I1", "in2");
        doc.Connect("I1", "C1", "a");
        doc.Connect("D0", "C1", "c");
        doc["P1"].Digital = true;
        doc["P1"].Setting = 0.3;
        var (table, error) = PanelCompiler.Build(doc);
        Assert.Null(error);
        var profile = BoardProfile.ArtyZ7;
        var t = NameTable.Build(doc, table!, profile, 1, 7);
        uint Cell(int at) => System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(t.AsSpan(at));
        Assert.Equal(NameTable.Magic, Cell(0));
        Assert.Equal(5u, Cell(4));
        Assert.Equal(1e-6f, BitConverter.UInt32BitsToSingle(Cell(8)));
        Assert.Equal(7u, Cell(12));
        Assert.Equal(16 + 32 * 5, t.Length);
        int At(string name) => 16 + 32 * Enumerable.Range(0, 5).Single(k => Cell(16 + 32 * k) == NameTable.Pack(name));
        Assert.Equal(0x3044u, NameTable.Pack("D0"));
        Assert.Equal((uint)ElementKind.Digital, Cell(At("D0") + 4));
        Assert.Equal((uint)table!.SlotOf("D0"), Cell(At("D0") + 8));
        Assert.Equal(0u, Cell(At("I1") + 12));                     // integrator unit 0
        Assert.Equal(0u, Cell(At("C1") + 12));                     // comparator pin 0
        Assert.Equal(uint.MaxValue, Cell(At("R1") + 12));
        // the digital potentiometer: its word in bank 1, the coefficient Forth's pot! puts in
        int p = At("P1");
        Assert.Equal((uint)(ElementKind.Potentiometer) | 0x100, Cell(p + 4));
        int address = (int)Cell(p + 16);
        Assert.InRange(address, H.Word0 + 0x200, H.Info - 1);
        ulong word = Cell(p + 20) | (ulong)Cell(p + 24) << 32;
        var load = profile.Load(table, 1).Single(w => w.Address == address);
        Assert.Equal(load.Data, word | (ulong)table.Formats.ToCoefficient(0.3));
        // Forth's rounding: (f * 2^21 + 1) / 2, halves up
        static long Forth(double f) => ((long)(f * (1 << 21)) + 1) >> 1;
        foreach (var f in new[] { 0.0, 0.3, 0.5, 0.123457, 1.0 })
            Assert.Equal(table.Formats.ToCoefficient(f), Forth(f));
    }

    [Fact]
    public void TheStartupPatchStartsDigitalInputsAtTheirPanelValues()
    {
        var doc = new PanelDocument();
        doc.Add(ElementType.Digital, 0, 0).Setting = 0.5;
        doc.Add(ElementType.Integrator, 0, 0);
        doc.Connect("D0", "I1", "in1");
        var (w, error) = StartupPatch.Build(doc, RunMode.Manual, new RunSettings(), Mode.IC);
        Assert.Null(error);
        var t = PanelCompiler.Build(doc).Table!;
        Assert.Contains(w!, x => x.Address == H.Value + t.SlotOf("D0") && x.Data == 1UL << 29);
    }
}
