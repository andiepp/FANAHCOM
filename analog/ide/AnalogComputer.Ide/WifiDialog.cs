using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Threading;
using AnalogComputer.Engine;
using AnalogComputer.Panel;

namespace AnalogComputer.Ide;

/// <summary>
/// Board → WiFi (design/pico2w-results.md): the network a Pico 2 W joins, set over its USB cable, and the address
/// under which the IDE reaches it without one. The password goes to the board and nowhere else.
/// </summary>
public sealed class WifiDialog : Window
{
    private readonly Board? board;
    private readonly TextBlock state = new() { TextWrapping = TextWrapping.Wrap, Width = 330, Margin = new Thickness(0, 0, 0, 8) };
    private readonly TextBox network = new() { Width = 200, MaxLength = 32, Margin = new Thickness(0, 3, 0, 3), FontSize = 13 };
    private readonly PasswordBox password = new() { Width = 200, MaxLength = 63, Margin = new Thickness(0, 3, 0, 3), FontSize = 13 };
    private readonly TextBox address = new() { Width = 200, Margin = new Thickness(0, 3, 0, 3), FontSize = 13 };
    private readonly DispatcherTimer timer = new() { Interval = TimeSpan.FromSeconds(1) };
    private bool asking, touched;

    /// <summary>The address to connect to, when the user chose Connect.</summary>
    public string? Address { get; private set; }

    private static string LastFile => DataFolder.File("wifi-board.txt");

    /// <summary>The address used last; the board's name in the network before that.</summary>
    public static string LastAddress
    {
        get
        {
            try { return File.ReadAllText(LastFile).Trim() is { Length: > 0 } a && BoardSocket.Parse(a) is not null ? a : BoardSocket.BoardName; }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return BoardSocket.BoardName; }
        }
        set
        {
            try { File.WriteAllText(LastFile, value); }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
    }

    public WifiDialog(Board? board)
    {
        // the network can be set over the cable only
        this.board = board is { Info.HasWifi: true } && !BoardSocket.Is(board.Port) ? board : null;
        Title = "WiFi of the Pico 2 W";
        SizeToContent = SizeToContent.WidthAndHeight;
        ResizeMode = ResizeMode.NoResize;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        ShowInTaskbar = false;
        address.Text = LastAddress;
        address.TextChanged += (_, _) => touched |= address.IsKeyboardFocused;

        var all = new StackPanel { Margin = new Thickness(14) };
        all.Children.Add(Head("1  The board's network (over USB)"));
        state.Text = this.board is null ? "Connect the Pico 2 W by its USB cable (firmware 4.3 or later) to set its network." : "asking the board …";
        all.Children.Add(state);
        all.Children.Add(Row("Network", network));
        all.Children.Add(Row("Password", password));
        var save = new Button { Content = "_Save on the board", Padding = new Thickness(10, 3, 10, 3) };
        var forget = new Button { Content = "_Forget the network", Padding = new Thickness(10, 3, 10, 3), Margin = new Thickness(8, 0, 0, 0) };
        save.Click += (_, _) => Save();
        // Enter in these two fields saves the network; Connect is the dialog's default button only elsewhere
        KeyEventHandler enter = (_, e) =>
        {
            if (e.Key != Key.Enter)
                return;
            e.Handled = true;
            Save();
        };
        network.KeyDown += enter;
        password.KeyDown += enter;
        forget.Click += (_, _) => Ask(b => b.ForgetWifiAsync());
        all.Children.Add(new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 6, 0, 6), Children = { save, forget } });
        all.Children.Add(new TextBlock
        {
            Text = "The board keeps the password unencrypted in its flash; whoever holds the board could read it. Everyone in this " +
                   "network can use the board, one PC at a time.",
            TextWrapping = TextWrapping.Wrap, Width = 330, Opacity = 0.7, HorizontalAlignment = HorizontalAlignment.Left,
        });
        network.IsEnabled = password.IsEnabled = save.IsEnabled = forget.IsEnabled = this.board is not null;

        all.Children.Add(Head("2  The board over WiFi"));
        all.Children.Add(Row("Address", address));
        var connect = new Button { Content = "_Connect", Padding = new Thickness(10, 3, 10, 3), IsDefault = true };
        var close = new Button { Content = "Close", Padding = new Thickness(10, 3, 10, 3), IsCancel = true, Margin = new Thickness(8, 0, 0, 0) };
        connect.Click += (_, _) =>
        {
            if (BoardSocket.Parse(address.Text) is null)
            {
                state.Text = $"\"{address.Text}\" is no address: such as 192.168.0.20 or {BoardSocket.BoardName}.";
                return;
            }
            LastAddress = Address = address.Text.Trim();
            DialogResult = true;
        };
        all.Children.Add(new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(0, 6, 0, 0), Children = { connect, close } });
        Content = all;

        timer.Tick += (_, _) => Ask(null);
        Closed += (_, _) => timer.Stop();
        if (this.board is not null)
        {
            timer.Start();
            Ask(null);
        }
    }

    private static TextBlock Head(string text) => new() { Text = text, FontWeight = FontWeights.SemiBold, Margin = new Thickness(0, 10, 0, 6) };

    private static StackPanel Row(string label, FrameworkElement field) => new()
    {
        Orientation = Orientation.Horizontal,
        Children = { new TextBlock { Text = label, Width = 80, VerticalAlignment = VerticalAlignment.Center }, field },
    };

    private void Save()
    {
        string name = network.Text, secret = password.Password;
        if (BoardLink.WifiProblem(name, secret) is { } problem)
        {
            timer.Stop();                          // the hint stays until the next try
            state.Text = problem;
            return;
        }
        password.Clear();
        timer.Start();
        Ask(b => b.SetWifiAsync(name, secret));
    }

    // an order for the board, if any, then its state; one at a time
    private async void Ask(Func<Board, Task<bool>>? order)
    {
        if (board is null || (asking && order is null))
            return;
        asking = true;
        try
        {
            if (order is not null)
                await order(board);
            var s = await board.ReadWifiAsync();
            state.Text = s.Text;
            if (network.Text.Length == 0 && !network.IsKeyboardFocused)
                network.Text = s.Network;
            if (s.State == WifiState.Connected && !touched)
                address.Text = s.Address;
        }
        catch (Exception ex)
        {
            timer.Stop();
            state.Text = $"The board does not answer: {ex.Message}";
        }
        finally
        {
            asking = false;
        }
    }
}
