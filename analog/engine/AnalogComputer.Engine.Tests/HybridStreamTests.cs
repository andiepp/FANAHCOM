using System.Collections.Concurrent;
using System.Text;
using AnalogComputer.Engine;

namespace AnalogComputer.Engine.Tests;

/// <summary>FANAHCOM (design 3.5): the PC side of the shared port: answers for the link, the rest for Forth.</summary>
public class HybridStreamTests
{
    /// <summary>A serial port: what the board sends waits in a queue, Read blocks for it (or times out).</summary>
    private sealed class Port : Stream
    {
        public readonly BlockingCollection<byte[]> Incoming = new();
        public readonly List<byte> Written = [];
        public Action<byte[]>? OnWrite;
        private byte[] rest = [];

        public override int Read(byte[] buffer, int offset, int count)
        {
            if (rest.Length == 0)
            {
                if (!Incoming.TryTake(out var b, 200))
                    throw new TimeoutException();
                rest = b;
            }
            int n = Math.Min(count, rest.Length);
            rest.AsSpan(0, n).CopyTo(buffer.AsSpan(offset));
            rest = rest[n..];
            return n;
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            var b = buffer.AsSpan(offset, count).ToArray();
            lock (Written)
                Written.AddRange(b);
            OnWrite?.Invoke(b);
        }

        public override bool CanRead => true;
        public override bool CanSeek => false;
        public override bool CanWrite => true;
        public override bool CanTimeout => true;
        public override int ReadTimeout { get; set; }
        public override long Length => throw new NotSupportedException();
        public override long Position { get => 0; set => throw new NotSupportedException(); }
        public override void Flush() { }
        public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();
        public override void SetLength(long value) => throw new NotSupportedException();
        protected override void Dispose(bool disposing) => Incoming.CompleteAdding();
    }

    private static byte[] Answer(byte command, byte[] payload)
    {
        var m = new List<byte> { BoardLink.Sof, (byte)(command | 0x80), (byte)(payload.Length + 1), (byte)((payload.Length + 1) >> 8), 0 };
        m.AddRange(payload);
        ushort crc = BoardLink.Crc16(m.ToArray().AsSpan(1));
        m.Add((byte)crc);
        m.Add((byte)(crc >> 8));
        return [.. m];
    }

    private static byte[] Hello()
    {
        var p = new List<byte>();
        void Put32(uint v) { for (int k = 0; k < 4; k++) p.Add((byte)(v >> 8 * k)); }
        Put32(BoardInfo.ExpectedId); Put32(HardwareImage.HybridVersion); Put32(200_000_000); Put32(HardwareImage.HybridFirmware);
        p.AddRange([0x00, 0x10, 0xE8, 0xFD]);      // capture 4096, payload 65000
        return [.. p];
    }

    [Fact]
    public void AnswersGoToTheLinkForthsBytesToTheWindow()
    {
        var port = new Port();
        var forth = new List<byte>();
        using var hybrid = new HybridStream(port) { ReadTimeout = 3000 };
        hybrid.ForthReceived += b => { lock (forth) forth.AddRange(b.ToArray()); };
        // the board answers the hello in the middle of Forth's output: "ok", a doubled 0xA5 (Forth's own),
        // a stray 0xA5 and 'x' (not an answer: Forth's both), then the answer, then more text
        port.OnWrite = m =>
        {
            if (m.Length > 1 && m[0] == BoardLink.Sof && m[1] == BoardLink.Hello)
            {
                port.Incoming.Add([.. "ok "u8, BoardLink.Sof, BoardLink.Sof, BoardLink.Sof, (byte)'x']);
                var a = Answer(BoardLink.Hello, Hello());
                port.Incoming.Add(a[..7]);         // split across reads, as a serial port does
                port.Incoming.Add([.. a[7..], .. " 3 ok"u8]);
            }
        };
        var link = new BoardLink(hybrid);
        var info = link.Connect();
        Assert.True(info.IsHybrid);
        Assert.Equal(65000, info.MaxPayload);
        var until = DateTime.UtcNow.AddSeconds(3);
        string Text() { lock (forth) return Encoding.Latin1.GetString([.. forth]); }
        while (!Text().EndsWith(" 3 ok", StringComparison.Ordinal) && DateTime.UtcNow < until)
            Thread.Sleep(10);
        Assert.Equal("ok ¥¥x 3 ok", Text());
        // Forth's writes and the link's go out whole
        hybrid.WriteForth("1 2 + .\r"u8);
        lock (port.Written)
            Assert.EndsWith("1 2 + .\r", Encoding.Latin1.GetString([.. port.Written]), StringComparison.Ordinal);
    }

    [Fact]
    public void ALinkWithoutAnAnswerTimesOutAndClosingTellsTheWindow()
    {
        var port = new Port();
        var hybrid = new HybridStream(port) { ReadTimeout = 300 };
        Exception? fault = null;
        hybrid.Faulted += e => fault = e;
        Assert.Throws<TimeoutException>(() => new BoardLink(hybrid).Connect());
        hybrid.Dispose();
        Assert.NotNull(fault);
    }
}
