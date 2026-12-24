using System.Net;
using System.Net.Sockets;
using AnalogComputer.Engine;

namespace AnalogComputer.Engine.Tests;

public class BoardSocketTests
{
    private static (Socket Board, BoardSocket Pc) Pair()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        var pc = BoardSocket.Open($"wifi:127.0.0.1:{((IPEndPoint)listener.LocalEndpoint).Port}");
        return (listener.AcceptSocket(), pc);
    }

    [Theory]
    [InlineData("wifi:192.168.0.20", "192.168.0.20", BoardSocket.Port)]
    [InlineData("fanahcom-pico.local", "fanahcom-pico.local", BoardSocket.Port)]
    [InlineData(" 10.0.0.7:5000 ", "10.0.0.7", 5000)]
    public void AnAddressIsAHostAndAPort(string address, string host, int port) => Assert.Equal((host, port), BoardSocket.Parse(address));

    [Theory]
    [InlineData("")]
    [InlineData("wifi:")]
    [InlineData("10.0.0.7:x")]
    [InlineData("10.0.0.7:70000")]
    [InlineData("a b")]
    public void OthersAreRefused(string address) => Assert.Null(BoardSocket.Parse(address));

    [Fact]
    public void ASerialPortIsNoNetworkAddress()
    {
        Assert.False(BoardSocket.Is("COM20"));
        Assert.True(BoardSocket.Is("wifi:pico"));
    }

    [Fact]
    public void AReadTimesOutAndTheConnectionLivesOn()
    {
        var (board, pc) = Pair();
        using (board)
        using (pc)
        {
            pc.ReadTimeout = 50;
            var b = new byte[4];
            Assert.Throws<TimeoutException>(() => pc.Read(b, 0, 4));
            board.Send([1, 2, 3]);
            Assert.Equal(3, pc.Read(b, 0, 4));
            pc.Write([9], 0, 1);
            Assert.Equal(1, board.Receive(b));
            Assert.Equal(9, b[0]);
        }
    }

    [Fact]
    public void ABoardThatClosesEndsTheStream()
    {
        var (board, pc) = Pair();
        using (pc)
        {
            pc.ReadTimeout = 2000;
            board.Shutdown(SocketShutdown.Both);
            board.Dispose();
            Assert.Equal(0, pc.Read(new byte[4], 0, 4));
        }
    }

    [Fact]
    public void NoBoardIsABoardException()
    {
        int free;
        using (var l = new TcpListener(IPAddress.Loopback, 0))
        {
            l.Start();
            free = ((IPEndPoint)l.LocalEndpoint).Port;
        }
        Assert.Throws<BoardException>(() => BoardSocket.Open($"127.0.0.1:{free}", 3000));
    }

    [Theory]
    [InlineData("home", "12345678", true)]
    [InlineData("home", "", true)]
    [InlineData("", "12345678", false)]
    [InlineData("home", "1234567", false)]
    [InlineData("home", "pässword1", false)]
    [InlineData("a network name of more than 32 characters", "12345678", false)]
    public void TheIdeChecksANetworkBeforeTheBoardDoes(string network, string password, bool good) =>
        Assert.Equal(good, BoardLink.WifiProblem(network, password) is null);

    [Theory]
    [InlineData(3, 0x00040003u, true)]
    [InlineData(3, 0x00040002u, false)]
    [InlineData(2, 0x00040003u, false)]
    [InlineData(0, 0x00040003u, false)]
    public void OnlyThePicoHasWifi(int profile, uint firmware, bool wifi) =>
        Assert.Equal(wifi, new BoardInfo(BoardInfo.ExpectedId, 0x20001, 150_000_000, firmware, 1024, 8192, profile).HasWifi);
}
