using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace GtaCollection
{
    // WGC needs a composited window. Override exclusive mode only in the
    // per-launch scratch INI. OBS excludes minimized windows from its picker.
    internal static class RecordingMode
    {
        const string Section = "VideoMode";

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern int GetPrivateProfileInt(string section, string key, int fallback, string file);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool WritePrivateProfileString(string section, string key, string value, string file);

        internal static bool Active(string file, string engine)
        {
            // The OBS main window and its scene title can appear after the
            // launch check. Any running OBS instance can use Window Capture.
            var instances = Process.GetProcessesByName("obs64");
            foreach (var obs in instances) obs.Dispose();
            if (instances.Length != 0) return true;

            // Support starting III before OBS for users of our capture setup.
            // Only III has true borderless mode. Do not shrink a lower resolution
            // fullscreen picture into a smaller window when OBS is closed.
            string scene = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "obs-studio", "basic", "scenes", "GTA_Forever_Collection.json");
            return engine == "re3" && File.Exists(scene) && FitsDesktop(Path.GetFullPath(file));
        }

        internal static bool FitsDesktop(string file)
        {
            var screen = Screen.PrimaryScreen.Bounds;
            int width = Read(file, "Width"), height = Read(file, "Height");
            return width == 0 || height == 0 || Read(file, "Depth") == 0 ||
                (width == screen.Width && height == screen.Height);
        }

        static int Read(string file, string key)
        {
            return GetPrivateProfileInt(Section, key, 0, file);
        }

        static void Set(string file, string key, int value)
        {
            if (!WritePrivateProfileString(Section, key, value.ToString(CultureInfo.InvariantCulture), file))
                throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        }

        internal static int Prepare(string file, string engine)
        {
            file = Path.GetFullPath(file);
            if (Read(file, "Windowed") != 0) return 0;
            // Both native mode selectors reset Windowed to zero if any size is missing.
            if (Read(file, "Width") == 0 || Read(file, "Height") == 0 || Read(file, "Depth") == 0)
            {
                var screen = Screen.PrimaryScreen.Bounds;
                Set(file, "Width", screen.Width);
                Set(file, "Height", screen.Height);
                Set(file, "Depth", 32);
            }
            int mode = engine == "re3" ? 2 : 1; // Extended borderless, Vice City windowed.
            Set(file, "Windowed", mode);
            return mode;
        }

        internal static void Restore(string file, int temporary)
        {
            if (temporary == 0 || !File.Exists(file)) return;
            file = Path.GetFullPath(file);
            if (Read(file, "Windowed") == temporary) Set(file, "Windowed", 0);
        }
    }
}
