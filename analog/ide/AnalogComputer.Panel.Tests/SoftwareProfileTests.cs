using AnalogComputer.Engine;
using AnalogComputer.Panel;
using Xunit.Abstractions;

namespace AnalogComputer.Panel.Tests;

/// <summary>The profiles of the Teensy 4.1 (design/mcu-port.md 4.4, 4.5) and the Pico 2 W (design/pico2w-results.md):
/// the full machine on the software engine, frames from each board's cost model, their own table words.</summary>
public class SoftwareProfileTests(ITestOutputHelper output)
{
    private static readonly BoardProfile Teensy = BoardProfile.Teensy41;

    private static readonly BoardProfile Pico = BoardProfile.Pico2W;

    [Theory]
    [InlineData("Teensy 4.1")]
    [InlineData("Pico 2 W")]
    public void EveryExampleForAnyBoardGetsAFrameTheCostModelFits(string board)
    {
        var profile = BoardProfile.All.Single(p => p.Name == board);
        foreach (var ex in ExampleLibrary.All.Where(x => x.Board is null))
        {
            var doc = ex.Build();
            doc.Profile = profile;
            var (table, error) = PanelCompiler.Build(doc);
            // the bare board has no switches, buttons, RGB LEDs or line in/out: such a patch is refused
            if (doc.Elements.Any(e => e.Kind is ElementKind.Switch or ElementKind.Button or ElementKind.Led or ElementKind.LineIn or ElementKind.LineOut))
            {
                Assert.True(table is null, $"{ex.Title}: should not fit the bare {board}");
                output.WriteLine($"{ex.Title,-45} refused: {error}");
                continue;
            }
            Assert.True(table is not null, $"{ex.Title}: {error}");
            int clocks = profile.FrameClocks(table!);
            output.WriteLine($"{ex.Title,-45} {table!.Formats.FrameSeconds * 1e6,3:0} µs  {clocks,5} clocks  {SoftwareImage.Describe(table, profile.Cost!)}");
            Assert.InRange(clocks, 1, profile.PeriodClocks(table));
            // the shortest frame the patch fits: a shorter one would not hold it
            int k = Array.IndexOf(profile.FrameChoices, table.Formats.FrameSeconds);
            Assert.True(k == 0 || clocks > profile.FrameChoices[k - 1] * profile.ClockHz, ex.Title);
        }
    }

    [Fact]
    public void TheWordsHoldTheWholeMachine()
    {
        var e = new TableEntry("I16", OpKind.Integrator, 255, 300, 400, 210, 1, 0);
        ulong w = SoftwareImage.ElementWord(e, 15);
        Assert.Equal(255UL, w & 0xFF);
        Assert.Equal((ulong)OpKind.Integrator, (w >> 8) & 7);
        Assert.Equal(15UL, (w >> 11) & 0xF);
        Assert.Equal(300UL, (w >> 15) & 0x3FF);
        Assert.Equal(400UL, (w >> 25) & 0x3FF);
        Assert.Equal(210UL, (w >> 35) & 0x3FF);
        ulong t = SoftwareImage.TermWord(new Term(255, -(1L << 24), -16, []));
        Assert.Equal(1UL << 24, t & 0x1FF_FFFF);
        Assert.Equal(255UL, t >> 25);
    }

    [Fact]
    public void TheHelloNamesTheTeensy()
    {
        var info = new BoardInfo(BoardInfo.ExpectedId, 0x00010000, 600_000_000, 0x00030000, 4096, 65000, BoardInfo.Teensy41Profile);
        Assert.Same(Teensy, info.Profile);
        Assert.Equal("Teensy 4.1", info.BoardName);
        Assert.False(info.IsHybrid);
        Assert.False(info.CanStream);
        Assert.False(info.CanStorePatch);       // from wrapper level 2.0 (stage 3)
        Assert.Equal("TEENSY 4.1", BoardSupport.BoardName(Teensy));
        // stage 3: the outside world and the startup patch at wrapper level 2.0; no board package, no codec
        var stage3 = info with { WrapperVersion = HardwareImage.OutsideWorldVersion };
        Assert.True(stage3.CanStorePatch);
        Assert.False(stage3.IsHybrid);
        Assert.True(stage3.WrapperVersion < HardwareImage.BoardSupportVersion);
        // stage 4: the Forth core at wrapper level 2.1, the hybrid link on the Teensy's own firmware 3.0
        var stage4 = info with { WrapperVersion = HardwareImage.TeensyForthVersion };
        Assert.True(stage4.IsHybrid);
        Assert.True(stage4.CanStorePatch);
        Assert.True(stage4.WrapperVersion < HardwareImage.BoardSupportVersion);
        // an Arty at the same wrapper level is not hybrid: its gate stays wrapper 3.3 with firmware 2.0
        Assert.False((stage4 with { ProfileId = 0 }).IsHybrid);
        Assert.False(stage4.CanStream);
        Assert.False(stage4.HasBoardSupport);
        // stage 5: the board support (its LED) and the stream at 2.2, still no codec
        var stage5 = info with { WrapperVersion = HardwareImage.TeensyBoardVersion, Firmware = 0x00030001 };
        Assert.True(stage5.IsHybrid);
        Assert.True(stage5.CanStream);
        Assert.True(stage5.HasBoardSupport);
        Assert.False((stage5 with { ProfileId = 0 }).CanStream);
        Assert.Equal(1, Teensy.LedMaps);
        Assert.Equal(0, Teensy.KeyMaps);
    }

    [Fact]
    public void TheHelloNamesThePico()
    {
        var info = new BoardInfo(BoardInfo.ExpectedId, 0x00010000, 150_000_000, 0x00040000, 4096, 8192, BoardInfo.Pico2WProfile);
        Assert.Same(Pico, info.Profile);
        Assert.Equal("Pico 2 W", info.BoardName);
        Assert.Equal("PICO 2 W", BoardSupport.BoardName(Pico));
        // wrapper level 1.0, the engine only; its later levels mean what the Teensy's do
        Assert.False(info.CanStorePatch || info.IsHybrid || info.CanStream || info.HasBoardSupport);
        Assert.True((info with { WrapperVersion = HardwareImage.OutsideWorldVersion }).CanStorePatch);
        Assert.True((info with { WrapperVersion = HardwareImage.TeensyForthVersion }).IsHybrid);
        Assert.True((info with { WrapperVersion = HardwareImage.TeensyBoardVersion }).CanStream);
        Assert.Equal((3, 0, 0), (Pico.AnalogInputs, Pico.KeyMaps, Pico.LedMaps));
    }

    [Fact]
    public void AStoredPatchCarriesTheTeensysOwnTableWords()
    {
        var doc = ExampleLibrary.All.First(x => x.Title.StartsWith("Lorenz")).Build();
        doc.Profile = Teensy;
        var run = new RunSettings { IcSeconds = 0.01, OpSeconds = 1, Mode = RunMode.Repetitive };
        var (w, error) = StartupPatch.Build(doc, RunMode.Repetitive, run, Mode.IC);
        Assert.True(w is not null, error);
        var table = PanelCompiler.Build(doc).Table!;
        // the software engine's element and term words in bank 0, as the profile loads them
        Assert.Equal(Teensy.Load(table, 0).Select(x => (x.Address, x.Data)),
                     w!.Take(Teensy.Load(table, 0).Count).Select(x => (x.Address, x.Data)));
        Assert.Contains(w, x => x.Address == SoftwareImage.Element);
        Assert.Contains(w, x => x.Address == SoftwareImage.TermWords);
        // all nine inputs and four comparator pins mapped (off where the patch has no A or C), the Teensy's period
        Assert.Equal(Teensy.AnalogInputs, w.Count(x => x.Address >= HardwareImage.InputMap && x.Address < HardwareImage.InputMap + 9));
        Assert.Equal(Teensy.ComparatorPins, w.Count(x => x.Address >= HardwareImage.PinMap && x.Address < HardwareImage.PinMap + 4));
        Assert.Contains(w, x => x.Address == HardwareImage.Period && x.Data == (ulong)Teensy.PeriodClocks(table));
    }
}
