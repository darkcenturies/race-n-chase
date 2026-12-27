using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: AssemblyTitle("Race’n’Chase Updater")]
[assembly: AssemblyVersion("1.0.4.1")]
[assembly: AssemblyProduct("Race’n’Chase")]

namespace RaceNChase.Updater
{
    internal sealed class Updater : Form
    {
        enum ActionKind { Check, Pick, Update, Continue, Open, Save, Cancel, None }
        readonly Preferences prefs;
        readonly Label title, message;
        readonly TextBox folder, warnings;
        readonly Button primary, options, secondary;
        readonly Panel home, settings, review;
        readonly ProgressBar progressBar;
        ActionKind action;
        Release release;
        Plan plan;
        string download, chosen, destination;
        bool busy, closeAfter, canCancel;
        volatile bool cancelled;

        [STAThread]
        static void Main(string[] args)
        {
            if (SelfUpdate.HandleCommandLine(args)) return;
            Application.SetCompatibleTextRenderingDefault(false);
            string state = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                @"Race-n-Chase\Updater\settings.json");
            Application.Run(new Updater(new Preferences(AppDomain.CurrentDomain.BaseDirectory, state)));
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
            SuspendLayout();
            Text = "Race’n’Chase Updater";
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

            settings = Put(this, new Panel { Visible = false }, 80, 30, 315, 65);
            Line(settings, "Choose the folder containing re3.exe.", 0, 2, 315, 18);
            folder = Put(settings, new TextBox { ReadOnly = true, AccessibleName = "Game folder" },
                0, 30, 232, 21);
            var change = Command(settings, "Browse...", 238, 27, 77);
            change.Click += delegate { PickFolder(); };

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
            AcceptButton = next == ActionKind.None || next == ActionKind.Continue ? null : primary;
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
            chosen = prefs.Folder;
            folder.Text = String.IsNullOrEmpty(chosen) ? "Choose your game folder" : chosen;
            View(settings, ActionKind.Save, "Done");
        }

        bool PickFolder()
        {
            using (var dialog = new FolderBrowserDialog { Description = "Choose your Race’n’Chase folder",
                SelectedPath = chosen ?? prefs.Folder, ShowNewFolderButton = false })
            {
                if (dialog.ShowDialog(this) != DialogResult.OK) return false;
                if (!Preferences.Valid(dialog.SelectedPath))
                {
                    MessageBox.Show(this, "Choose the folder containing Race’n’Chase and its mods.",
                        "Game not found", MessageBoxButtons.OK, MessageBoxIcon.Information);
                    return false;
                }
                folder.Text = chosen = dialog.SelectedPath;
                return true;
            }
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
                    if (PickFolder()) { prefs.Save(chosen, false); await Check(); }
                    break;
                case ActionKind.Save:
                    if (!Preferences.Valid(chosen) && !PickFolder()) return;
                    prefs.Save(chosen, false);
                    await Check();
                    break;
                case ActionKind.Open: Open(destination); break;
                case ActionKind.Check: await Check(); break;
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
                Status("Update cancelled", "Your current game is unchanged.", ActionKind.Check, "Check again");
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
            release = null;
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            Cleanup();
            base.OnFormClosed(e);
        }

        async Task CheckFeed()
        {
            Reset();
            if (!Preferences.Valid(prefs.Folder))
            {
                Status("Select the game folder", "Choose the Race’n’Chase folder containing re3.exe.",
                    ActionKind.Pick, "Choose game folder");
                return;
            }
            Status("Checking for updates…", "Contacting GitHub...", ActionKind.None, "");
            release = await Task.Run(() => GitHubReleases.Find(false));
            if (release == null)
            {
                Status("No updates yet", "New releases will appear here.", ActionKind.Check, "Check again");
                return;
            }
            if (SelfUpdate.Available(release))
            {
                Status("Updating the updater", "The updater will reopen automatically.", ActionKind.None, "");
                if (await Task.Run(() => SelfUpdate.Start(release, Report)))
                {
                    closeAfter = true;
                    return;
                }
                if (closeAfter) return;
                Status("Checking for updates…", "", ActionKind.None, "");
            }
            // The release lookup is complete. The second check compares the installation.
            Report("Checking your game and mods...", 50);
            string temp = NewDownload();
            bool matches;
            try { matches = await Task.Run(() => GitHubReleases.Matches(release, temp, prefs.Folder)); }
            finally { Cleanup(); }
            const string prefix = "open-beta-win64-";
            string version = release.Tag.StartsWith(prefix, StringComparison.Ordinal)
                ? release.Tag.Substring(prefix.Length) : release.Tag;
            if (matches)
            {
                Status("You’re up to date", "Open Beta " + version + " is installed.", ActionKind.Check, "Check again");
                return;
            }
            if (prefs.IsOlder(release))
            {
                Status("You have a newer version", "Install " + version + " in a separate folder?",
                    ActionKind.Update, "Install older");
                return;
            }
            await Task.Run(() => GitHubReleases.PlanUpdate(release, prefs.Folder));
            long bytes = release.DownloadSize;
            string size = bytes < 1048576 ? String.Format("{0:N0} KB", Math.Max(1, bytes / 1024.0)) :
                String.Format("{0:N1} MB", bytes / 1048576.0);
            string label = release.Route.Length == 1 ? "Patch " + release.Route[0].Versions :
                release.Route.Length > 1 ? release.Route.Length + " patches" : "Full package";
            string notes = release.Notes ?? (release.BaseHash == null ? "Installs in a separate folder." : "Updates your existing game folder.");
            Status("Open Beta " + version + " is available.", label + "   ·   " + size +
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
            destination = release.BaseHash == null ? Preferences.Destination(prefs.Folder) : prefs.Folder;
            if (String.IsNullOrEmpty(destination)) throw new IOException("Choose a game folder with room for a new copy.");
            string temp = NewDownload();
            Status("Getting your update", "", ActionKind.Cancel, "Cancel");
            canCancel = true;
            Report("Downloading " + release.Tag, 0);
            await Task.Run(() => GitHubReleases.Prepare(release, prefs.Folder, temp, (text, value) => {
                if (cancelled) throw new OperationCanceledException();
                Report(text, value / 2);
            }));
            if (cancelled) throw new OperationCanceledException();
            plan = await Task.Run(() => UpdateEngine.Inspect(prefs.Folder, Path.Combine(temp, release.Zip),
                (text, value) => {
                    if (cancelled) throw new OperationCanceledException();
                    Report(text, 50 + value / 5);
                }));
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
            if (release.BaseHash == null) await Task.Run(() => UpdateEngine.Install(plan, destination, progress));
            else await Task.Run(() => UpdateEngine.InstallInPlace(plan, progress, release.BaseHash));
            bool saved = prefs.Save(destination, false, release);
            Reset();
            Status("Update complete", saved ? "Your game is ready to play." :
                "Your game is ready. Choose the new folder next time you check for updates.", ActionKind.Open, "Open game folder");
        }
    }
}
