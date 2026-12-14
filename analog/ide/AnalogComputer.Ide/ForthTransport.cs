using AnalogComputer.Engine;
using ZynqForth.Protocol;

namespace AnalogComputer.Ide;

/// <summary>
/// FANAHCOM (design D6): the Forth window's byte stream over the IDE's port. The board's Forth bytes come
/// from the port's splitter (<see cref="HybridStream"/>); the window's bytes go out whole beside the IDE's
/// messages. Closing the window detaches it; the port stays the IDE's.
/// </summary>
public sealed class ForthTransport(Func<HybridStream?> port, string name) : IByteTransport
{
    private HybridStream? attached;

    public event Action<ReadOnlyMemory<byte>>? Received;
    public event Action<Exception>? Faulted;

    public string Name => name;

    public void Open()
    {
        attached = port() ?? throw new InvalidOperationException("the IDE is not connected to a FANAHCOM board");
        attached.ForthReceived += OnReceived;
        attached.Faulted += OnFaulted;
    }

    public void Write(ReadOnlySpan<byte> bytes) =>
        (attached ?? throw new InvalidOperationException("not open")).WriteForth(bytes);

    private void OnReceived(ReadOnlyMemory<byte> b) => Received?.Invoke(b);

    private void OnFaulted(Exception e) => Faulted?.Invoke(e);

    public void Dispose()
    {
        if (attached is { } a)
        {
            a.ForthReceived -= OnReceived;
            a.Faulted -= OnFaulted;
            attached = null;
        }
    }
}
