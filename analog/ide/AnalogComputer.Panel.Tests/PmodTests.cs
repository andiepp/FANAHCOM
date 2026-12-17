using AnalogComputer.Engine;
using AnalogComputer.Panel;
using H = AnalogComputer.Engine.HardwareImage;

namespace AnalogComputer.Panel.Tests;

using Engine = AnalogComputer.Engine.Engine;

/// <summary>FANAHCOM: the PmodAD1's inputs AD0/AD1 and the PmodDA2's outputs DA0/DA1 (design/pmod-ad1-da2.md).</summary>
public class PmodTests
{
    [Fact]
    public void PmodElementsAreNamedAdAndDaAndOnlyTheArtyHasThem()
    {
        var doc = new PanelDocument();
        Assert.Equal("AD0", doc.Add(ElementType.PmodIn, 0, 0).Name);
        Assert.Equal("AD1", doc.Add(ElementType.PmodIn, 0, 0).Name);
        Assert.Throws<PatchException>(() => doc.Add(ElementType.PmodIn, 0, 0));
        Assert.Equal("DA0", doc.Add(ElementType.PmodOut, 0, 0).Name);
        Assert.Equal("DA1", doc.Add(ElementType.PmodOut, 0, 0).Name);
        Assert.Throws<PatchException>(() => doc.Add(ElementType.PmodOut, 0, 0));
        Assert.Equal(0, ElementType.PmodIn.Count(BoardProfile.Max1000.Capacity));
        Assert.Equal(0, ElementType.PmodOut.Count(BoardProfile.Teensy41.Capacity));
        Assert.False(ElementType.PmodOut.HasOutput);
        Assert.True(ElementType.PmodIn.HasOutput);
        // the analog inputs A0 … A8 keep their names: "AD0" is no input A
        Assert.Null(ElementType.Input.NumberOf("AD0"));
        Assert.Null(ElementType.PmodIn.NumberOf("A0"));
        Assert.Throws<PatchException>(() => doc.Connect("DA0", "AD0", "in"));
    }

    /// <summary>AD0 → summer → DA0 (bipolar), AD1 → DA1 straight (both unipolar).</summary>
    private static PanelDocument Patch()
    {
        var doc = new PanelDocument();
        var a = doc.Add(ElementType.PmodIn, 0, 0);
        var b = doc.Add(ElementType.PmodIn, 0, 40);
        var s = doc.Add(ElementType.Summer, 100, 0);
        var da = doc.Add(ElementType.PmodOut, 200, 0);
        var db = doc.Add(ElementType.PmodOut, 200, 40);
        doc.Connect(a.Name, s.Name, "in1");
        doc.Connect(s.Name, da.Name, "in");
        doc.Connect(b.Name, db.Name, "in");
        a.Setting = 0.5;
        b.Setting = 0.25;
        b.Unipolar = true;
        db.Unipolar = true;
        return doc;
    }

    [Fact]
    public void AnAdInputIsAnEngineInputAndADaOutputPlaysItsSource()
    {
        var doc = Patch();
        var (table, error) = PanelCompiler.Build(doc);
        Assert.Null(error);
        Assert.True(table!.HasSlot("AD0"));
        Assert.True(table.HasSlot("AD1"));
        Assert.False(table.HasSlot("DA0"));          // a sink: no element of its own in the engine
        var e = new Engine(table);
        e.SetInput("AD0", 0.5);
        e.Step(10);
        Assert.Equal(-0.5, e.Read("S1"), 4);
    }

    [Fact]
    public void TheMapsGiveTheInputsTheirSlotsAndTheOutputsTheirSourcesWithTheirRanges()
    {
        var doc = Patch();
        var (table, _) = PanelCompiler.Build(doc);
        var w = BoardSupport.PmodWrites(doc, table!).ToDictionary(x => x.Address, x => x.Data);
        Assert.Equal(H.PmodWord(table!.SlotOf("AD0"), true, false), w[H.PmodAdMap]);
        Assert.Equal(H.PmodWord(table.SlotOf("AD1"), true, true), w[H.PmodAdMap + 1]);
        Assert.Equal(H.PmodWord(table.SlotOf("S1"), true, false), w[H.PmodDaMap]);
        Assert.Equal(H.PmodWord(table.SlotOf("AD1"), true, true), w[H.PmodDaMap + 1]);
        Assert.Equal(0x300UL, w[H.PmodAdMap + 1] & 0x300);
        Assert.Equal(0x100UL, w[H.PmodDaMap] & 0x300);

        // without a cord DA1 is off (Forth's da! plays), and without AD1 its map is off too
        doc.Wires.Remove(doc.WireAt("DA1", "in")!);
        doc.Remove("AD1");
        (table, _) = PanelCompiler.Build(doc);
        w = BoardSupport.PmodWrites(doc, table!).ToDictionary(x => x.Address, x => x.Data);
        Assert.Equal(0UL, w[H.PmodAdMap + 1]);
        Assert.Equal(0UL, w[H.PmodDaMap + 1]);
        Assert.NotEqual(0UL, w[H.PmodDaMap]);
    }

    [Fact]
    public void TheStartupPatchSetsTheMapsOnABoardWithThePmods()
    {
        var doc = Patch();
        var (table, _) = PanelCompiler.Build(doc);
        var (with, e1) = StartupPatch.Build(doc, RunMode.Repetitive, new RunSettings(), Mode.IC, boardSupport: true, line: true, pmod: true);
        Assert.Null(e1);
        Assert.Contains(with!, x => x.Address == H.PmodDaMap && x.Data == H.PmodWord(table!.SlotOf("S1"), true, false));
        // never the owner register: the IDE leaves the headers to Forth (ja-ad1, jb-da2 …)
        Assert.DoesNotContain(with!, x => x.Address == 0xF060);
        // without them: no maps, the inputs' panel values in their slots
        var (without, _) = StartupPatch.Build(doc, RunMode.Repetitive, new RunSettings(), Mode.IC, boardSupport: true, line: true);
        Assert.DoesNotContain(without!, x => x.Address is >= H.PmodAdControl and <= H.PmodDaValue + 1);
        Assert.Contains(without!, x => x.Address == H.Value + table!.SlotOf("AD0") && x.Data == (ulong)table.Formats.ToValue(0.5));
    }

    [Fact]
    public void TheRangeSurvivesTheFileAndTheModulesSitInTheRack()
    {
        var doc = Patch();
        string json = PanelFile.Serialize(doc);
        var back = PanelFile.Parse(json);
        Assert.Equal(0.5, back["AD0"].Setting);
        Assert.False(back["AD0"].Unipolar);
        Assert.True(back["AD1"].Unipolar);
        Assert.True(back["DA1"].Unipolar);
        Assert.Equal(ElementKind.PmodOut, back["DA1"].Kind);
        Assert.Equal("AD1", back.WireAt("DA1", "in")!.From);
        Assert.Equal(2, json.Split("\"unipolar\"").Length - 1);   // only where it is set: older files read the same
        var rack = RackPlan.ForPatch(doc);
        Assert.Contains(rack.Modules, m => m.Type == "pmodad");
        Assert.Contains(rack.Modules, m => m.Type == "pmodda");
    }

    [Fact]
    public void TheEquationsListWhatTheDaOutputsPlay()
    {
        var text = string.Join("\n", Equations.Derive(Patch()).Select(l => $"{l.Lhs} {l.Rhs}"));
        Assert.Contains("D/A out", text);
        Assert.Contains("DA0", text);
        Assert.Contains("DA1 (0 … 1)", text);
    }

    [Fact]
    public void TheWordsMatchTheWrapper()
    {
        // design/pmod-ad1-da2.md 4: [7:0] slot, [8] on, [9] unipolar; wrapper 3.5
        Assert.Equal(0x305UL, H.PmodWord(5, true, true));
        Assert.Equal(0x0FFUL, H.PmodWord(255, false, false));
        Assert.Equal(0x00030005u, H.PmodVersion);
        Assert.True(H.PmodVersion > H.LineVersion);
    }
}
