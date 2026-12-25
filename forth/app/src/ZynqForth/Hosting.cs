using System.IO;
using System.Windows;
using ZynqForth.Protocol;
using ZynqForth.Themes;
using ZynqForth.ViewModels;
using ZynqForth.Views;

namespace ZynqForth;

/// <summary>
/// FANAHCOM (its design D6): the Forth window opened from the analog computer's IDE, which owns the
/// board's serial port and gives the Forth cores' bytes through a transport. The window keeps its own
/// skin and styles (they never reach the IDE's windows) and its own preferences.
/// </summary>
public static class Hosting
{
    /// <summary>The host's manual: the hosted window's Manual button and F1 open it instead of the built-in one.</summary>
    public static string? ManualPath { get; set; }

    /// <summary>The analog machine's live values for the board view of a microcontroller board (BoardView.Machine),
    /// asked on the UI thread while the board is shown; null from it: no values now.</summary>
    public static Func<IReadOnlyDictionary<string, string>?>? MachinePins { get; set; }

    /// <summary>The window's preferences, in the host's folder (AppFolder.Path, which the host sets).</summary>
    public static string PreferencesPath => Path.Combine(AppFolder.Path, "forth-preferences.txt");

    /// <summary>Opens the window on the host's transport and connects at once.</summary>
    public static Window Open(Func<IByteTransport> transport, string label) => Create(transport, label, show: true);

    /// <summary>The window, shown and connecting, or (for a host's self-test) only made.</summary>
    public static Window Create(Func<IByteTransport> transport, string label, bool show)
    {
        EnsureSkin();
        var viewModel = new MainViewModel(Preferences.Load(PreferencesPath), transport, label);
        Skins.Apply(Skins.Host!, viewModel.SelectedSkin);
        var window = new MainWindow(viewModel);
        if (show)
        {
            window.Show();
            _ = viewModel.ToggleConnectionAsync();
        }

        return window;
    }

    /// <summary>The board view of a board (BoardVersion's names) as a picture, with the analog machine's values or
    /// without: for a host's documentation and checks.</summary>
    public static void RenderBoard(string model, IReadOnlyDictionary<string, string>? machine, string pngPath)
    {
        EnsureSkin();
        var view = new Controls.BoardView { Model = model, Machine = machine };
        var frame = new System.Windows.Controls.Border { Resources = Skins.Host, Child = view, Padding = new Thickness(4) };
        frame.SetResourceReference(System.Windows.Controls.Border.BackgroundProperty, "Zf.BoardBackground");
        frame.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity));
        frame.Arrange(new Rect(frame.DesiredSize));
        frame.UpdateLayout();
        var bitmap = new System.Windows.Media.Imaging.RenderTargetBitmap(
            (int)Math.Ceiling(frame.ActualWidth * 2), (int)Math.Ceiling(frame.ActualHeight * 2), 192, 192,
            System.Windows.Media.PixelFormats.Pbgra32);
        bitmap.Render(frame);
        var encoder = new System.Windows.Media.Imaging.PngBitmapEncoder();
        encoder.Frames.Add(System.Windows.Media.Imaging.BitmapFrame.Create(bitmap));
        using FileStream file = File.Create(pngPath);
        encoder.Save(file);
    }

    private static void EnsureSkin()
    {
        if (Skins.Host is null)
        {
            var resources = new ResourceDictionary();
            resources.MergedDictionaries.Add(Dictionary("IdeDark.xaml"));
            resources.MergedDictionaries.Add(Dictionary("Styles.xaml"));
            resources.Add("VisibleWhen", new System.Windows.Controls.BooleanToVisibilityConverter());
            resources.Add("Not", new NotConverter());
            resources.Add("NonZero", new NonZeroToVisibleConverter());
            resources.Add("NonEmpty", new NonEmptyToVisibleConverter());
            Skins.Host = resources;
        }
    }

    private static ResourceDictionary Dictionary(string file) =>
        new() { Source = new Uri($"pack://application:,,,/ZynqDualForth32;component/Themes/{file}", UriKind.Absolute) };
}
