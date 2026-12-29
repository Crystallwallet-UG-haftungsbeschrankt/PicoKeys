using System;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Windows.Interop;

namespace PicoKeys
{
    // Only the vendor-specific button collection. The FIDO collection belongs to Windows.
    internal sealed class PicoInput
    {
        internal const ushort Vendor = 0x2E8A, Product = 0x10FE;
        internal const ushort Page = 0xFF42, Usage = 1;
        const uint RIDEV_INPUTSINK = 0x100, RIDEV_DEVNOTIFY = 0x2000;
        const uint RIDI_DEVICEINFO = 0x2000000B, RID_INPUT = 0x10000003;
        const int WM_INPUT = 0x00FF, WM_INPUT_DEVICE_CHANGE = 0x00FE, RIM_TYPEHID = 2;
        static readonly int HeaderSize = 8 + 2 * IntPtr.Size;
        readonly Stopwatch debounce = new Stopwatch();
        readonly Action showWindow, refresh;

        [StructLayout(LayoutKind.Sequential)]
        struct Registration
        {
            public ushort usagePage, usage;
            public uint flags;
            public IntPtr target;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct Device
        {
            public IntPtr handle;
            public uint type;
        }

        // RID_DEVICE_INFO contains a 24-byte union. Only read its HID variant.
        [StructLayout(LayoutKind.Sequential, Size = 32)]
        struct DeviceInfo
        {
            public uint size, type, vendor, product, version;
            public ushort page, usage;
        }

        [DllImport("user32.dll")]
        static extern bool RegisterRawInputDevices(ref Registration device, uint count, uint size);
        [DllImport("user32.dll")]
        static extern uint GetRawInputDeviceList([Out] Device[] devices, ref uint count, uint size);
        [DllImport("user32.dll")]
        static extern uint GetRawInputDeviceInfoW(IntPtr handle, uint command, ref DeviceInfo info, ref uint size);
        [DllImport("user32.dll")]
        static extern uint GetRawInputData(IntPtr handle, uint command, [Out] byte[] data, ref uint size, uint headerSize);

        internal PicoInput(Action showWindow, Action refresh)
        {
            this.showWindow = showWindow;
            this.refresh = refresh;
        }

        internal bool Start(IntPtr hwnd)
        {
            HwndSource.FromHwnd(hwnd).AddHook(OnMessage);
            var input = new Registration {
                usagePage = Page, usage = Usage, flags = RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, target = hwnd
            };
            return RegisterRawInputDevices(ref input, 1, (uint)Marshal.SizeOf(input));
        }

        static bool Matches(IntPtr handle)
        {
            uint size = (uint)Marshal.SizeOf(typeof(DeviceInfo));
            var data = new DeviceInfo { size = size };
            return GetRawInputDeviceInfoW(handle, RIDI_DEVICEINFO, ref data, ref size) == data.size
                && data.type == RIM_TYPEHID && data.page == Page && data.usage == Usage
                && data.vendor == Vendor && data.product == Product;
        }

        internal static bool Connected()
        {
            uint size = (uint)Marshal.SizeOf(typeof(Device)), count = 0;
            // A device may have been attached between reading the count and the list.
            for (int attempt = 0; attempt < 2; attempt++)
            {
                if (GetRawInputDeviceList(null, ref count, size) != 0 || count == 0) return false;
                var devices = new Device[count];
                uint read = GetRawInputDeviceList(devices, ref count, size);
                if (read == uint.MaxValue) continue;
                for (int i = 0; i < read; i++)
                    if (devices[i].type == RIM_TYPEHID && Matches(devices[i].handle)) return true;
                break;
            }
            return false;
        }

        // Windows can prefix unnumbered reports with a zero report ID.
        internal static bool IsPress(byte[] data, int offset, int length)
        {
            if ((length != 8 && length != 9) || offset < 0 || offset > data.Length - length) return false;
            if (length == 9 && data[offset++] != 0) return false;
            return data[offset] == 'P' && data[offset + 1] == 'K' && data[offset + 2] == '2'
                && data[offset + 3] == 1 && BitConverter.ToUInt32(data, offset + 4) == 0;
        }

        static bool ButtonPressed(IntPtr handle)
        {
            // Bound input even if an unrelated device uses the same usage page.
            var data = new byte[1024];
            uint size = (uint)data.Length;
            uint read = GetRawInputData(handle, RID_INPUT, data, ref size, (uint)HeaderSize);
            if (read > data.Length || read < HeaderSize + 8 || BitConverter.ToUInt32(data, 0) != RIM_TYPEHID)
                return false;
            IntPtr device = IntPtr.Size == 8 ? new IntPtr(BitConverter.ToInt64(data, 8))
                                            : new IntPtr(BitConverter.ToInt32(data, 8));
            if (!Matches(device)) return false;
            int length = BitConverter.ToInt32(data, HeaderSize);
            uint count = BitConverter.ToUInt32(data, HeaderSize + 4);
            int offset = HeaderSize + 8;
            if ((length != 8 && length != 9) || count > (read - offset) / length) return false;
            for (int i = 0; i < count; i++, offset += length)
                if (IsPress(data, offset, length)) return true;
            return false;
        }

        IntPtr OnMessage(IntPtr hwnd, int message, IntPtr wParam, IntPtr lParam, ref bool handled)
        {
            if (message == WM_INPUT_DEVICE_CHANGE) refresh();
            if (message == WM_INPUT && ButtonPressed(lParam) &&
                (!debounce.IsRunning || debounce.ElapsedMilliseconds >= 750))
            {
                debounce.Restart();
                showWindow();
            }
            // WPF must still pass WM_INPUT to DefWindowProc for Windows cleanup.
            return IntPtr.Zero;
        }
    }
}
