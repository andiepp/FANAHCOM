using System.Globalization;
using System.Net;
using System.Net.Sockets;

namespace AnalogComputer.Engine;

/// <summary>
/// A board over the network (the Pico 2 W's WiFi, design/pico2w-results.md): one TCP connection that carries the
/// bytes of the serial port. Its reads end with a <see cref="TimeoutException"/> as a serial port's do, and the
/// connection lives on after one (a socket's own read timeout would leave it unusable).
/// </summary>
public sealed class BoardSocket : Stream
{
    public const string Prefix = "wifi:";
    public const int Port = 47200;                       // WIFI_PORT in mcu/pico2w/fanahcom/fanahcom.h
    public const string BoardName = "fanahcom-pico.local";

    private readonly Socket socket;

    public BoardSocket(Socket socket) => this.socket = socket;

    /// <summary>The port's name means a network address ("wifi:192.168.0.20", "wifi:name:port").</summary>
    public static bool Is(string port) => port.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase);

    /// <summary>The host and the TCP port in an address; null when it is none.</summary>
    public static (string Host, int Port)? Parse(string address)
    {
        string a = (Is(address) ? address[Prefix.Length..] : address).Trim();
        int port = Port;
        int colon = a.IndexOf(':');
        if (colon >= 0)
        {
            if (!int.TryParse(a[(colon + 1)..], NumberStyles.None, CultureInfo.InvariantCulture, out port) || port is < 1 or > 65535)
                return null;
            a = a[..colon];
        }
        return Uri.CheckHostName(a) is UriHostNameType.IPv4 or UriHostNameType.Dns ? (a, port) : null;
    }

    public static BoardSocket Open(string address, int timeout = 5000)
    {
        var (host, port) = Parse(address) ?? throw new BoardException($"\"{address}\" is no network address");
        var s = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp) { NoDelay = true, SendTimeout = timeout };
        using var stop = new CancellationTokenSource(timeout);
        try
        {
            IPAddress[] known;
            try { known = Dns.GetHostAddressesAsync(host, AddressFamily.InterNetwork, stop.Token).GetAwaiter().GetResult(); }
            catch (SocketException) { known = []; }      // Windows has several codes for it, for .local names "invalid argument"
            if (known.Length == 0)
                throw new SocketException((int)SocketError.HostNotFound);
            s.ConnectAsync(known[0], port, stop.Token).AsTask().GetAwaiter().GetResult();
            return new BoardSocket(s);
        }
        catch (OperationCanceledException)
        {
            s.Dispose();
            throw new BoardException($"nothing at {host} answers");
        }
        catch (SocketException ex)
        {
            s.Dispose();
            throw new BoardException(ex.SocketErrorCode switch
            {
                SocketError.HostNotFound => $"the name {host} is unknown in this network",
                SocketError.ConnectionRefused => $"{host} answers, but not as a board",
                _ => ex.Message,
            });
        }
    }

    public override int Read(byte[] buffer, int offset, int count)
    {
        try
        {
            if (!socket.Poll(ReadTimeout == Timeout.Infinite ? -1 : ReadTimeout * 1000, SelectMode.SelectRead))
                throw new TimeoutException("the board did not answer");
            return socket.Receive(buffer, offset, count, SocketFlags.None);
        }
        catch (SocketException ex)
        {
            throw new IOException(ex.Message, ex);
        }
    }

    public override void Write(byte[] buffer, int offset, int count)
    {
        try
        {
            while (count > 0)
            {
                int n = socket.Send(buffer, offset, count, SocketFlags.None);
                offset += n;
                count -= n;
            }
        }
        catch (SocketException ex)
        {
            throw new IOException(ex.Message, ex);
        }
    }

    public override int ReadTimeout { get; set; } = Timeout.Infinite;
    public override int WriteTimeout { get => socket.SendTimeout; set => socket.SendTimeout = value; }
    public override bool CanRead => true;
    public override bool CanWrite => true;
    public override bool CanSeek => false;
    public override bool CanTimeout => true;
    public override void Flush() { }
    public override long Length => throw new NotSupportedException();
    public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
    public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();
    public override void SetLength(long value) => throw new NotSupportedException();

    protected override void Dispose(bool disposing)
    {
        if (disposing)
            socket.Dispose();
        base.Dispose(disposing);
    }
}

public enum WifiState { None = 0, Connecting = 1, Connected = 2, NotFound = 3, Refused = 4 }

/// <summary>The board's WiFi (command 0x0C, status): the network it keeps, never its password.</summary>
public sealed record WifiStatus(WifiState State, int Dbm, string Address, int Port, string Network)
{
    public string Text => State switch
    {
        WifiState.None => "The board has no network stored; its radio is off.",
        WifiState.Connecting => $"The board is connecting to \"{Network}\" …",
        WifiState.Connected => $"The board is in \"{Network}\" at {Address} ({Dbm} dBm).",
        WifiState.NotFound => $"The board does not find \"{Network}\" (it receives 2.4 GHz only) and keeps trying.",
        _ => $"\"{Network}\" refused the board: probably a wrong password. It keeps trying.",
    };
}
