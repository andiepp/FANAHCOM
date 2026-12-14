using System.Buffers.Binary;
using System.Text;
using AnalogComputer.Engine;

namespace AnalogComputer.Panel;

/// <summary>
/// FANAHCOM (design 3.6): the name table the Forth cores look names up in. The IDE builds it with every
/// load and bank switch and sends it with command 0x0B; the ARM writes it into both cores' buffer NAMES.
/// 32-bit cells, little-endian: a header ("NAMS", entries, frame time as a float, load count) and eight
/// cells per element: its name packed (up to four characters, the first in the low byte), its kind
/// (<see cref="ElementKind"/>, + 0x100 for a digital potentiometer), its value slot (−1: none), its unit
/// (an integrator's or generator's; a comparator's pin; −1: none), and for a digital potentiometer the
/// engine address of its term word and the word's two halves without the coefficient; one cell spare.
/// </summary>
public static class NameTable
{
    public const uint Magic = 0x534D414E;      // "NAMS"
    public const int HeaderBytes = 16, EntryBytes = 32, MaxBytes = 8192;
    public const int DigitalFlag = 0x100;
    public const ulong CoefficientMask = 0x1FF_FFFF;

    /// <summary>The element's name as Forth packs it: up to four characters, the first in the low byte.</summary>
    public static uint Pack(string name)
    {
        var b = Encoding.ASCII.GetBytes(name);
        if (b.Length is < 1 or > 4)
            throw new PatchException($"{name}: a name Forth knows has one to four characters");
        uint x = 0;
        for (int i = 0; i < b.Length; i++)
            x |= (uint)b[i] << (8 * i);
        return x;
    }

    /// <summary>The term word of a digital potentiometer: its engine address and the word without the coefficient.</summary>
    public static (int Address, ulong Word)? DigitalWord(Table table, BoardProfile profile, string pot, int bank)
    {
        int index = Array.FindIndex(table.Terms, t => t.Potentiometers.Length == 1 && t.Potentiometers[0] == pot);
        if (index < 0)
            return null;
        // the word that changes when only this coefficient does
        var turned = table.Terms.Select(t => t.Coefficient).ToArray();
        turned[index] = turned[index] == 0 ? 1 : 0;
        var changed = profile.Coefficients(table, turned, bank);
        if (changed.Count != 1)
            return null;
        return (changed[0].Address, changed[0].Data & ~CoefficientMask);
    }

    /// <summary>What the table needs of an element, taken when the IDE compiles (the board thread builds later).</summary>
    public readonly record struct Element(string Name, ElementKind Kind, bool Digital, int Number);

    public static Element[] Snapshot(PanelDocument doc) =>
        [.. doc.Elements.Where(e => e.Name.Length <= 4).Select(e => new Element(e.Name, e.Kind, e.Digital, e.Number))];

    public static byte[] Build(PanelDocument doc, Table table, BoardProfile profile, int bank, uint loads) =>
        Build(Snapshot(doc), table, profile, bank, loads);

    public static byte[] Build(IEnumerable<Element> all, Table table, BoardProfile profile, int bank, uint loads)
    {
        var units = new Dictionary<string, int>(StringComparer.Ordinal);
        var u = profile.Units(table);
        for (int i = 0; i < table.Entries.Length; i++)
            if (table.Entries[i].Kind is OpKind.Integrator or OpKind.Generator)
                units[table.Entries[i].Name] = u[i];
        var elements = all.OrderBy(e => e.Name, StringComparer.Ordinal).ToList();
        int bytes = HeaderBytes + EntryBytes * elements.Count;
        if (bytes > MaxBytes)
            throw new PatchException($"{elements.Count} elements: the name table holds {(MaxBytes - HeaderBytes) / EntryBytes}");
        var t = new byte[bytes];
        var s = t.AsSpan();
        BinaryPrimitives.WriteUInt32LittleEndian(s, Magic);
        BinaryPrimitives.WriteInt32LittleEndian(s[4..], elements.Count);
        BinaryPrimitives.WriteSingleLittleEndian(s[8..], (float)table.Formats.FrameSeconds);
        BinaryPrimitives.WriteUInt32LittleEndian(s[12..], loads);
        for (int k = 0; k < elements.Count; k++)
        {
            var e = elements[k];
            var c = s[(HeaderBytes + EntryBytes * k)..];
            int kind = (int)e.Kind, unit = -1, address = 0;
            ulong word = 0;
            if (e.Kind == ElementKind.Potentiometer && e.Digital && DigitalWord(table, profile, e.Name, bank) is { } w)
            {
                kind |= DigitalFlag;
                (address, word) = w;
            }
            if (units.TryGetValue(e.Name, out int n))
                unit = n;
            else if (e.Kind == ElementKind.Comparator && e.Number - 1 < profile.ComparatorPins && table.HasSlot(e.Name))
                unit = e.Number - 1;      // the board maps C1..C4 onto the comparator pins
            BinaryPrimitives.WriteUInt32LittleEndian(c, Pack(e.Name));
            BinaryPrimitives.WriteInt32LittleEndian(c[4..], kind);
            BinaryPrimitives.WriteInt32LittleEndian(c[8..], table.HasSlot(e.Name) ? table.SlotOf(e.Name) : -1);
            BinaryPrimitives.WriteInt32LittleEndian(c[12..], unit);
            BinaryPrimitives.WriteInt32LittleEndian(c[16..], address);
            BinaryPrimitives.WriteUInt32LittleEndian(c[20..], (uint)word);
            BinaryPrimitives.WriteUInt32LittleEndian(c[24..], (uint)(word >> 32));
        }
        return t;
    }
}
