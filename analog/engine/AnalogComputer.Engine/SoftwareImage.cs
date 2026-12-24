namespace AnalogComputer.Engine;

/// <summary>
/// The element table as the software engine of the Teensy 4.1 and the Pico 2 W holds it (design/mcu-port.md
/// 4.5): FANACOM's model in C. An element list in the model's order and a term list, both in two
/// banks, like the serial engine's (<see cref="SerialImage"/>) but with words wide enough for the full
/// machine. Gains, generators and function tables are at the Arty's addresses, two banks of each; the
/// rest of the register map is the Arty's (<see cref="HardwareImage"/>).
/// </summary>
public static class SoftwareImage
{
    public const int Element = 0x1000;        // + bank*0x100 + element: see ElementWord
    public const int TermWords = 0x1800;      // + bank*0x200 + term: see TermWord
    public const int ElementCount = HardwareImage.PairCount;   // + bank: elements in the bank

    public const int MaxElements = 128;
    public const int MaxTerms = 512;
    public const int MaxTermsPerElement = 1023;

    /// <summary>The engine's own clocks for a frame of the table, by the board's cost model (what the board's
    /// ReadLastClocks shows, within a few per cent).</summary>
    public static int WorkClocks(Table t, SoftwareCost cost) =>
        (int)Math.Round(cost.Frame + cost.Term * t.Terms.Length + t.Entries.Sum(e => cost.Element(e.Kind)));

    /// <summary>The clocks the table needs of a period: its work and the overhead, with the reserve for the rest
    /// of the firmware (<see cref="SoftwareCost.Share"/>). A frame fits when this is at most the period.</summary>
    public static int FrameClocks(Table t, SoftwareCost cost) =>
        (int)Math.Ceiling((WorkClocks(t, cost) + cost.Overhead + cost.Input * t.Inputs.Length
                           + (t.Entries.Any(e => e.Kind == OpKind.Comparator) ? cost.Pins : 0)) / cost.Share);

    /// <summary>An element: [7:0] output slot, [10:8] kind, [14:11] unit, [24:15] first term, [34:25] terms,
    /// [44:35] split (an integrator's IC terms).</summary>
    public static ulong ElementWord(TableEntry e, int unit) =>
        (ulong)(uint)(e.OutSlot & 0xFF) | ((ulong)e.Kind << 8) | ((ulong)(uint)(unit & 0xF) << 11)
        | ((ulong)(uint)(e.FirstTerm & 0x3FF) << 15) | ((ulong)(uint)(e.TermCount & 0x3FF) << 25)
        | ((ulong)(uint)(e.SplitCount & 0x3FF) << 35);

    /// <summary>A term: [24:0] coefficient (Q5.20), [32:25] the value slot read.</summary>
    public static ulong TermWord(Term t) => ((ulong)t.Coefficient & 0x1FF_FFFF) | ((ulong)(uint)(t.Slot & 0xFF) << 25);

    /// <summary>Everything that describes the table, written into a bank (not yet switched to).</summary>
    public static List<HardwareWrite> Load(Table t, int bank)
    {
        if (t.SlotNames.Length > HardwareImage.MaxSlots)
            throw new PatchException($"{t.SlotNames.Length} value slots; the engine has {HardwareImage.MaxSlots}");
        if (t.Entries.Length > MaxElements)
            throw new PatchException($"{t.Entries.Length} elements in the table; the engine has {MaxElements}");
        if (t.Terms.Length > MaxTerms)
            throw new PatchException($"{t.Terms.Length} input terms; the engine has {MaxTerms}");
        if (t.Functions.Length > HardwareImage.Functions)
            throw new PatchException($"{t.Functions.Length} function tables; the engine has {HardwareImage.Functions}");
        if (t.Entries.Any(e => e.TermCount > MaxTermsPerElement))
            throw new PatchException($"an element with more than {MaxTermsPerElement} input terms");
        var units = HardwareImage.Units(t);
        var w = new List<HardwareWrite>();
        for (int i = 0; i < t.Entries.Length; i++)
        {
            var e = t.Entries[i];
            w.Add(new(Element + bank * 0x100 + i, ElementWord(e, units[i])));
            if (e.Kind == OpKind.Integrator)
                w.Add(new(HardwareImage.Gain + bank * 16 + units[i], (ulong)t.Formats.IntegratorGain(e.TimeScale)));
        }
        for (int k = 0; k < t.Terms.Length; k++)
            w.Add(new(TermWords + bank * 0x200 + k, TermWord(t.Terms[k])));
        w.Add(new(ElementCount + bank, (ulong)t.Entries.Length));

        // generators: every unit gets its settings, unused ones stand still
        var gen = new GeneratorSpec?[HardwareImage.Generators];
        for (int i = 0; i < t.Entries.Length; i++)
            if (t.Entries[i].Kind == OpKind.Generator)
                gen[units[i]] = t.Generators[t.Entries[i].FunctionIndex];
        for (int u = 0; u < HardwareImage.Generators; u++)
        {
            var g = gen[u];
            int a = HardwareImage.Generator + bank * 16 + u * 4;
            w.Add(new(a, g is { } s ? (ulong)s.PhaseStep : 0));
            w.Add(new(a + 1, g is { } s1 ? (ulong)s1.AmplitudeCoefficient & 0x1FF_FFFF : 0));
            w.Add(new(a + 2, g is { } s2 ? (ulong)s2.Waveform : 0));
        }

        for (int fn = 0; fn < t.Functions.Length; fn++)
        {
            var q = t.Functions[fn].Quantize(t.Formats);
            for (int k = 0; k < q.Length; k++)
                w.Add(new(HardwareImage.Function + bank * 0x2000 + fn * 0x800 + k, (ulong)q[k] & 0xFFFF_FFFF));
        }
        return w;
    }

    /// <summary>New coefficients for the same table in a bank: the term words that changed.</summary>
    public static List<HardwareWrite> Coefficients(Table t, long[] coefficients, int bank)
    {
        var w = new List<HardwareWrite>();
        for (int k = 0; k < t.Terms.Length; k++)
            if (coefficients[k] != t.Terms[k].Coefficient)
                w.Add(new(TermWords + bank * 0x200 + k, TermWord(t.Terms[k] with { Coefficient = coefficients[k] })));
        return w;
    }

    public static string Describe(Table t, SoftwareCost cost) =>
        $"{t.Entries.Length} elements, {t.Terms.Length} terms; about {WorkClocks(t, cost)} clocks a frame on the software engine";
}

/// <summary>What a frame costs on a processor that runs the software engine, in its clocks, measured on the board
/// (least squares over the benchmark's tables).</summary>
/// <param name="ClockHz">The processor's clock: the frame's period and the clocks the board reports count in it.</param>
/// <param name="Frame">Every frame.</param>
/// <param name="Term">Every input term.</param>
/// <param name="Overhead">A frame beyond the engine's own work: pacing, the capture, the outside world.</param>
/// <param name="Share">The share of each period the engine may take.</param>
/// <param name="Input">An analog input into its slot (0: in the overhead).</param>
/// <param name="Pins">The comparator pins, when the patch has a comparator (0: in the overhead).</param>
public sealed record SoftwareCost(
    double ClockHz, double Frame, double Term,
    double Summer, double Integrator, double Multiplier, double Function, double Comparator, double Scale, double Generator,
    double Overhead, double Share, double Input = 0, double Pins = 0)
{
    /// <summary>The Teensy 4.1 (design/mcu-results.md, sections 3 and 9). Its overhead is the frame's interrupt; a
    /// fifth of each period stays for the Forth core, USB and the firmware.</summary>
    public static SoftwareCost Teensy41 { get; } = new(600e6, 36, 10, 73, 90, 70, 82, 77, 98, 99, Overhead: 450, Share: 0.8);

    /// <summary>The Raspberry Pi Pico 2 W (design/pico2w-results.md): one of its two cores has the engine alone, so
    /// the reserve only covers the model's error. The overhead is the longest frame's, a run's first, with the
    /// pacing: over a thousand starts of every example at least 85 clocks less than counted.</summary>
    public static SoftwareCost Pico2W { get; } = new(150e6, 97, 16.5, 63, 110, 61, 84, 52, 48, 115, Overhead: 400, Share: 0.97, Input: 50, Pins: 60);

    public double Element(OpKind kind) => kind switch
    {
        OpKind.Summer => Summer,
        OpKind.Integrator => Integrator,
        OpKind.Multiplier => Multiplier,
        OpKind.Function => Function,
        OpKind.Comparator => Comparator,
        OpKind.Scale => Scale,
        _ => Generator,
    };
}
