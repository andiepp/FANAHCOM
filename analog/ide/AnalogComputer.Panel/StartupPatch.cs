using AnalogComputer.Engine;
using H = AnalogComputer.Engine.HardwareImage;

namespace AnalogComputer.Panel;

/// <summary>
/// The startup patch (design 4.11): the engine writes that load a patch on a freshly reset engine and set
/// it running as it runs now, so the board's ARM program can replay them from its flash at power-up.
/// The table, initial values, the analog inputs and comparator pins (4.10), the outputs' channels (the
/// scope's channels A..D), the switches, buttons and LEDs on a board with the package (6.11), FANAHCOM's
/// line in and line out on a board with the codec (design/pmod-i2s2.md), the PmodAD1's and PmodDA2's maps
/// on a board with them (design/pmod-ad1-da2.md), the frame period, then REP or a
/// single run with their IC and OP times, or a mode set by hand.
/// </summary>
public static class StartupPatch
{
    public static (List<HardwareWrite>? Writes, string? Error) Build(PanelDocument doc, RunMode runMode, RunSettings run, Mode manual, bool boardSupport = false, bool line = false, bool pmod = false)
    {
        var (table, error) = PanelCompiler.Build(doc);
        if (table is null)
            return (null, error ?? "the patch does not build");
        var profile = doc.Profile;        // the board's table words and period (the Teensy 4.1 has its own)
        var w = new List<HardwareWrite>();
        w.AddRange(profile.Load(table, 0));
        w.AddRange(H.InitialValues(table));
        w.Add(new(H.ClearStates, 0xFFFFF));
        w.Add(new(H.Bank, 0));
        for (int n = 0; n < profile.AnalogInputs; n++)
            w.Add(new(H.InputMap + n, table.HasSlot($"A{n}") ? H.InputWord(table.SlotOf($"A{n}"), true) : 0));
        for (int k = 0; k < profile.ComparatorPins; k++)
            w.Add(new(H.PinMap + k, table.HasSlot($"C{k + 1}") ? H.PinWord(table.SlotOf($"C{k + 1}"), true) : 0));
        if (boardSupport)
            w.AddRange(BoardSupport.MapWrites(doc, table, profile));   // the board's own keys and LEDs
        // FANAHCOM: the digital inputs start at their panel values, then the Forth cores set them (design 3.6)
        foreach (var d in doc.Elements.Where(e => e.Kind == ElementKind.Digital && table.HasSlot(e.Name)))
        {
            long v = Math.Clamp(table.Formats.ToValue(d.Setting), -table.Formats.Limit, table.Formats.Limit);
            w.Add(new(H.Value + table.SlotOf(d.Name), (ulong)v & 0xFFFF_FFFF));
        }
        // FANAHCOM: the codec writes line in and plays line out's sources; without it, line in's panel value
        if (line)
            w.AddRange(BoardSupport.LineWrites(doc, table));
        else
            foreach (var li in doc.Elements.Where(e => e.Kind == ElementKind.LineIn && table.HasSlot(e.Name)))
                w.Add(new(H.Value + table.SlotOf(li.Name), (ulong)table.Formats.ToValue(Math.Clamp(li.Setting, -1, 1)) & 0xFFFF_FFFF));
        // FANAHCOM: the PmodAD1 writes AD0/AD1, the PmodDA2 plays DA0/DA1's sources; without them, the panel values
        if (pmod)
            w.AddRange(BoardSupport.PmodWrites(doc, table));
        else
            foreach (var ad in doc.Elements.Where(e => e.Kind == ElementKind.PmodIn && table.HasSlot(e.Name)))
                w.Add(new(H.Value + table.SlotOf(ad.Name), (ulong)table.Formats.ToValue(Math.Clamp(ad.Setting, -1, 1)) & 0xFFFF_FFFF));
        // the outputs IO0..IO3 follow the capture's channel slots; a channel that is off reads a slot kept at 0
        int zero = table.SlotNames.Length < H.MaxSlots ? H.ZeroSlot : 0;
        w.Add(new(H.Value + zero, 0));
        long slots = 0;
        for (int ch = 0; ch < 4; ch++)
        {
            int s = doc.Scope.Channels[ch] is { } name && table.HasSlot(name) ? table.SlotOf(name) : zero;
            slots |= (long)s << (8 * ch);
        }
        w.Add(new(H.CaptureSlots, (ulong)slots));
        w.Add(new(H.Period, (ulong)profile.PeriodClocks(table)));
        double rate = table.Formats.FrameRate;
        if (runMode == RunMode.Manual)
            w.Add(new(H.Mode, (ulong)manual));
        else
        {
            long ic = Math.Max(1, (long)Math.Round(run.IcSeconds * rate));
            long op = Math.Max(1, (long)Math.Round(run.OpSeconds * rate));
            w.Add(new(H.IcFrames, (ulong)ic));
            w.Add(new(H.OpFrames, (ulong)op));
            w.Add(new(H.Start, runMode == RunMode.Repetitive ? 1UL : 2UL));
        }
        return (w, null);
    }

    /// <summary>A few words on what the patch does at power-up, for the IDE's message.</summary>
    public static string Describe(RunMode runMode, RunSettings run, Mode manual) => runMode switch
    {
        RunMode.Repetitive => $"REP, IC {Seconds(run.IcSeconds)}, OP {Seconds(run.OpSeconds)}",
        RunMode.Single => $"a single run, IC {Seconds(run.IcSeconds)}, OP {Seconds(run.OpSeconds)}",
        _ => manual.ToString(),
    };

    private static string Seconds(double s) => s >= 1 ? $"{s:0.###} s" : $"{s * 1000:0.###} ms";
}
