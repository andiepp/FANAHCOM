using AnalogComputer.Engine;
using AnalogComputer.Panel;
using H = AnalogComputer.Engine.HardwareImage;

namespace AnalogComputer.Panel.Tests;

using Engine = AnalogComputer.Engine.Engine;

/// <summary>FANAHCOM: the Pmod I2S2's line in LI0/LI1 and line out LO0/LO1 (design/pmod-i2s2.md).</summary>
public class LineTests
{
    [Fact]
    public void LineElementsAreNamedLiAndLoAndOnlyTheArtyHasThem()
    {
        var doc = new PanelDocument();
        Assert.Equal("LI0", doc.Add(ElementType.LineIn, 0, 0).Name);
        Assert.Equal("LI1", doc.Add(ElementType.LineIn, 0, 0).Name);
        Assert.Throws<PatchException>(() => doc.Add(ElementType.LineIn, 0, 0));
        Assert.Equal("LO0", doc.Add(ElementType.LineOut, 0, 0).Name);
        Assert.Equal("LO1", doc.Add(ElementType.LineOut, 0, 0).Name);
        Assert.Throws<PatchException>(() => doc.Add(ElementType.LineOut, 0, 0));
        Assert.Equal(0, ElementType.LineIn.Count(BoardProfile.Max1000.Capacity));
        Assert.Equal(0, ElementType.LineOut.Count(BoardProfile.Max1000.Capacity));
        Assert.False(ElementType.LineOut.HasOutput);
        Assert.True(ElementType.LineIn.HasOutput);
    }

    /// <summary>LI0 → summer → LO0, LI1 → LO1 straight, on the Arty.</summary>
    private static PanelDocument Patch()
    {
        var doc = new PanelDocument();
        var l = doc.Add(ElementType.LineIn, 0, 0);
        var r = doc.Add(ElementType.LineIn, 0, 40);
        var s = doc.Add(ElementType.Summer, 100, 0);
        var lo = doc.Add(ElementType.LineOut, 200, 0);
        var ro = doc.Add(ElementType.LineOut, 200, 40);
        doc.Connect(l.Name, s.Name, "in1");
        doc.Connect(s.Name, lo.Name, "in");
        doc.Connect(r.Name, ro.Name, "in");
        l.Setting = 0.5;
        r.Setting = -0.25;
        return doc;
    }

    [Fact]
    public void LineInIsAnEngineInputAndLineOutPlaysItsSource()
    {
        var doc = Patch();
        var (table, error) = PanelCompiler.Build(doc);
        Assert.Null(error);
        Assert.True(table!.HasSlot("LI0"));
        Assert.True(table.HasSlot("LI1"));
        Assert.False(table.HasSlot("LO0"));          // a sink: no element of its own in the engine
        var e = new Engine(table);
        e.SetInput("LI0", 0.5);
        e.Step(10);
        Assert.Equal(-0.5, e.Read("S1"), 4);
    }

    [Fact]
    public void TheMapsGiveLineInItsSlotsAndLineOutItsSources()
    {
        var doc = Patch();
        var (table, _) = PanelCompiler.Build(doc);
        var w = BoardSupport.LineWrites(doc, table!).ToDictionary(x => x.Address, x => x.Data);
        Assert.Equal(H.LineWord(table!.SlotOf("LI0"), true), w[H.LineInMap]);
        Assert.Equal(H.LineWord(table.SlotOf("LI1"), true), w[H.LineInMap + 1]);
        Assert.Equal(H.LineWord(table.SlotOf("S1"), true), w[H.LineOutMap]);
        Assert.Equal(H.LineWord(table.SlotOf("LI1"), true), w[H.LineOutMap + 1]);
        Assert.Equal(0x100UL, w[H.LineInMap] & 0x100);

        // without a cord LO1 is off (Forth plays it), and without LI1 its map is off too
        doc.Wires.Remove(doc.WireAt("LO1", "in")!);
        doc.Remove("LI1");
        (table, _) = PanelCompiler.Build(doc);
        w = BoardSupport.LineWrites(doc, table!).ToDictionary(x => x.Address, x => x.Data);
        Assert.Equal(0UL, w[H.LineInMap + 1]);
        Assert.Equal(0UL, w[H.LineOutMap + 1]);
        Assert.NotEqual(0UL, w[H.LineOutMap]);
    }

    [Fact]
    public void TheStartupPatchSetsTheMapsOnABoardWithTheCodec()
    {
        var doc = Patch();
        var (table, _) = PanelCompiler.Build(doc);
        var (with, e1) = StartupPatch.Build(doc, RunMode.Repetitive, new RunSettings(), Mode.IC, boardSupport: true, line: true);
        Assert.Null(e1);
        Assert.Contains(with!, x => x.Address == H.LineOutMap && x.Data == H.LineWord(table!.SlotOf("S1"), true));
        // without the codec: no maps, line in's panel value in its slot
        var (without, _) = StartupPatch.Build(doc, RunMode.Repetitive, new RunSettings(), Mode.IC, boardSupport: true);
        Assert.DoesNotContain(without!, x => x.Address is >= H.LineCodec and <= H.LineOutMap + 1);
        Assert.Contains(without!, x => x.Address == H.Value + table!.SlotOf("LI0") && x.Data == (ulong)table.Formats.ToValue(0.5));
    }

    [Fact]
    public void LineInSurvivesTheFileAndSitsInTheRack()
    {
        var doc = Patch();
        var back = PanelFile.Parse(PanelFile.Serialize(doc));
        Assert.Equal(0.5, back["LI0"].Setting);
        Assert.Equal(ElementKind.LineOut, back["LO1"].Kind);
        Assert.Equal("LI1", back.WireAt("LO1", "in")!.From);
        var rack = RackPlan.ForPatch(doc);
        Assert.Contains(rack.Modules, m => m.Type == "linein");
        Assert.Contains(rack.Modules, m => m.Type == "lineout");
    }

    [Fact]
    public void TheEquationsListWhatLineOutPlays()
    {
        var text = string.Join("\n", Equations.Derive(Patch()).Select(l => $"{l.Lhs} {l.Rhs}"));
        Assert.Contains("Line out", text);
        Assert.Contains("LO0", text);
    }
}
