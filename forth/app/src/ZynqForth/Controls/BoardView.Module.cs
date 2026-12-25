using System.Windows;
using System.Windows.Media;
using ZynqForth.Board;
using ZynqForth.Themes;

namespace ZynqForth.Controls;

/// <summary>
/// The board view for FANAHCOM's microcontroller boards, the Raspberry Pi Pico 2 W and the PJRC Teensy 4.1: the
/// module from above with its USB connector at the left, every pin with its name, and the pins the analog machine
/// uses with their element (scope channel, comparator, analog input, LED). The Forth words for the Arty's pins
/// reach none of them, so the live values are the analog machine's, from the host (<see cref="BoardView.Machine"/>).
/// </summary>
public sealed partial class BoardView
{
    /// <summary>What a pin is to FANAHCOM.</summary>
    private enum Use { Free, Power, Scope, Comparator, Analog, Lamp }

    /// <summary>A pin: its name on the board, its physical number (0: the board counts none), its use and the
    /// element on it (the key of its live value).</summary>
    private readonly record struct ModulePin(string Name, int Number, Use Use = Use.Free, string? Element = null);

    private sealed record Module(string Title, ModulePin[] Top, ModulePin[] Bottom, double Pitch, string Note);

    private static readonly Module Pico2W = MakePico();
    private static readonly Module Teensy41 = MakeTeensy();

    private Module? ModuleOf => Model switch
    {
        BoardVersion.Pico2W => Pico2W,
        BoardVersion.Teensy41 => Teensy41,
        _ => null,
    };

    /// <summary>The Pico 2 W: physical pins 1..20 down the left side, 21..40 up the right side, seen from above
    /// with the USB connector on top; here turned, the connector at the left.</summary>
    private static Module MakePico()
    {
        string[] names =
        [
            "GP0", "GP1", "GND", "GP2", "GP3", "GP4", "GP5", "GND", "GP6", "GP7",
            "GP8", "GP9", "GND", "GP10", "GP11", "GP12", "GP13", "GND", "GP14", "GP15",
            "GP16", "GP17", "GND", "GP18", "GP19", "GP20", "GP21", "GND", "GP22", "RUN",
            "GP26", "GP27", "AGND", "GP28", "VREF", "3V3", "3V3EN", "GND", "VSYS", "VBUS",
        ];
        var uses = new Dictionary<string, (Use, string)>
        {
            ["GP2"] = (Use.Scope, "A"), ["GP3"] = (Use.Scope, "B"), ["GP4"] = (Use.Scope, "C"), ["GP5"] = (Use.Scope, "D"),
            ["GP6"] = (Use.Comparator, "C1"), ["GP7"] = (Use.Comparator, "C2"),
            ["GP8"] = (Use.Comparator, "C3"), ["GP9"] = (Use.Comparator, "C4"),
            ["GP26"] = (Use.Analog, "A0"), ["GP27"] = (Use.Analog, "A1"), ["GP28"] = (Use.Analog, "A2"),
        };
        ModulePin Pin(int number)
        {
            string name = names[number - 1];
            return uses.TryGetValue(name, out var u) ? new(name, number, u.Item1, u.Item2)
                : new(name, number, name.StartsWith("GP", StringComparison.Ordinal) ? Use.Free : Use.Power);
        }

        return new Module("RASPBERRY PI PICO 2 W · FANAHCOM",
            [.. Enumerable.Range(0, 20).Select(i => Pin(40 - i))], [.. Enumerable.Range(1, 20).Select(Pin)], 40,
            "All pins 0 … 3.3 V.  Scope outputs: PWM, each needs a filter of 1 kΩ and 100 nF.  The small numbers are the physical pins.");
    }

    /// <summary>The Teensy 4.1's outer rows, seen from above and turned, the USB connector at the left.</summary>
    private static Module MakeTeensy()
    {
        var uses = new Dictionary<int, (Use, string)>
        {
            [2] = (Use.Scope, "A"), [3] = (Use.Scope, "B"), [4] = (Use.Scope, "C"), [5] = (Use.Scope, "D"),
            [28] = (Use.Comparator, "C1"), [29] = (Use.Comparator, "C2"), [30] = (Use.Comparator, "C3"), [31] = (Use.Comparator, "C4"),
            [14] = (Use.Analog, "A0"), [15] = (Use.Analog, "A1"), [16] = (Use.Analog, "A2"), [17] = (Use.Analog, "A3"),
            [22] = (Use.Analog, "A4"), [24] = (Use.Analog, "A5"), [25] = (Use.Analog, "A6"), [40] = (Use.Analog, "A7"),
            [41] = (Use.Analog, "A8"), [13] = (Use.Lamp, "LED0"),
        };
        ModulePin Pin(int number) =>
            uses.TryGetValue(number, out var u) ? new(number.ToString(), 0, u.Item1, u.Item2) : new(number.ToString(), 0);
        ModulePin Power(string name) => new(name, 0, Use.Power);

        ModulePin[] top =
        [
            Power("VIN"), Power("GND"), Power("3V3"), .. Enumerable.Range(0, 11).Select(i => Pin(23 - i)),
            Power("GND"), .. Enumerable.Range(0, 9).Select(i => Pin(41 - i)),
        ];
        ModulePin[] bottom =
        [
            Power("GND"), .. Enumerable.Range(0, 13).Select(Pin), Power("3V3"), .. Enumerable.Range(24, 9).Select(Pin),
        ];
        return new Module("TEENSY 4.1 · FANAHCOM", top, bottom, 34,
            "All pins 0 … 3.3 V, none is 5 V tolerant.  Scope outputs: PWM, each needs two filter stages of 1 kΩ and 10 nF.");
    }

    private void DrawModule(DrawingContext dc, Module module, Brush text, Pen outline)
    {
        Brush dim = Skins.Brush(this, "Zf.DimText", Brushes.Gray);
        Brush free = Skins.Brush(this, "Zf.PinLow", Brushes.DimGray);
        Brush pcb = Skins.Brush(this, "Zf.BoardPcb", Brushes.DarkGreen);
        Brush scope = Skins.Brush(this, "Zf.PinPwm", Brushes.Orchid);
        Brush comparator = Skins.Brush(this, "Zf.PinDriven", Brushes.OrangeRed);
        Brush analog = Skins.Brush(this, "Zf.PinHigh", Brushes.SkyBlue);
        Brush lamp = Skins.Brush(this, "Zf.LedOn", Brushes.Lime);
        IReadOnlyDictionary<string, string>? live = Machine;

        Label(dc, module.Title, 16, 12, text, 13, bold: true);
        bool hasLamp = module.Top.Concat(module.Bottom).Any(p => p.Use == Use.Lamp);
        Legend(dc, 330, 13, [(scope, "scope output"), (comparator, "comparator"), (analog, "analog input"),
                             .. hasLamp ? new[] { (lamp, "LED") } : [], (free, "not used")], text, outline);
        string state = live is null ? "no values: the analog machine is not connected"
            : live.TryGetValue("mode", out string? mode) ? "analog machine: " + mode : "";
        Label(dc, state, Width0 - 16, 12, live is null ? dim : text, 12, align: TextAlignment.Right);

        // the module's outline with its USB connector
        const double top = 78, bottom = 122;
        double left = (Width0 - (module.Top.Length - 1) * module.Pitch - 16) / 2 + 24;
        double right = left + (module.Top.Length - 1) * module.Pitch + 16;
        dc.DrawRoundedRectangle(null, new Pen(dim, 1), new Rect(left - 22, top + 8, right - left + 36, bottom - top), 5, 5);
        dc.DrawRectangle(free, outline, new Rect(left - 46, 97, 30, 26));
        Label(dc, "USB", left - 31, 103, text, 9, align: TextAlignment.Center);

        for (int row = 0; row < 2; row++)
        {
            ModulePin[] pins = row == 0 ? module.Top : module.Bottom;
            double y = row == 0 ? top : bottom;
            for (int i = 0; i < pins.Length; i++)
            {
                ModulePin pin = pins[i];
                double x = left + i * module.Pitch, cx = x + 8;
                Brush fill = pin.Use switch
                {
                    Use.Scope => scope,
                    Use.Comparator => comparator,
                    Use.Analog => analog,
                    Use.Lamp => lamp,
                    Use.Power => pcb,
                    _ => free,
                };
                dc.DrawRectangle(fill, outline, new Rect(x, y, 16, 16));
                if (pin.Use != Use.Power)
                {
                    dc.DrawEllipse(pcb, null, new Point(cx, y + 8), 3, 3);
                }

                // outward from the pin: its name, its element, the element's value; inward its physical number
                int away = row == 0 ? -1 : 1;
                double nameY = row == 0 ? y - 13 : y + 18;
                Label(dc, pin.Name, cx, nameY, pin.Use == Use.Power ? dim : text, 8, align: TextAlignment.Center);
                if (pin.Number > 0)
                {
                    Label(dc, pin.Number.ToString(), cx, row == 0 ? y + 17 : y - 12, dim, 7, align: TextAlignment.Center);
                }

                if (pin.Element is not { } element)
                {
                    continue;
                }

                // a scope output carries the element the IDE put on that channel
                string title = live is not null && live.TryGetValue(element + ".name", out string? on) ? $"{element} {on}" : element;
                Label(dc, title, cx, nameY + away * 13, text, 10, bold: true, align: TextAlignment.Center);
                if (live is not null && live.TryGetValue(element, out string? value))
                {
                    Label(dc, value, cx, nameY + away * 25 + (row == 0 ? 1 : 0), text, 8, align: TextAlignment.Center);
                }
            }
        }

        Label(dc, module.Note, 16, 190, dim, 10);
    }
}
