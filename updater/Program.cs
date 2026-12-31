using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: AssemblyTitle("Race’n’Chase Updater")]
[assembly: AssemblyInformationalVersion("1.1-R2")]
[assembly: AssemblyVersion("1.1.0.2")]
[assembly: AssemblyProduct("Race’n’Chase")]

namespace RaceNChase.Updater
{
    internal sealed class Updater : Form
    {
        enum ActionKind { Check, Pick, Update, Install, Continue, Open, Save, Cancel, None }
        readonly Preferences prefs;
        readonly Label title, message, folderHint;
        readonly TextBox folder, warnings;
        readonly CheckBox candidates;
        readonly Button primary, options, secondary;
        readonly Panel home, settings, review;
        readonly ProgressBar progressBar;
        ActionKind action;
        Release release;
        ChangedFiles changes;
        DevelopmentBuild development;
        Plan plan;
        string download, chosen, destination, emptySelection;
        bool busy, closeAfter, canCancel, includeCandidates;
        volatile bool cancelled;

        [STAThread]
        static void Main(string[] args)
        {
            Updater window = null;
            if (SelfUpdate.HandleCommandLine(args, delegate {
                window = CreateWindow();
                // Force native window creation before acknowledging the replacement.
                if (window.Handle == IntPtr.Zero) throw new InvalidOperationException();
            })) return;
            Application.Run(window ?? CreateWindow());
        }

        static Updater CreateWindow()
        {
            Application.SetCompatibleTextRenderingDefault(false);
            string state = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                @"Race-n-Chase\Updater\settings.json");
            return new Updater(new Preferences(AppDomain.CurrentDomain.BaseDirectory, state));
        }

        static T Put<T>(Control parent, T item, int x, int y, int width, int height) where T : Control
        {
            item.SetBounds(x, y, width, height);
            parent.Controls.Add(item);
            return item;
        }

        static Button Command(Control parent, string text, int x, int y, int width)
        {
            return Put(parent, new Button { Text = text, FlatStyle = FlatStyle.System,
                UseVisualStyleBackColor = true }, x, y, width, 26);
        }

        static Label Line(Control parent, string text, int x, int y, int width, int height)
        {
            return Put(parent, new Label { Text = text, AutoEllipsis = true, UseMnemonic = false,
                TextAlign = ContentAlignment.MiddleLeft }, x, y, width, height);
        }

        // The project icon stores PNG frames. Decode the largest frame directly
        // so older .NET icon readers do not mistake compressed bytes for pixels.
        static Bitmap GameArt()
        {
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("GameIcon"))
            using (var reader = new BinaryReader(stream))
            {
                stream.Position = 4;
                int count = reader.ReadUInt16(), largest = 0, offset = 0;
                for (int i = 0; i < count; ++i)
                {
                    stream.Position = 6 + 16 * i;
                    int width = reader.ReadByte();
                    if (width == 0) width = 256;
                    if (width <= largest) continue;
                    largest = width;
                    stream.Position += 11;
                    offset = reader.ReadInt32();
                }
                stream.Position = offset;
                using (var png = Image.FromStream(new MemoryStream(reader.ReadBytes((int)(stream.Length - offset)))))
                    return new Bitmap(png);
            }
        }

        internal Updater(Preferences preferences)
        {
            prefs = preferences;
            includeCandidates = prefs.Previews && Preferences.Valid(prefs.Folder);
            SuspendLayout();
            Text = "Race’n’Chase Updater " + Application.ProductVersion;
            AutoScaleDimensions = new SizeF(96, 96);
            AutoScaleMode = AutoScaleMode.Dpi;
            Font = new Font("Microsoft Sans Serif", 8.25f);
            ClientSize = new Size(408, 152);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);

            Put(this, new PictureBox { Image = GameArt(), SizeMode = PictureBoxSizeMode.Zoom,
                AccessibleName = "Race’n’Chase" }, 16, 17, 48, 48);
            title = Line(this, "", 80, 10, 315, 21);
            title.Font = new Font(Font, FontStyle.Bold);
            home = Put(this, new Panel(), 80, 34, 315, 60);
            message = Line(home, "", 0, 0, 315, 56);
            message.TextAlign = ContentAlignment.TopLeft;
            progressBar = Put(home, new ProgressBar { Style = ProgressBarStyle.Blocks, Visible = false }, 0, 37, 315, 17);

            settings = Put(this, new Panel { Visible = false }, 80, 30, 315, 70);
            folderHint = Line(settings, "", 0, 0, 315, 18);
            folder = Put(settings, new TextBox { ReadOnly = true, AccessibleName = "Game folder" },
                0, 21, 232, 21);
            var change = Command(settings, "Browse...", 238, 18, 77);
            change.Click += delegate { PickFolder(); };
            candidates = Put(settings, new CheckBox { Text = "Include release candidates" }, 0, 46, 315, 22);

            review = Put(this, new Panel { Visible = false }, 80, 33, 315, 62);
            warnings = Put(review, new TextBox { ReadOnly = true, Multiline = true,
                ScrollBars = ScrollBars.Vertical, AccessibleName = "Update warnings" }, 0, 0, 315, 62);
            Put(this, new Label { BorderStyle = BorderStyle.Fixed3D }, 12, 102, 384, 2);

            options = Command(this, "Settings...", 12, 114, 88);
            options.Click += delegate {
                if (action == ActionKind.Save) Open("https://github.com/" + GitHubReleases.Repo + "/releases");
                else ShowSettings();
            };
            primary = Command(this, "", 196, 114, 114);
            primary.Click += async delegate { await Advance(); };
            secondary = Command(this, "Close", 316, 114, 80);
            secondary.Click += async delegate {
                if (busy) return;
                if (action == ActionKind.Save || action == ActionKind.Continue) {
                    Reset();
                    await Check();
                } else Close();
            };
            Shown += async delegate { await Check(); };
            FormClosing += delegate(object sender, FormClosingEventArgs e) {
                if (!busy || e.CloseReason != CloseReason.UserClosing) return;
                e.Cancel = true;
                closeAfter = true;
                if (canCancel) cancelled = true;
            };
            ResumeLayout(true);
        }

        void View(Panel panel, ActionKind next, string button)
        {
            action = next;
            home.Visible = panel == home;
            settings.Visible = panel == settings;
            review.Visible = panel == review;
            if (panel == settings) title.Text = "Game folder";
            if (panel == review) title.Text = "Review changes before updating";
            secondary.Visible = next != ActionKind.None && next != ActionKind.Cancel;
            secondary.Text = panel == home ? "Close" : "Cancel";
            options.Visible = panel != review && next != ActionKind.None && next != ActionKind.Cancel;
            options.Text = panel == settings ? "Releases..." : "Settings...";
            progressBar.Visible = next == ActionKind.None;
            primary.Visible = next != ActionKind.None;
            primary.Left = (next == ActionKind.Cancel ? secondary.Right : secondary.Left - (ClientSize.Width - secondary.Right) / 2) - primary.Width;
            primary.Text = button;
            AcceptButton = next == ActionKind.None || next == ActionKind.Continue || next == ActionKind.Install ? null : primary;
            CancelButton = next == ActionKind.Cancel ? primary : next == ActionKind.None ? null : secondary;
        }

        void Status(string heading, string body, ActionKind next, string button)
        {
            title.Text = heading;
            message.Height = next == ActionKind.None ? progressBar.Top : home.ClientSize.Height;
            message.Text = body;
            View(home, next, button);
            if (next == ActionKind.None) progressBar.Value = 0;
        }

        void ShowSettings()
        {
            chosen = emptySelection ?? prefs.Folder;
            candidates.Checked = includeCandidates;
            folderHint.Text = prefs.CanInstallFresh ? "Choose Open Beta or an empty folder to install." :
                "Choose the Open Beta folder containing rnc.exe or re3.exe.";
            folder.Text = String.IsNullOrEmpty(chosen) ? "Choose your Open Beta folder" : chosen;
            View(settings, ActionKind.Save, "Done");
        }

        static string FolderGuide(bool fresh)
        {
            return fresh
                ? "Install in an empty folder outside GTA III or update your Open Beta folder containing rnc.exe or re3.exe."
                : "Select your existing Open Beta folder containing rnc.exe or re3.exe. Updates stay in this folder.";
        }

        bool PickFolder()
        {
            bool fresh = prefs.CanInstallFresh;
            using (var dialog = new FolderBrowserDialog { Description = FolderGuide(fresh),
                SelectedPath = chosen ?? prefs.Folder, ShowNewFolderButton = fresh })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return false;
                if (!Preferences.Valid(dialog.SelectedPath) && !(fresh && UpdateEngine.FreshDestination(dialog.SelectedPath)))
                {
                    MessageBox.Show(this, FolderGuide(fresh) +
                        "\r\n\r\nOpen Beta asks for your original GTA III folder on first launch.",
                        "Choose a different folder", MessageBoxButtons.OK, MessageBoxIcon.Information);
                    return false;
                }
                if (!String.IsNullOrEmpty(chosen) && !String.Equals(chosen, dialog.SelectedPath, StringComparison.OrdinalIgnoreCase))
                    candidates.Checked = false;
                folder.Text = chosen = dialog.SelectedPath;
                return true;
            }
        }

        // An empty folder is a one-time choice. Never infer a new install from
        // saved preferences or a failed attempt to verify an existing game.
        async Task UseSelection()
        {
            bool optIn = action == ActionKind.Save && candidates.Checked;
            if (Preferences.Valid(chosen))
            {
                emptySelection = null;
                prefs.Save(chosen, optIn);
                if (!String.Equals(prefs.Folder, chosen.TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                {
                    Status("Couldn’t select this folder", "Choose a local Open Beta folder.", ActionKind.Pick, "Choose folder");
                    return;
                }
            }
            else if (prefs.CanInstallFresh && UpdateEngine.FreshDestination(chosen)) emptySelection = chosen;
            else
            {
                Status("Folder changed", FolderGuide(prefs.CanInstallFresh), ActionKind.Pick, "Choose folder");
                return;
            }
            includeCandidates = optIn;
            await Check();
        }

        void Open(string path)
        {
            try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); }
            catch (Exception ex) { MessageBox.Show(this, ex.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Information); }
        }

        async Task Advance()
        {
            if (action == ActionKind.Cancel) { cancelled = true; return; }
            if (busy) return;
            switch (action)
            {
                case ActionKind.Pick:
                    if (PickFolder()) await UseSelection();
                    break;
                case ActionKind.Save:
                    if (!Preferences.Valid(chosen) && !(prefs.CanInstallFresh && UpdateEngine.FreshDestination(chosen)) && !PickFolder()) return;
                    await UseSelection();
                    break;
                case ActionKind.Open: Open(destination); break;
                case ActionKind.Check: await Check(); break;
                case ActionKind.Install:
                case ActionKind.Update: await Run(DownloadAndInstall); break;
                case ActionKind.Continue: await Run(Install); break;
            }
        }

        Task Check() { return Run(CheckFeed); }

        async Task Run(Func<Task> work)
        {
            if (busy) return;
            busy = true;
            cancelled = false;
            try { await work(); }
            catch (OperationCanceledException)
            {
                Reset();
                Status("Download cancelled", "No files were installed.", ActionKind.Check, "Check again");
            }
            catch (Exception ex)
            {
                Reset();
                string reason = ex is WebException ? "Check your internet connection and try again." : ex.Message;
                Status("Couldn’t finish", reason, ActionKind.Check, "Try again");
            }
            finally
            {
                busy = canCancel = false;
                if (closeAfter) Close();
            }
        }

        string NewDownload()
        {
            string path = Path.Combine(Path.GetTempPath(), "rnc-update-" + Guid.NewGuid().ToString("N"));
            if (Directory.Exists(path)) throw new IOException("Unable to reserve the download folder.");
            download = Directory.CreateDirectory(path).FullName;
            return download;
        }

        void Cleanup()
        {
            if (download == null) return;
            try
            {
                if (Directory.Exists(download))
                {
                    if ((File.GetAttributes(download) & FileAttributes.ReparsePoint) != 0)
                        throw new IOException("Download folder changed.");
                    foreach (var asset in release.Files)
                        File.Delete(Path.Combine(download, asset.name));
                    foreach (var patch in release.Route)
                        File.Delete(Path.Combine(download, patch.File.name));
                    string zip = Path.Combine(download, release.Zip);
                    File.Delete(zip + ".sha256");
                    File.Delete(Path.ChangeExtension(zip, ".manifest.json"));
                    Directory.Delete(download);
                }
            }
            catch (IOException) { Trace.WriteLine("Unable to remove the temporary download."); }
            catch (UnauthorizedAccessException) { Trace.WriteLine("Unable to remove the temporary download."); }
            download = null;
        }

        void Reset()
        {
            Cleanup();
            plan = null;
            development = null;
            release = null;
            changes = null;
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            Cleanup();
            base.OnFormClosed(e);
        }

        void KeepDevelopment(string reason)
        {
            Status("Development build", "Open Beta " + development.Label + "\r\n" +
                reason + "\r\nKeep playing from your usual shortcut.", ActionKind.Check, "Check again");
        }

        async Task CheckFeed()
        {
            Reset();
            if (emptySelection == null && !Preferences.Valid(prefs.Folder))
            {
                Status("Install or update Open Beta", FolderGuide(prefs.CanInstallFresh),
                    ActionKind.Pick, "Choose folder");
                return;
            }
            Status("Checking for updates…", "Contacting GitHub...", ActionKind.None, "");
            WebException offline = null;
            try { release = await Task.Run(() => GitHubReleases.Find(includeCandidates)); }
            catch (WebException ex) { offline = ex; }
            if (release == null)
            {
                if (emptySelection == null)
                    development = await Task.Run(() => DevelopmentBuild.Detect(prefs.Folder, null));
                if (development != null)
                {
                    KeepDevelopment(offline == null ? "No public update is available." : "Offline. Your local build is unchanged.");
                    return;
                }
                if (offline != null) throw offline;
                Status("No updates yet", "New releases will appear here.", ActionKind.Check, "Check again");
                return;
            }
            if (SelfUpdate.Available(release))
            {
                Status("Updating the updater", "The updater will reopen automatically.", ActionKind.None, "");
                try
                {
                    if (await Task.Run(() => SelfUpdate.Start(release, Report)))
                    {
                        closeAfter = true;
                        return;
                    }
                }
                catch (UnauthorizedAccessException)
                {
                    Status("Can’t replace the updater", "Move the updater to a folder you can write to, then run it again. Your game hasn’t changed.",
                        ActionKind.Check, "Try again");
                    return;
                }
                if (closeAfter) return;
                Status("Checking for updates…", "", ActionKind.None, "");
            }
            string version = ReleaseVersion();
            if (emptySelection != null)
            {
                if (!prefs.CanInstallFresh || !UpdateEngine.FreshDestination(emptySelection))
                {
                    emptySelection = null;
                    Status("No files were changed", FolderGuide(prefs.CanInstallFresh), ActionKind.Pick, "Choose folder");
                    return;
                }
                Status("Install Open Beta " + version + "?", "New installation in this empty folder:\r\n" + emptySelection,
                    ActionKind.Install, "Install");
                return;
            }
            // The release lookup is complete. The second check compares the installation.
            Report("Checking your game and mods...", 50);
            development = await Task.Run(() => DevelopmentBuild.Detect(prefs.Folder, release));
            if (development != null)
            {
                if (prefs.IsOlder(release) || !development.Plan(release))
                {
                    KeepDevelopment("No verified replacement for this build.");
                    return;
                }
            }
            else
            {
                string temp = NewDownload();
                bool matches;
                try { matches = await Task.Run(() => GitHubReleases.Matches(release, temp, prefs.Folder)); }
                finally { Cleanup(); }
                if (matches)
                {
                    string hint = !includeCandidates && release.CandidateAvailable ?
                        "\r\nTo try a release candidate, open Settings." : "";
                    Status("You’re up to date", "Open Beta " + version + " is installed." + hint, ActionKind.Check, "Check again");
                    return;
                }
                if (!prefs.IsOlder(release))
                    await Task.Run(() => GitHubReleases.PlanUpdate(release, prefs.Folder));
                if (prefs.IsOlder(release) || release.InstalledNewer)
                {
                    Status("You have a newer version", "Your installation will stay as it is.",
                        ActionKind.Check, "Check again");
                    return;
                }
            }
            if (release.BaseHash == null)
            {
                Status("Couldn’t verify this installation", "The game files don’t match a supported release. No files were changed.",
                    ActionKind.Pick, "Choose folder");
                return;
            }
            Report("Checking which files changed...", 75);
            changes = await Task.Run(() => ChangedFiles.Plan(release, prefs.Folder));
            ShowUpdate(false);
        }

        string ReleaseVersion()
        {
            const string prefix = "open-beta-win64-";
            return release.Tag.StartsWith(prefix, StringComparison.Ordinal)
                ? release.Tag.Substring(prefix.Length) : release.Tag;
        }

        void ShowUpdate(bool retry)
        {
            long bytes = changes == null ? release.DownloadSize : changes.Bytes;
            string size = bytes < 1000000 ? String.Format("{0:N0} KB", Math.Max(1, bytes / 1000.0)) :
                String.Format("{0:N1} MB", bytes / 1000000.0);
            string label = changes != null ? (changes.Count == 0 ? "Inventory update" :
                changes.Count == 1 ? "1 file to download" : changes.Count + " files to download") :
                release.Route.Length == 1 ? "Patch " + release.Route[0].Versions :
                release.Route.Length > 1 ? release.Route.Length + " patches" : "Update download";
            string notes = (development == null ? "Updates your existing game folder." :
                "Replaces development build " + development.Commit.Substring(0, 7) + " in place.") + "\r\n" + prefs.Folder;
            Status(retry ? "Partial download unavailable" : "Open Beta " + ReleaseVersion() + " is available.", label + (bytes == 0 ? "" : "   ·   " + size) +
                "\r\n" + notes, ActionKind.Update, "Update");
        }

        void Report(string text, int percent)
        {
            if (InvokeRequired) { Invoke(new Action<string, int>(Report), text, percent); return; }
            message.Height = progressBar.Top;
            message.Text = text.Replace("open-beta-win64-", "Open Beta ");
            progressBar.Value = Math.Max(0, Math.Min(100, percent));
            progressBar.Visible = true;
        }

        async Task DownloadAndInstall()
        {
            bool fresh = action == ActionKind.Install;
            destination = fresh ? emptySelection : prefs.Folder;
            if (fresh ? !prefs.CanInstallFresh || !UpdateEngine.FreshDestination(destination) : release.BaseHash == null)
                throw new IOException("Check the selected folder and try again.");
            if (development != null)
            {
                var current = await Task.Run(() => DevelopmentBuild.Detect(destination, release));
                if (current == null || current.Inventory != development.Inventory || current.Base != development.Base ||
                    current.Commit != development.Commit || !current.Plan(release))
                    throw new IOException("Your development build changed. Check for updates again.");
            }
            string temp = NewDownload();
            Status(fresh ? "Downloading Open Beta" : "Getting your update", "", ActionKind.Cancel, "Cancel");
            canCancel = true;
            Report("Downloading " + release.Tag, 0);
            Action<string,int> progress = (text, value) => {
                if (cancelled) throw new OperationCanceledException();
                Report(text, value / 2);
            };
            if (fresh) await Task.Run(() => GitHubReleases.Download(release, temp, progress));
            else if (changes != null)
            {
                try { await Task.Run(() => changes.Prepare(destination, temp, progress)); }
                catch (RangeUnavailableException)
                {
                    // Range support can disappear after discovery. Never silently
                    // switch to a larger transfer or retry a failed integrity check.
                    canCancel = false;
                    Cleanup();
                    changes = null;
                    if (cancelled || closeAfter) throw new OperationCanceledException();
                    ShowUpdate(true);
                    return;
                }
            }
            else await Task.Run(() => GitHubReleases.Prepare(release, destination, temp, progress));
            if (cancelled) throw new OperationCanceledException();
            if (fresh)
            {
                canCancel = false;
                if (!prefs.CanInstallFresh) throw new IOException("An installation was found. Check your game folder again.");
                Status("Installing Open Beta", "", ActionKind.None, "");
                await Task.Run(() => UpdateEngine.InstallFresh(destination, Path.Combine(temp, release.Zip),
                    (text, value) => Report(text, 50 + value / 2)));
                emptySelection = null;
                Complete("Installation complete", true);
                return;
            }
            Action<string,int> verify = (text, value) => {
                if (cancelled) throw new OperationCanceledException();
                Report(text, 50 + value / 5);
            };
            plan = await Task.Run(() => changes != null ? changes.Inspect(destination, temp, verify) :
                UpdateEngine.Inspect(destination, Path.Combine(temp, release.Zip), verify));
            canCancel = false;
            if (cancelled || closeAfter) throw new OperationCanceledException();
            if (plan.Warnings.Length != 0)
            {
                warnings.Text = String.Join("\r\n\r\n", plan.Warnings);
                View(review, ActionKind.Continue, "Continue update");
                return;
            }
            await Install();
        }

        async Task Install()
        {
            Status("Installing update", "", ActionKind.None, "");
            Report("Preparing your update", 70);
            Action<string,int> progress = (text, value) => Report(text, 70 + value * 3 / 10);
            await Task.Run(() => UpdateEngine.InstallInPlace(plan, progress, release.BaseHash));
            Complete("Update complete");
        }

        void Complete(string heading, bool fresh = false)
        {
            bool saved = prefs.Save(destination, includeCandidates, release);
            Reset();
            string message = fresh ? "Start Open Beta and select your original GTA III folder when prompted." :
                "Your game is ready to play.";
            if (!saved) message += " Select the Open Beta folder next time you update.";
            Status(heading, message, ActionKind.Open, "Open game folder");
        }
    }
}
