namespace AnalogComputer.Engine;

/// <summary>
/// The element table as the Teensy 4.1's software engine holds it (design/mcu-port.md 4.5): FANACOM's
/// model in C, in a timer interrupt. An element list in the model's order and a term list, both in two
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

    /// <summary>The processor's clock: the frame's period and the clocks the board reports count in it.</summary>
    public const double ClockHz = 600e6;

    // The cost model, measured on the board in stage 1 (design/mcu-results.md, section 3), in clocks
    public const int FrameOverhead = 36;
    public const int TermClocks = 10;

    /// <summary>The frame's interrupt beyond the engine's own work: entering and leaving it, an ADC conversion
    /// into its slot, the comparator pins, the capture (stage 3: about 370 measured, design/mcu-results.md 9).</summary>
    public const int InterruptClocks = 450;

    /// <summary>The share of each period the engine may take: the rest is the Forth core's, USB's and the firmware's.</summary>
    public const double Share = 0.8;

    public static int ElementClocks(OpKind kind) => kind switch
    {
        OpKind.Summer => 73,
        OpKind.Integrator => 90,
        OpKind.Multiplier => 70,
        OpKind.Function => 82,
        OpKind.Comparator => 77,
        OpKind.Scale => 98,
        _ => 99,      // generator
    };

    /// <summary>The engine's own clocks for a frame of the table, by the cost model (what the board's
    /// ReadLastClocks shows, within a few per cent).</summary>
    public static int WorkClocks(Table t) =>
        FrameOverhead + TermClocks * t.Terms.Length + t.Entries.Sum(e => ElementClocks(e.Kind));

    /// <summary>The clocks the table needs of a period: its work and the interrupt, with the reserve for
    /// the rest of the firmware (<see cref="Share"/>). A frame fits when this is at most the period.</summary>
    public static int FrameClocks(Table t) => (int)Math.Ceiling((WorkClocks(t) + InterruptClocks) / Share);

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

    public static string Describe(Table t) =>
        $"{t.Entries.Length} elements, {t.Terms.Length} terms; about {WorkClocks(t)} clocks a frame on the software engine";
}
