namespace AnalogComputer.Engine;

/// <summary>How a board's engine works through the table: the Arty's pair stream on two MAC lanes with a
/// scheduler (design 4.8), the MAX 10's serial engine, one element after the other (design 4.12), or the
/// software engine of the Teensy 4.1 and the Pico 2 W, the model in C (design/mcu-port.md).</summary>
public enum EngineKind { Parallel, Serial, Software }

/// <summary>
/// A board FANACOM runs on (design 4.12, decision D9): its engine, the machine's size, the frames a patch
/// can get, the engine clock and the capture. The model and SIM follow the profile; the formats are the
/// same on every board, so SIM is bit-exact with each of them.
/// </summary>
/// <param name="Name">The board's name, as the IDE shows it.</param>
/// <param name="Engine">Which engine the board has.</param>
/// <param name="Capacity">The machine: how many elements of each kind.</param>
/// <param name="FrameChoices">The frames a patch can get, shortest first: the IDE takes the first it fits.</param>
/// <param name="ClockHz">The engine's clock.</param>
/// <param name="CaptureSamples">Samples per scope channel in the capture.</param>
/// <param name="MaxSlots">Value slots of the engine.</param>
/// <param name="Cost">The software engine's cost model on this board; null on the others.</param>
public sealed record BoardProfile(
    string Name,
    EngineKind Engine,
    Capacity Capacity,
    double[] FrameChoices,
    double ClockHz,
    int CaptureSamples,
    int MaxSlots,
    SoftwareCost? Cost = null)
{
    /// <summary>The Digilent Arty Z7-20 (Zynq-7020): the full machine, 1 or 2 µs frames at 200 MHz.</summary>
    public static BoardProfile ArtyZ7 { get; } = new("Arty Z7-20", EngineKind.Parallel, Capacity.Default,
        [1e-6, 2e-6], 200e6, HardwareImage.CaptureSamples, HardwareImage.MaxSlots);

    /// <summary>The Trenz Electronic MAX1000 (MAX 10 10M08): the small machine on the serial engine, 2, 5 or 10 µs at 100 MHz.</summary>
    public static BoardProfile Max1000 { get; } = new("MAX1000", EngineKind.Serial,
        new Capacity(Integrators: 8, Summers: 16, Potentiometers: 32, Multipliers: 2, Functions: 2, Comparators: 2,
                     Inputs: 8, Generators: 2, Switches: 0, Buttons: 1, Leds: 0, Lamps: 8, Digitals: 0, LineIns: 0, LineOuts: 0, Accels: 3, PmodIns: 0, PmodOuts: 0),
        [2e-6, 5e-6, 10e-6], 100e6, SerialImage.CaptureSamples, SerialImage.MaxSlots);

    /// <summary>The PJRC Teensy 4.1 (i.MX RT1062, 600 MHz): the full machine on the software engine, 2, 5, 10 or
    /// 20 µs, the clocks counted in the processor's (design/mcu-port.md 4.4). The bare board: its own LED is the
    /// lamp LED0; no switches, buttons, RGB LEDs, line in/out or Pmod converters (design/mcu-port.md 7).</summary>
    public static BoardProfile Teensy41 { get; } = new("Teensy 4.1", EngineKind.Software,
        Capacity.Default with { Switches = 0, Buttons = 0, Leds = 0, Lamps = 1, LineIns = 0, LineOuts = 0, PmodIns = 0, PmodOuts = 0 },
        [2e-6, 5e-6, 10e-6, 20e-6], SoftwareCost.Teensy41.ClockHz, HardwareImage.CaptureSamples, HardwareImage.MaxSlots, SoftwareCost.Teensy41);

    /// <summary>The Raspberry Pi Pico 2 W (RP2350, 150 MHz): the full machine on the software engine, 5 to 100 µs
    /// (design/pico2w-results.md). The bare board: three analog inputs (A0 … A2), no switches, buttons, LEDs (its
    /// own is on the wireless chip), line in/out or Pmod converters.</summary>
    public static BoardProfile Pico2W { get; } = new("Pico 2 W", EngineKind.Software,
        Capacity.Default with { Inputs = 3, Switches = 0, Buttons = 0, Leds = 0, Lamps = 0, LineIns = 0, LineOuts = 0, PmodIns = 0, PmodOuts = 0 },
        [5e-6, 10e-6, 20e-6, 50e-6, 100e-6], SoftwareCost.Pico2W.ClockHz, HardwareImage.CaptureSamples, HardwareImage.MaxSlots, SoftwareCost.Pico2W);

    /// <summary>The boards FANACOM knows.</summary>
    public static IReadOnlyList<BoardProfile> All { get; } = [ArtyZ7, Max1000, Teensy41, Pico2W];

    /// <summary>The highest generator frequency: 50 kHz, and at most a tenth of the frame rate.</summary>
    public const double MaxGeneratorFrequency = 50_000;

    public static double GeneratorLimit(Formats f) => Math.Min(MaxGeneratorFrequency, Math.Round(f.FrameRate) / 10);

    /// <summary>The frame's clocks, as this board's engine needs them for the table.</summary>
    public int FrameClocks(Table t) => Engine switch
    {
        EngineKind.Serial => SerialImage.FrameClocks(t),
        EngineKind.Software => SoftwareImage.FrameClocks(t, Cost!),
        _ => HardwareImage.FrameClocks(t),
    };

    /// <summary>The clocks of the table's frame: the value of the Period register.</summary>
    public int PeriodClocks(Table t) => (int)Math.Round(t.Formats.FrameSeconds * ClockHz);

    /// <summary>Everything that describes the table, written into a bank (not yet switched to).</summary>
    public List<HardwareWrite> Load(Table t, int bank) => Engine switch
    {
        EngineKind.Serial => SerialImage.Load(t, bank),
        EngineKind.Software => SoftwareImage.Load(t, bank),
        _ => HardwareImage.Load(t, bank),
    };

    /// <summary>New coefficients for the same table in a bank (a turned potentiometer).</summary>
    public List<HardwareWrite> Coefficients(Table t, long[] coefficients, int bank) => Engine switch
    {
        EngineKind.Serial => SerialImage.Coefficients(t, coefficients, bank),
        EngineKind.Software => SoftwareImage.Coefficients(t, coefficients, bank),
        _ => HardwareImage.Coefficients(t, coefficients, bank),
    };

    /// <summary>The table, as the board's engine sees it, for the user.</summary>
    public string Describe(Table t) => Engine switch
    {
        EngineKind.Serial => SerialImage.Describe(t),
        EngineKind.Software => SoftwareImage.Describe(t, Cost!),
        _ => HardwareImage.Describe(t),
    };

    /// <summary>The slot kept at 0 for a scope channel that is off.</summary>
    public int ZeroSlot => MaxSlots - 1;

    /// <summary>The integrators and generators the machine has (their units).</summary>
    public int[] Units(Table t) => HardwareImage.Units(t, Capacity.Integrators, Capacity.Generators);

    /// <summary>The board's outside world: analog inputs at InputMap, comparator pins at PinMap, DAC codes at ReadDac.</summary>
    public int AnalogInputs => Capacity.Inputs;
    public int ComparatorPins => Engine == EngineKind.Serial ? 2 : HardwareImage.ComparatorPins;

    /// <summary>The board support package's registers: keys at KeyMap + k, LED maps at LedMap + j.</summary>
    public int KeyMaps => Capacity.Switches + Capacity.Buttons;
    public int LedMaps => Capacity.Leds * 3 + Capacity.Lamps;

    /// <summary>An LED's code as the board reads it back at LedMap ([31:16]): the Arty's 16 bits; the MAX1000
    /// keeps 8 bits (value bits 29:22) and reads them twice, so full is 0xFFFF on both.</summary>
    public int LedCode(int value) => Engine != EngineKind.Serial ? HardwareImage.LedCode(value)
        : value < 0 ? 0 : value >= 1 << 30 ? 0xFFFF : ((value >> 22) & 0xFF) * 0x101;

    public override string ToString() => Name;
}
