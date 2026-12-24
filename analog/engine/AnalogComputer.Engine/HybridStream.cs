namespace AnalogComputer.Engine;

/// <summary>
/// FANAHCOM (design 3.5): the one serial port that carries both the analog machine's messages and the
/// Forth cores' bytes. A reader thread splits what the board sends: 0xA5 with an answer's command
/// (0x81 .. 0x8C) starts an answer, which <see cref="BoardLink"/> reads through this stream; 0xA5 0xA5 is
/// one 0xA5 of Forth's; every other byte is Forth's and goes to <see cref="ForthReceived"/>. Writes from
/// both sides go out whole, one at a time, so a message and a Forth frame never mix.
/// </summary>
public sealed class HybridStream : Stream
{
    public const byte FirstAnswer = 0x81, LastAnswer = 0x80 | 0x0C;

    private readonly Stream inner;
    private readonly Lock writeLock = new();
    private readonly Queue<byte> answers = new();
    private readonly Thread reader;
    private volatile bool closed;
    private Exception? failure;
    private int readTimeout = Timeout.Infinite;

    public HybridStream(Stream inner)
    {
        this.inner = inner;
        reader = new Thread(Read) { IsBackground = true, Name = "FANAHCOM port" };
        reader.Start();
    }

    /// <summary>Forth's bytes, on the reader thread, as they come.</summary>
    public event Action<ReadOnlyMemory<byte>>? ForthReceived;

    /// <summary>The port failed (or was closed): on the reader thread.</summary>
    public event Action<Exception>? Faulted;

    /// <summary>Forth's bytes to the board, whole: they never land inside a message of the IDE's.</summary>
    public void WriteForth(ReadOnlySpan<byte> bytes)
    {
        lock (writeLock)
        {
            inner.Write(bytes);
            inner.Flush();
        }
    }

    // ---- the splitter ------------------------------------------------------------------------------

    private enum State { Forth, Sof, Answer }

    private void Read()
    {
        var buffer = new byte[4096];
        var forth = new List<byte>(4096);
        var answer = new List<byte>(256);
        var state = State.Forth;
        int need = 0;
        try
        {
            while (!closed)
            {
                int n;
                try
                {
                    n = inner.Read(buffer, 0, buffer.Length);
                }
                catch (TimeoutException)
                {
                    continue;
                }
                if (n <= 0)
                    throw new IOException("the board closed the connection");
                for (int i = 0; i < n; i++)
                {
                    byte b = buffer[i];
                    switch (state)
                    {
                        case State.Forth:
                            if (b == BoardLink.Sof)
                                state = State.Sof;
                            else
                                forth.Add(b);
                            break;
                        case State.Sof:
                            if (b == BoardLink.Sof)
                            {
                                forth.Add(b);           // Forth's own 0xA5, doubled by the board
                                state = State.Forth;
                            }
                            else if (b is >= FirstAnswer and <= LastAnswer)
                            {
                                answer.Clear();
                                answer.Add(BoardLink.Sof);
                                answer.Add(b);
                                need = 2;               // the length first
                                state = State.Answer;
                            }
                            else
                            {
                                forth.Add(BoardLink.Sof);    // not the board's: both bytes as they came
                                forth.Add(b);
                                state = State.Forth;
                            }
                            break;
                        case State.Answer:
                            answer.Add(b);
                            if (--need > 0)
                                break;
                            if (answer.Count == 4)
                            {
                                need = (answer[2] | answer[3] << 8) + 2;   // payload and CRC
                                break;
                            }
                            lock (answers)
                            {
                                foreach (byte x in answer)
                                    answers.Enqueue(x);
                                Monitor.PulseAll(answers);
                            }
                            state = State.Forth;
                            break;
                    }
                }
                if (forth.Count > 0)
                {
                    ForthReceived?.Invoke(forth.ToArray());
                    forth.Clear();
                }
            }
        }
        catch (Exception ex) when (ex is IOException or ObjectDisposedException or InvalidOperationException or UnauthorizedAccessException
                                       or OperationCanceledException)
        {
            lock (answers)
            {
                failure = ex;
                Monitor.PulseAll(answers);
            }
            if (!closed)
                Faulted?.Invoke(ex);
        }
    }

    // ---- the stream BoardLink sees: answers only ---------------------------------------------------

    public override int Read(byte[] buffer, int offset, int count)
    {
        lock (answers)
        {
            var until = readTimeout == Timeout.Infinite ? DateTime.MaxValue : DateTime.UtcNow.AddMilliseconds(readTimeout);
            while (answers.Count == 0)
            {
                if (failure is not null || closed)
                    return 0;
                var left = until == DateTime.MaxValue ? Timeout.InfiniteTimeSpan : until - DateTime.UtcNow;
                if (left != Timeout.InfiniteTimeSpan && left <= TimeSpan.Zero)
                    throw new TimeoutException("the board did not answer");
                Monitor.Wait(answers, left);
            }
            int n = 0;
            while (n < count && answers.Count > 0)
                buffer[offset + n++] = answers.Dequeue();
            return n;
        }
    }

    public override void Write(byte[] buffer, int offset, int count)
    {
        lock (writeLock)
            inner.Write(buffer, offset, count);
    }

    public override void Flush()
    {
        lock (writeLock)
            inner.Flush();
    }

    public override bool CanRead => true;
    public override bool CanWrite => true;
    public override bool CanSeek => false;
    public override bool CanTimeout => true;

    public override int ReadTimeout
    {
        get => readTimeout;
        set => readTimeout = value;
    }

    public override int WriteTimeout
    {
        get => inner.CanTimeout ? inner.WriteTimeout : Timeout.Infinite;
        set { if (inner.CanTimeout) inner.WriteTimeout = value; }
    }

    public override long Length => throw new NotSupportedException();
    public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
    public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();
    public override void SetLength(long value) => throw new NotSupportedException();

    protected override void Dispose(bool disposing)
    {
        if (disposing && !closed)
        {
            closed = true;
            inner.Dispose();             // ends the reader's Read
            lock (answers)
                Monitor.PulseAll(answers);
            Faulted?.Invoke(new IOException("the IDE closed the board's port"));
        }
        base.Dispose(disposing);
    }
}
