using AnalogComputer.Engine;
using AnalogComputer.Panel;
using Xunit.Abstractions;

namespace AnalogComputer.Panel.Tests;

/// <summary>The Teensy 4.1's profile (design/mcu-port.md 4.4, 4.5): the full machine on the software engine,
/// frames from the cost model of stage 1, its own table words.</summary>
public class SoftwareProfileTests(ITestOutputHelper output)
{
    private static readonly BoardProfile Teensy = BoardProfile.Teensy41;

    [Fact]
    public void EveryExampleForAnyBoardGetsAFrameTheCostModelFits()
    {
        foreach (var ex in ExampleLibrary.All.Where(x => x.Board is null))
        {
            var doc = ex.Build();
            doc.Profile = Teensy;
            var (table, error) = PanelCompiler.Build(doc);
            Assert.True(table is not null, $"{ex.Title}: {error}");
            int clocks = Teensy.FrameClocks(table!);
            output.WriteLine($"{ex.Title,-45} {table!.Formats.FrameSeconds * 1e6,3:0} µs  {clocks,5} clocks  {SoftwareImage.Describe(table)}");
            Assert.InRange(clocks, 1, Teensy.PeriodClocks(table));
            // the shortest frame the patch fits: a shorter one would not hold it
            int k = Array.IndexOf(Teensy.FrameChoices, table.Formats.FrameSeconds);
            Assert.True(k == 0 || clocks > Teensy.FrameChoices[k - 1] * SoftwareImage.ClockHz, ex.Title);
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
    }
}
