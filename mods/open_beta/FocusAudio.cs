using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Runtime.InteropServices;

namespace GtaCollection
{
    // One instance per child. A lost D3D9 device can leave the game thread
    // blocked in WaitMessage while OpenAL keeps mixing the last loop.
    internal sealed class FocusAudio : IDisposable
    {
        readonly int pid;
        readonly Dictionary<string, IVolume> owned = new Dictionary<string, IVolume>();
        readonly HashSet<string> pending = new HashSet<string>();
        readonly string state;
        readonly Stopwatch scan = new Stopwatch();
        IDevices devices;

        internal FocusAudio(int childPid, string stateFile = null)
        {
            pid = childPid;
            state = stateFile;
            if (state != null && File.Exists(state))
                pending.UnionWith(File.ReadAllLines(state));
        }

        // Windows persists the mute when the last stream dies, before WaitForExit
        // returns. Session identifiers survive relaunch. Instance IDs and PIDs do not.
        static string SessionKey(IControl2 control)
        {
            string id;
            control.GetSessionIdentifier(out id);
            using (var sha = SHA256.Create())
                return Convert.ToBase64String(sha.ComputeHash(Encoding.UTF8.GetBytes(id)));
        }

        void Remember()
        {
            if (state == null) return;
            if (pending.Count == 0) { File.Delete(state); return; }
            Directory.CreateDirectory(Path.GetDirectoryName(state));
            File.WriteAllLines(state, pending);
        }

        [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window, out int process);

#if INTEGRATED_BETA
        internal static void Monitor(int pid, string stateFile, System.Threading.WaitHandle stop)
        {
            try
            {
                using (var audio = new FocusAudio(pid, stateFile))
                    while (!stop.WaitOne(60))
                    {
                        int foreground;
                        GetWindowThreadProcessId(GetForegroundWindow(), out foreground);
                        audio.Update(foreground == pid);
                    }
            }
            catch (Exception error) { Trace.TraceWarning("Game focus audio unavailable: " + error.Message); }
        }
#endif
        internal static void Wait(Process game, string stateFile)
        {
            try
            {
                using (var audio = new FocusAudio(game.Id, stateFile))
                {
                    while (!game.WaitForExit(60))
                    {
                        int foreground;
                        GetWindowThreadProcessId(GetForegroundWindow(), out foreground);
                        audio.Update(foreground == game.Id);
                    }
                }
            }
            catch (Exception error)
            {
                // Optional audio control must never trigger profile cleanup under a live game.
                Trace.TraceWarning("Game focus audio unavailable: " + error.Message);
                game.WaitForExit();
            }
        }

        internal void Update(bool foreground)
        {
            if (foreground && owned.Count > 0)
            {
                Restore(false);
                scan.Reset();
            }
            if (foreground && pending.Count == 0)
            {
                scan.Reset();
                return;
            }
            // Also handle late audio startup, radio/device changes and secondary outputs.
            if (scan.IsRunning && scan.ElapsedMilliseconds < (owned.Count == 0 ? 250 : 1200)) return;
            scan.Restart();
            IEndpoints outputs = null;
            try
            {
                if (devices == null) devices = (IDevices)new Enumerator();
                devices.EnumAudioEndpoints(0, 1, out outputs); // eRender, DEVICE_STATE_ACTIVE
                uint count;
                outputs.GetCount(out count);
                for (uint i = 0; i < count; ++i)
                {
                    IDevice device = null;
                    try
                    {
                        outputs.Item(i, out device);
                        UpdateDevice(device, foreground);
                    }
                    catch (COMException) { } // Endpoint disconnected during enumeration.
                    finally { Release(device); }
                }
            }
            catch (COMException) { Release(devices); devices = null; }
            finally { Release(outputs); }
        }

        static void Release(object obj)
        {
            if (obj != null) Marshal.ReleaseComObject(obj);
        }

        void UpdateDevice(IDevice device, bool foreground)
        {
            Guid iid = typeof(IManager).GUID;
            IManager manager = null;
            ISessions sessions = null;
            try
            {
                device.Activate(ref iid, 23, IntPtr.Zero, out manager);
                manager.GetSessionEnumerator(out sessions);
                int count;
                sessions.GetCount(out count);
                for (int i = 0; i < count; ++i)
                {
                    IControl control = null;
                    try
                    {
                        sessions.GetSession(i, out control);
                        int process;
                        // Require S_OK. A shared session can return a positive success
                        // status and the first PID even though other apps use it too.
                        var session = (IControl2)control;
                        if (session.GetProcessId(out process) != 0 || process != pid) continue;
                        string key = SessionKey(session);
                        var volume = (IVolume)control;
                        bool muted;
                        volume.GetMute(out muted);
                        if (foreground)
                        {
                            if (!pending.Contains(key)) continue;
                            if (muted) volume.SetMute(false, IntPtr.Zero);
                            pending.Remove(key);
                            Remember();
                            continue;
                        }
                        if (muted && !pending.Contains(key)) continue;
                        if (pending.Add(key)) Remember();
                        if (!muted) volume.SetMute(true, IntPtr.Zero);
                        IVolume previous;
                        if (owned.TryGetValue(key, out previous)) Release(previous);
                        owned[key] = volume;
                        control = null; // Transfer this COM reference to Restore.
                    }
                    catch (COMException) { }
                    finally { Release(control); }
                }
            }
            finally { Release(sessions); Release(manager); }
        }

        void Restore(bool exiting)
        {
            bool changed = false;
            foreach (var item in owned)
            {
                try
                {
                    item.Value.SetMute(false, IntPtr.Zero);
                    int status;
                    ((IControl2)item.Value).GetState(out status);
                    if (!exiting && status != 2) changed |= pending.Remove(item.Key);
                }
                catch (COMException) { } // Session expired before the last stream was restored.
                finally { Release(item.Value); }
            }
            owned.Clear();
            if (changed) Remember();
        }

        public void Dispose()
        {
            Restore(true);
            Release(devices);
            devices = null;
        }

        // Windows SDK mmdeviceapi.h, audiopolicy.h and audioclient.h.
        // Undeclared trailing methods are never called. Keep inherited vtable slots.
        [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
        class Enumerator {}
        [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IDevices { void EnumAudioEndpoints(int flow, uint mask, out IEndpoints outputs); }
        [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IEndpoints { void GetCount(out uint count); void Item(uint index, out IDevice device); }
        [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IDevice { void Activate(ref Guid iid, uint context, IntPtr parameters, out IManager manager); }
        [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IManager
        {
            void GetAudioSessionControl(); void GetSimpleAudioVolume();
            void GetSessionEnumerator(out ISessions sessions);
        }
        [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface ISessions { void GetCount(out int count); void GetSession(int index, out IControl session); }
        [ComImport, Guid("F4B1A599-7266-4319-A8CA-E70ACB11E8CD"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IControl {}
        [ComImport, Guid("BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IControl2
        {
            void GetState(out int status); void GetDisplayName(); void SetDisplayName();
            void GetIconPath(); void SetIconPath(); void GetGroupingParam(); void SetGroupingParam();
            void RegisterAudioSessionNotification(); void UnregisterAudioSessionNotification();
            void GetSessionIdentifier([MarshalAs(UnmanagedType.LPWStr)] out string id); void GetSessionInstanceIdentifier();
            [PreserveSig] int GetProcessId(out int process);
        }
        [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        interface IVolume
        {
            void SetMasterVolume(); void GetMasterVolume();
            void SetMute([MarshalAs(UnmanagedType.Bool)] bool mute, IntPtr context);
            void GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute);
        }
    }
}
