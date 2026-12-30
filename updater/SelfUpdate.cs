using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;

namespace RaceNChase.Updater
{
    internal static class SelfUpdate
    {
        const string Name = "Race-n-Chase-Updater.exe";
        const string Apply = "--apply-updater", Finish = "--finish-updater";
        static readonly string Image = Assembly.GetExecutingAssembly().Location;
        static readonly Version Current = Assembly.GetExecutingAssembly().GetName().Version;
        static readonly StringComparer Same = StringComparer.OrdinalIgnoreCase;
        static bool restarted;

        static bool Supported(string image)
        {
            return Regex.IsMatch(Path.GetFileName(image), @"\ARace-n-Chase-Updater(?: \([0-9]{1,6}\))?\.exe\z",
                RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        }

        internal static bool Available(Release release)
        {
            return !restarted && release != null && !release.Preview && release.Updater != null &&
                release.Updater.name == Name && release.UpdaterVersion != null && release.UpdaterVersion > Current &&
                Supported(Image);
        }

        static Version Verify(string path, string digest)
        {
            if (!Same.Equals(UpdateEngine.Digest(path), digest)) throw new InvalidDataException("Updater file changed.");
            var assembly = AssemblyName.GetAssemblyName(path);
            if (assembly.Name != Path.GetFileNameWithoutExtension(Name))
                throw new InvalidDataException("Wrong updater assembly.");
            return assembly.Version;
        }

        internal static bool Start(Release release, Action<string,int> progress)
        {
            if (!Available(release)) return false;
            string root = Path.GetDirectoryName(UpdateEngine.Local(Image));
            string stage = Path.Combine(root, ".rnc-update-" + Guid.NewGuid().ToString("N"));
            string candidate = Path.Combine(stage, Name);
            bool started = false;
            Directory.CreateDirectory(stage);
            try
            {
                GitHubReleases.DownloadUpdater(release, UpdateEngine.Local(stage), progress);
                string hash = release.Updater.digest.Substring("sha256:".Length);
                if (new FileInfo(candidate).Length != release.Updater.size || Verify(candidate, hash) != release.UpdaterVersion)
                    throw new InvalidDataException("Incorrect updater version or size.");
                Launch(candidate, Apply, hash);
                started = true;
                return true;
            }
            finally { if (!started) Cleanup(candidate); }
        }

        // Never accept a destination, download URL or arbitrary command from the command line.
        // The child's stdout is the client end of the pipe created by its launcher.
        [DllImport("kernel32.dll")]
        static extern IntPtr GetStdHandle(int id);
        [DllImport("kernel32.dll")]
        static extern bool GetNamedPipeServerProcessId(IntPtr handle, out int pid);

        static void Launch(string path, string mode, string hash)
        {
            var info = new ProcessStartInfo(path, mode) {
                UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.GetDirectoryName(path),
                RedirectStandardInput = true, RedirectStandardOutput = true
            };
            using (var locked = File.Open(UpdateEngine.Local(path), FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                Verify(path, hash);
                using (var child = Process.Start(info))
                {
                    try
                    {
                        child.StandardInput.WriteLine(UpdateEngine.Digest(Image));
                        child.StandardInput.WriteLine(hash);
                        child.StandardInput.Close();
                        var ready = child.StandardOutput.ReadLineAsync();
                        if (ready.Wait(15000) && ready.Result == "ready") return;
                        throw new IOException("The new updater could not start.");
                    }
                    catch
                    {
                        if (!child.HasExited) child.Kill();
                        child.WaitForExit(5000);
                        throw;
                    }
                }
            }
        }

        static void Cleanup(string candidate)
        {
            try
            {
                if (File.Exists(candidate)) File.Delete(UpdateEngine.Local(candidate));
                Directory.Delete(UpdateEngine.Local(Path.GetDirectoryName(candidate)));
            }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
        }

        internal static bool HandleCommandLine(string[] args, Action prepareWindow)
        {
            if (args.Length == 0) return false;
            if (args.Length != 1 || (args[0] != Apply && args[0] != Finish)) return true;
            try
            {
                int pid;
                if (!GetNamedPipeServerProcessId(GetStdHandle(-11), out pid)) return true;
                using (var parent = Process.GetProcessById(pid))
                {
                    bool apply = args[0] == Apply;
                    string caller = UpdateEngine.Local(parent.MainModule.FileName);
                    string target = apply ? caller : Image, candidate = apply ? Image : caller;
                    string stage = Path.GetDirectoryName(candidate);
                    if (!Supported(target) || Path.GetFileName(candidate) != Name ||
                        !Regex.IsMatch(Path.GetFileName(stage), @"\A\.rnc-update-[0-9a-f]{32}\z") ||
                        !Same.Equals(Path.GetDirectoryName(stage), Path.GetDirectoryName(target))) return true;
                    string previous = Console.ReadLine(), expected = Console.ReadLine();
                    Version callerVersion = Verify(caller, previous);
                    if (Verify(Image, expected) != Current || (apply && callerVersion >= Current)) return true;
                    // The staged helper deletes the rollback copy on "ready". Make sure
                    // the installed version can load its settings, artwork and window first.
                    if (!apply) prepareWindow();
                    Console.WriteLine("ready");
                    Console.Out.Flush();
                    if (!parent.WaitForExit(30000)) return true;
                    if (apply)
                    {
                        Replace(target, candidate, previous, expected);
                        return true;
                    }
                    restarted = true;
                    Cleanup(candidate);
                    return false;
                }
            }
            catch (Exception ex) { Trace.WriteLine(ex.Message); return true; }
        }

        static void Replace(string target, string candidate, string previous, string expected)
        {
            string stage = Path.GetDirectoryName(candidate);
            string next = Path.Combine(stage, "new.exe"), backup = Path.Combine(stage, "previous.exe");
            bool copied = false, applied = false;
            try
            {
                File.Copy(candidate, next);
                copied = true;
                Verify(next, expected);
                Verify(target, previous);
                File.Replace(next, target, backup);
                applied = true;
                Launch(target, Finish, expected);
            }
            catch
            {
                // ReplaceFile can move the original aside before reporting failure.
                if (applied || (!File.Exists(target) && File.Exists(backup)))
                {
                    Verify(backup, previous);
                    if (File.Exists(target))
                    {
                        Verify(target, expected);
                        File.Replace(backup, target, null);
                    }
                    else File.Move(backup, target);
                }
                if (copied && File.Exists(next)) File.Delete(UpdateEngine.Local(next));
                Launch(target, Finish, previous);
                return;
            }
            File.Delete(backup);
        }
    }
}
