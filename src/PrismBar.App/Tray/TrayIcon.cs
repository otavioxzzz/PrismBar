using System.ComponentModel;
using System.Globalization;
using System.Runtime.InteropServices;

namespace PrismBar.App.Tray;

/// <summary>
/// Win32 system tray icon for the single WinUI 3 application. Uses a hidden
/// top-level window so it also receives the "TaskbarCreated" broadcast after an
/// explorer.exe restart. No WinForms dependency is required.
/// </summary>
internal sealed class TrayIcon : IDisposable
{
    private const uint WmNull = 0x0000;
    private const uint WmClose = 0x0010;
    private const uint WmTrayIcon = 0x8000 + 1;
    private const uint WmLButtonDblClk = 0x0203;
    private const uint WmRButtonUp = 0x0205;
    private const uint WmContextMenu = 0x007B;

    private const uint NimAdd = 0x0000;
    private const uint NimDelete = 0x0002;
    private const uint NifMessage = 0x0001;
    private const uint NifIcon = 0x0002;
    private const uint NifTip = 0x0004;

    private const uint ImageIcon = 1;
    private const uint LrLoadFromFile = 0x0010;
    private const int SmCxSmIcon = 49;
    private const int SmCySmIcon = 50;
    private const int IdiApplication = 32512;

    private const uint MfString = 0x0000;
    private const uint MfSeparator = 0x0800;
    private const uint TpmRightButton = 0x0002;
    private const uint TpmNonNotify = 0x0080;
    private const uint TpmReturnCmd = 0x0100;

    private const int CommandOpen = 1;
    private const int CommandRestore = 2;
    private const int CommandExit = 3;

    private readonly WndProc _wndProc;
    private readonly IntPtr _instance;
    private readonly string _className;
    private readonly IntPtr _hwnd;
    private readonly IntPtr _icon;
    private readonly bool _ownsIcon;
    private readonly uint _taskbarCreatedMessage;
    private readonly string _tooltip;
    private bool _iconAdded;
    private bool _disposed;

    public TrayIcon(string tooltip, string? iconPath = null)
    {
        _tooltip = tooltip ?? throw new ArgumentNullException(nameof(tooltip));
        _wndProc = WindowProc;
        _taskbarCreatedMessage = RegisterWindowMessageW("TaskbarCreated");
        _instance = GetModuleHandleW(null);
        _className = "PrismBar.TrayWindow." + Environment.ProcessId.ToString(CultureInfo.InvariantCulture);

        var windowClass = new WndClassExW
        {
            cbSize = (uint)Marshal.SizeOf<WndClassExW>(),
            lpfnWndProc = Marshal.GetFunctionPointerForDelegate(_wndProc),
            hInstance = _instance,
            hCursor = LoadCursorW(IntPtr.Zero, (IntPtr)32512),
            lpszClassName = _className,
        };

        if (RegisterClassExW(ref windowClass) == 0)
        {
            throw new Win32Exception(Marshal.GetLastWin32Error(), "RegisterClassExW failed.");
        }

        _hwnd = CreateWindowExW(
            0,
            _className,
            "PrismBar Tray",
            0,
            0,
            0,
            0,
            0,
            IntPtr.Zero,
            IntPtr.Zero,
            _instance,
            IntPtr.Zero);
        if (_hwnd == IntPtr.Zero)
        {
            var error = Marshal.GetLastWin32Error();
            _ = UnregisterClassW(_className, _instance);
            throw new Win32Exception(error, "CreateWindowExW failed for the tray window.");
        }

        var loadedIcon = IntPtr.Zero;
        if (!string.IsNullOrWhiteSpace(iconPath) && File.Exists(iconPath))
        {
            loadedIcon = LoadImageW(
                IntPtr.Zero,
                iconPath,
                ImageIcon,
                GetSystemMetrics(SmCxSmIcon),
                GetSystemMetrics(SmCySmIcon),
                LrLoadFromFile);
        }

        if (loadedIcon != IntPtr.Zero)
        {
            _icon = loadedIcon;
            _ownsIcon = true;
        }
        else
        {
            _icon = LoadIconW(IntPtr.Zero, (IntPtr)IdiApplication);
            _ownsIcon = false;
        }

        if (_icon == IntPtr.Zero)
        {
            var error = Marshal.GetLastWin32Error();
            _ = DestroyWindow(_hwnd);
            _ = UnregisterClassW(_className, _instance);
            throw new Win32Exception(error, "Unable to load a tray icon.");
        }

        try
        {
            AddIcon();
        }
        catch
        {
            _ = DestroyWindow(_hwnd);
            _ = UnregisterClassW(_className, _instance);
            if (_ownsIcon)
            {
                _ = DestroyIcon(_icon);
            }
            throw;
        }
    }

    public event EventHandler? OpenRequested;

    public event EventHandler? RestoreRequested;

    public event EventHandler? ExitRequested;

    /// <summary>Raised after Explorer broadcasts TaskbarCreated (for example after a restart).</summary>
    public event EventHandler? TaskbarCreated;

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;

        if (_iconAdded)
        {
            var data = CreateNotifyIconData();
            _ = Shell_NotifyIconW(NimDelete, ref data);
            _iconAdded = false;
        }

        if (_hwnd != IntPtr.Zero)
        {
            _ = DestroyWindow(_hwnd);
        }

        if (_ownsIcon && _icon != IntPtr.Zero)
        {
            _ = DestroyIcon(_icon);
        }

        _ = UnregisterClassW(_className, _instance);
        GC.KeepAlive(_wndProc);
    }

    private NotifyIconDataW CreateNotifyIconData()
    {
        return new NotifyIconDataW
        {
            cbSize = (uint)Marshal.SizeOf<NotifyIconDataW>(),
            hWnd = _hwnd,
            uID = 1,
            szTip = _tooltip,
            szInfo = string.Empty,
            szInfoTitle = string.Empty,
        };
    }

    private void AddIcon()
    {
        var data = CreateNotifyIconData();
        data.uFlags = NifMessage | NifIcon | NifTip;
        data.uCallbackMessage = WmTrayIcon;
        data.hIcon = _icon;

        if (!Shell_NotifyIconW(NimAdd, ref data))
        {
            var error = Marshal.GetLastWin32Error();
            throw new Win32Exception(error, "Shell_NotifyIconW(NIM_ADD) failed.");
        }

        _iconAdded = true;
    }

    private IntPtr WindowProc(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam)
    {
        try
        {
            if (message == _taskbarCreatedMessage && _taskbarCreatedMessage != 0)
            {
                _iconAdded = false;
                try
                {
                    AddIcon();
                }
                catch (Win32Exception)
                {
                    // Explorer may still be starting; a later TaskbarCreated or click can recover.
                }
                TaskbarCreated?.Invoke(this, EventArgs.Empty);
                return IntPtr.Zero;
            }

            if (message == WmClose)
            {
                // Allows the installer/updater (and Restart Manager) to request a
                // graceful exit so AppHost.Shutdown restores the taskbar.
                ExitRequested?.Invoke(this, EventArgs.Empty);
                return IntPtr.Zero;
            }

            if (message == WmTrayIcon)
            {
                var mouseMessage = (uint)(lParam.ToInt64() & 0xFFFF);
                if (mouseMessage == WmLButtonDblClk)
                {
                    OpenRequested?.Invoke(this, EventArgs.Empty);
                }
                else if (mouseMessage == WmRButtonUp || mouseMessage == WmContextMenu)
                {
                    ShowContextMenu(hwnd);
                }
                return IntPtr.Zero;
            }

            return DefWindowProcW(hwnd, message, wParam, lParam);
        }
        catch
        {
            // Never allow a managed exception to unwind through a native WndProc.
            return IntPtr.Zero;
        }
    }

    private void ShowContextMenu(IntPtr hwnd)
    {
        var menu = CreatePopupMenu();
        if (menu == IntPtr.Zero)
        {
            return;
        }

        try
        {
            _ = AppendMenuW(menu, MfString, (nuint)CommandOpen, "Abrir configurações");
            _ = AppendMenuW(menu, MfSeparator, 0, null);
            _ = AppendMenuW(menu, MfString, (nuint)CommandRestore, "Restaurar taskbar");
            _ = AppendMenuW(menu, MfSeparator, 0, null);
            _ = AppendMenuW(menu, MfString, (nuint)CommandExit, "Sair");

            _ = GetCursorPos(out var point);
            _ = SetForegroundWindow(hwnd);
            var command = TrackPopupMenuEx(
                menu,
                TpmRightButton | TpmNonNotify | TpmReturnCmd,
                point.X,
                point.Y,
                hwnd,
                IntPtr.Zero);
            _ = PostMessageW(hwnd, WmNull, IntPtr.Zero, IntPtr.Zero);

            switch (command)
            {
                case CommandOpen:
                    OpenRequested?.Invoke(this, EventArgs.Empty);
                    break;
                case CommandRestore:
                    RestoreRequested?.Invoke(this, EventArgs.Empty);
                    break;
                case CommandExit:
                    ExitRequested?.Invoke(this, EventArgs.Empty);
                    break;
            }
        }
        finally
        {
            _ = DestroyMenu(menu);
        }
    }

    // Full Vista+ NOTIFYICONDATAW layout. Shell_NotifyIconW validates cbSize against
    // a known structure version, so the trailing fields must be present even when unused.
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct NotifyIconDataW
    {
        public uint cbSize;
        public IntPtr hWnd;
        public uint uID;
        public uint uFlags;
        public uint uCallbackMessage;
        public IntPtr hIcon;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string szTip;

        public uint dwState;
        public uint dwStateMask;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)]
        public string szInfo;

        public uint uVersion;

        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 64)]
        public string szInfoTitle;

        public uint dwInfoFlags;
        public Guid guidItem;
        public IntPtr hBalloonIcon;
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct WndClassExW
    {
        public uint cbSize;
        public uint style;
        public IntPtr lpfnWndProc;
        public int cbClsExtra;
        public int cbWndExtra;
        public IntPtr hInstance;
        public IntPtr hIcon;
        public IntPtr hCursor;
        public IntPtr hbrBackground;

        [MarshalAs(UnmanagedType.LPWStr)]
        public string? lpszMenuName;

        [MarshalAs(UnmanagedType.LPWStr)]
        public string lpszClassName;

        public IntPtr hIconSm;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Point
    {
        public int X;
        public int Y;
    }

    private delegate IntPtr WndProc(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern ushort RegisterClassExW(ref WndClassExW windowClass);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool UnregisterClassW(string className, IntPtr instance);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr CreateWindowExW(
        uint exStyle,
        string className,
        string windowName,
        uint style,
        int x,
        int y,
        int width,
        int height,
        IntPtr parent,
        IntPtr menu,
        IntPtr instance,
        IntPtr parameter);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr DefWindowProcW(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr LoadImageW(
        IntPtr instance, string name, uint type, int cx, int cy, uint loadFlags);

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr LoadIconW(IntPtr instance, IntPtr iconName);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr LoadCursorW(IntPtr instance, IntPtr cursorName);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyIcon(IntPtr icon);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyWindow(IntPtr hwnd);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern uint RegisterWindowMessageW(string message);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr CreatePopupMenu();

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool AppendMenuW(IntPtr menu, uint flags, nuint itemId, string? item);

    [DllImport("user32.dll", SetLastError = true)]
    private static extern int TrackPopupMenuEx(
        IntPtr menu, uint flags, int x, int y, IntPtr hwnd, IntPtr parameters);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool DestroyMenu(IntPtr menu);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetCursorPos(out Point point);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool SetForegroundWindow(IntPtr hwnd);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool PostMessageW(IntPtr hwnd, uint message, IntPtr wParam, IntPtr lParam);

    [DllImport("user32.dll")]
    private static extern int GetSystemMetrics(int index);

    [DllImport("shell32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool Shell_NotifyIconW(uint message, ref NotifyIconDataW data);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr GetModuleHandleW(string? moduleName);
}
