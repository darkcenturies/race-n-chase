using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net;
using System.Reflection;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: AssemblyTitle("Race’n’Chase Updater")]
[assembly: AssemblyVersion("1.0.4.0")]
[assembly: AssemblyProduct("Race’n’Chase")]

namespace RaceNChase.Updater
{
    internal sealed class Updater : Form
    {
        static readonly Color Ink = Color.FromArgb(21, 22, 25), Paper = Color.FromArgb(248, 247, 244),
            Field = Color.FromArgb(43, 45, 50), Soft = Color.FromArgb(186, 190, 197),
            Gold = Color.FromArgb(255, 190, 64);
        enum ActionKind { Check, Pick, Update, Continue, Open, Save, Cancel, None }
        readonly Preferences prefs;
        readonly Label title, message, folder;
        readonly Button primary, options, secondary;
        readonly Panel home, settings, review, track, fill;
        readonly TextBox warnings;
        readonly CheckBox previews;
        readonly Font strong = new Font("Segoe UI Semibold", 10.5f);
        readonly Font large = new Font("Segoe UI Semibold", 18);
        ActionKind action;
        bool playAfter;
        Release release;
        Plan plan;
        string download, chosen, destination;
        bool busy, closeAfter, canCancel;
        volatile bool cancelled;

        [STAThread]
        static void Main(string[] args)
        {
            if (SelfUpdate.HandleCommandLine(args)) return;
            Application.EnableVisualStyles();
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

        Label Line(Control parent, string text, int x, int y, int w, int h, Font font, bool centered = false)
        {
            return Put(parent, new Label { Text = text, AutoEllipsis = true, UseMnemonic = false, Font = font,
                ForeColor = font == Font ? Soft : Paper,
                TextAlign = centered ? ContentAlignment.MiddleCenter : ContentAlignment.MiddleLeft }, x, y, w, h);
        }

        Button Link(Control parent, string text, int x, int y, int w)
        {
            var button = Put(parent, new Button { Text = text, FlatStyle = FlatStyle.Flat, ForeColor = Soft,
                BackColor = Ink, Cursor = Cursors.Hand, UseMnemonic = false }, x, y, w, 34);
            button.FlatAppearance.BorderSize = 0;
            button.FlatAppearance.MouseOverBackColor = Field;
            return button;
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
            Font = new Font("Segoe UI", 10);
            BackColor = Ink;
            ForeColor = Paper;
            ClientSize = new Size(440, 300);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);

            home = Put(this, new Panel(), 0, 0, 440, 213);
            options = Link(home, "Settings", 342, 10, 86);
            options.Click += delegate { ShowSettings(); };
            Put(home, new PictureBox { Image = GameArt(), SizeMode = PictureBoxSizeMode.Zoom,
                AccessibleName = "Race’n’Chase" }, 184, 32, 72, 72);
            title = Line(home, "", 12, 118, 416, 40, large, true);
            message = Line(home, "", 22, 159, 396, 48, Font, true);

            settings = Put(this, new Panel { Visible = false }, 0, 0, 440, 213);
            Line(settings, "Settings", 26, 13, 270, 42, large);
            Line(settings, "Game folder", 28, 62, 280, 24, strong);
            folder = Line(settings, "", 28, 86, 290, 40, Font);
            var change = Link(settings, "Change…", 320, 89, 98);
            change.Click += delegate { PickFolder(); };
            previews = Put(settings, new CheckBox { Text = "Include pre-releases" }, 30, 133, 340, 32);
            var notes = Link(settings, "View releases on GitHub", 16, 171, 166);
            notes.Click += delegate { Open("https://github.com/" + GitHubReleases.Repo + "/releases"); };

            review = Put(this, new Panel { Visible = false }, 0, 0, 440, 213);
            Line(review, "Before you update", 26, 14, 400, 40, large);
            Line(review, "Review these changes before continuing.", 28, 56, 390, 27, Font);
            warnings = Put(review, new TextBox { ReadOnly = true, Multiline = true, BorderStyle = BorderStyle.None,
                ScrollBars = ScrollBars.Vertical, BackColor = Ink, ForeColor = Soft, AccessibleName = "Update warnings" },
                30, 98, 380, 106);

            primary = Put(this, new Button { FlatStyle = FlatStyle.Flat, BackColor = Gold, ForeColor = Ink,
                Cursor = Cursors.Hand, Font = strong, UseMnemonic = false }, 117, 223, 206, 44);
            primary.FlatAppearance.BorderSize = 0;
            primary.FlatAppearance.MouseOverBackColor = Color.FromArgb(255, 205, 103);
            primary.Click += async delegate { await Advance(); };
            secondary = Link(this, "Cancel", 24, 228, 90);
            secondary.Click += async delegate {
                if (busy) return;
                if (action == ActionKind.Update) { playAfter = false; await Run(DownloadAndInstall); }
                else { Reset(); await Check(); }
            };
            track = Put(this, new Panel { BackColor = Field, Visible = false }, 56, 213, 328, 4);
            fill = new Panel { Dock = DockStyle.Left, Width = 0, BackColor = Gold };
            track.Controls.Add(fill);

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
            home.Visible = panel == home;
            settings.Visible = panel == settings;
            review.Visible = panel == review;
            secondary.Visible = panel != home || next == ActionKind.Update;
            secondary.Text = next == ActionKind.Update ? "Update only" : "Cancel";
            options.Visible = !busy;
            track.Visible = false;
            primary.Visible = next != ActionKind.None;
            primary.UseMnemonic = false;
            primary.Text = button;
            primary.Top = ClientSize.Height - primary.Height * 7 / 4;
            primary.Left = (ClientSize.Width - primary.Width) / 2;
            if (panel != home) primary.Left = ClientSize.Width - primary.Width - secondary.Left;
            action = next;
            AcceptButton = next == ActionKind.None || next == ActionKind.Continue ? null : primary;
        }

        void Status(string heading, string body, ActionKind next, string button)
        {
            title.Text = heading;
            message.Text = body;
            View(home, next, button);
        }

        void ShowSettings()
        {
            chosen = prefs.Folder;
            folder.Text = String.IsNullOrEmpty(chosen) ? "Choose your game folder" : chosen;
            previews.Checked = prefs.Previews;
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
                    if (PickFolder()) { prefs.Save(chosen, prefs.Previews); await Check(); }
                    break;
                case ActionKind.Save:
                    if (!Preferences.Valid(chosen) && !PickFolder()) return;
                    prefs.Save(chosen, previews.Checked);
                    await Check();
                    break;
                case ActionKind.Open: Open(destination); break;
                case ActionKind.Check: await Check(); break;
                case ActionKind.Update: playAfter = true; await Run(DownloadAndInstall); break;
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
                options.Visible = true;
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
                Status("Where’s the game?", "Choose your Race’n’Chase folder to check for updates.",
                    ActionKind.Pick, "Choose game folder");
                return;
            }
            Status("Checking for updates…", "", ActionKind.None, "");
            release = await Task.Run(() => GitHubReleases.Find(prefs.Previews));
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
            message.Text = "Checking your game and mods";
            string temp = NewDownload();
            bool matches;
            try { matches = await Task.Run(() => GitHubReleases.Matches(release, temp, prefs.Folder)); }
            finally { Cleanup(); }
            if (matches)
            {
                Status("You’re up to date", "You have " + release.Tag + ".", ActionKind.Check, "Check again");
                return;
            }
            if (prefs.IsOlder(release))
            {
                Status("You have a newer version", "Install " + release.Tag + " in a separate folder?",
                    ActionKind.Update, "Install older & play");
                return;
            }
            await Task.Run(() => GitHubReleases.PlanUpdate(release, prefs.Folder));
            long bytes = release.DownloadSize;
            string size = bytes < 1048576 ? String.Format("{0:N0} KB", Math.Ceiling(bytes / 1024.0)) :
                String.Format("{0:N1} MB", bytes / 1048576.0);
            string label = release.Route.Length == 1 ? "Patch " + release.Route[0].Versions :
                release.Route.Length > 1 ? release.Route.Length + " patches" : "Full package";
            string notes = release.Notes ?? (release.BaseHash == null ? "Installs in a separate folder." : "Updates your existing game folder.");
            Status(release.Preview ? "Preview available" : "Update available", label + "   ·   " + size +
                "\r\n" + notes, ActionKind.Update, "Update & play Story");
        }

        void Report(string text, int percent)
        {
            if (InvokeRequired) { Invoke(new Action<string, int>(Report), text, percent); return; }
            message.Text = text;
            fill.Width = track.ClientSize.Width * percent / 100;
            track.Visible = true;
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
            bool saved = prefs.Save(destination, prefs.Previews, release);
            Reset();
            Status("Update complete", saved ? "Your game is ready to play." :
                "Your game is ready. Choose the new folder next time you check for updates.", ActionKind.Open, "Open game folder");
            if (playAfter && !closeAfter)
            {
                try
                {
                    Process.Start(new ProcessStartInfo(Path.Combine(destination, "re3.exe"), "--story")
                        { WorkingDirectory = destination, UseShellExecute = false });
                }
                catch (Exception ex) { Status("Updated, launch failed", ex.Message, ActionKind.Open, "Open game folder"); }
            }
        }
    }
}
