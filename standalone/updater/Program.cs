using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

[assembly: System.Reflection.AssemblyTitle("Race’n’Chase Updater")]
[assembly: System.Reflection.AssemblyProduct("Race’n’Chase")]

namespace RaceNChase.Updater
{
    internal sealed class Updater : Form
    {
        static readonly Color Ink = Color.FromArgb(22, 23, 26), Paper = Color.FromArgb(246, 245, 240),
            Field = Color.FromArgb(39, 41, 46), Soft = Color.FromArgb(186, 190, 197),
            Gold = Color.FromArgb(255, 190, 64);
        readonly TextBox installed, target, details;
        readonly Label state, status, caption, channel, edition;
        readonly Panel bar, track;
        readonly Button browse, notes, confirm, back;
        readonly CheckBox trust, previews;
        Release release;
        string download;
        volatile bool cancelled;
        bool downloading;
        Plan plan;
        bool busy, finished;

        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new Updater());
        }

        T Put<T>(T control, int x, int y, int width, int height) where T : Control
        {
            control.SetBounds(x, y, width, height);
            Controls.Add(control);
            return control;
        }

        Label Heading(string text, int x, int y, int w, int h, float size, Color color)
        {
            return Put(new Label { Text = text, ForeColor = color, UseMnemonic = false,
                TextAlign = ContentAlignment.MiddleLeft, Font = new Font("Segoe UI Semibold", size) }, x, y, w, h);
        }

        TextBox PathField(string label, int top, int width)
        {
            Heading(label, 30, top, 610, 22, 10, Paper);
            var container = Put(new Panel { BackColor = Field }, 30, top + 26, width, 36);
            var box = new TextBox { AccessibleName = label, BorderStyle = BorderStyle.None,
                BackColor = Field, ForeColor = Paper, MaxLength = 255 };
            box.SetBounds(11, 8, width - 22, 20);
            container.Controls.Add(box);
            return box;
        }

        Button Press(string title, int x, int y, int width, bool primary = false)
        {
            var button = Put(new Button { Text = title, FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI Semibold", 10), UseVisualStyleBackColor = false,
                BackColor = primary ? Gold : Field, ForeColor = primary ? Ink : Paper }, x, y, width, 36);
            button.FlatAppearance.BorderSize = 0;
            return button;
        }

        internal Updater()
        {
            SuspendLayout();
            Text = "Race’n’Chase Updater";
            AutoScaleDimensions = new SizeF(96, 96);
            AutoScaleMode = AutoScaleMode.Dpi;
            Font = new Font("Segoe UI", 10);
            BackColor = Ink;
            ForeColor = Paper;
            ClientSize = new Size(704, 624);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
            Put(new PictureBox { Image = Icon.ToBitmap(), SizeMode = PictureBoxSizeMode.Zoom }, 28, 22, 54, 54);
            Heading("Race’n’Chase", 96, 16, 334, 39, 20, Paper);
            Heading("WINDOWS UPDATER", 99, 52, 300, 21, 9, Gold);
            state = Heading("01    Check for updates", 402, 25, 272, 42, 12, Soft);
            state.TextAlign = ContentAlignment.MiddleRight;
            Put(new Panel { BackColor = Field }, 30, 91, 644, 1);

            installed = PathField("Current installation", 106, 528);
            browse = Press("Browse…", 568, 132, 106);
            channel = Heading("GitHub Releases", 30, 180, 640, 24, 10, Paper);
            edition = Heading("", 30, 207, 460, 36, 10, Soft);
            edition.Visible = false;
            previews = Put(new CheckBox { Text = "Include pre-releases" }, 32, 207, 375, 36);
            notes = Press("View releases", 519, 207, 155);
            target = PathField("New folder beside the current installation", 256, 644);
            caption = Heading("Ready to check GitHub", 30, 334, 644, 24, 10, Gold);
            details = Put(new TextBox { Multiline = true, ReadOnly = true, BackColor = Ink, ForeColor = Soft,
                BorderStyle = BorderStyle.None, ScrollBars = ScrollBars.Vertical, AccessibleName = "Release details",
                Text = "Close the game. We’ll compare your installation with the latest release from " +
                    GitHubReleases.Repo + ".\r\n\r\nYou can review the download before installing. " +
                    "Your original game and saves stay in place for rollback." }, 32, 365, 642, 108);
            trust = Put(new CheckBox { Text = "I’ve reviewed this release and want to install it in the new folder.",
                FlatStyle = FlatStyle.Standard, Visible = false }, 31, 478, 643, 30);
            status = Heading("Stable releases only", 30, 518, 644, 24, 10, Soft);
            track = Put(new Panel { BackColor = Field }, 30, 549, 644, 4);
            bar = new Panel { Dock = DockStyle.Left, Width = 0, BackColor = Gold };
            track.Controls.Add(bar);
            back = Press("Back", 30, 570, 108);
            back.Visible = false;
            confirm = Press("Check for updates", 482, 570, 192, true);
            AcceptButton = confirm;
            installed.TextChanged += delegate { SuggestFolder(); };
            browse.Click += delegate {
                using (var dialog = new FolderBrowserDialog { Description = "Select the folder containing re3.exe",
                    SelectedPath = installed.Text, ShowNewFolderButton = false })
                    if (dialog.ShowDialog(this) == DialogResult.OK) installed.Text = dialog.SelectedPath;
            };
            notes.Click += delegate {
                try { Process.Start(release == null ? "https://github.com/" + GitHubReleases.Repo + "/releases" : release.Page); }
                catch (Exception ex) { details.Text = ex.Message; }
            };
            previews.CheckedChanged += delegate {
                Report(previews.Checked ? "Stable releases and pre-releases" : "Stable releases only", 0);
                caption.Text = "Ready to check GitHub";
                details.Text = "The next check will use your selected release channel.";
            };
            trust.CheckedChanged += delegate { ControlsForStep(); };
            confirm.Click += async delegate { await Advance(); };
            back.Click += delegate {
                if (finished) { Close(); return; }
                if (downloading) { cancelled = true; back.Enabled = false; return; }
                ResetReview();
                caption.Text = "Ready to check GitHub";
                details.Text = "Select the installation to compare against GitHub Releases.";
                Report("Ready", 0);
                ControlsForStep();
            };
            FormClosing += delegate(object sender, FormClosingEventArgs e) {
                if (busy && e.CloseReason == CloseReason.UserClosing) e.Cancel = true;
            };
            string usual = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), @"Games\Race-n-Chase");
            string local = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            if (File.Exists(Path.Combine(local, "re3.exe"))) installed.Text = local;
            else if (File.Exists(Path.Combine(usual, "re3.exe"))) installed.Text = usual;
            ResumeLayout(true);
        }

        void SuggestFolder()
        {
            string root = installed.Text.Trim().TrimEnd('\\', '/');
            target.Text = "";
            if (root.Length < 4 || root[1] != ':' || root[2] != '\\') return;
            string name = root + " - Updated", candidate = name;
            int i = 2;
            while (Directory.Exists(candidate) || File.Exists(candidate)) candidate = name + " (" + i++ + ")";
            target.Text = candidate;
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
                    Directory.Delete(download);
                }
            }
            catch (IOException) { status.Text = "Unable to remove temporary download " + download; }
            catch (UnauthorizedAccessException) { status.Text = "Unable to remove temporary download " + download; }
            download = null;
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            Cleanup();
            base.OnFormClosed(e);
        }

        void ResetReview()
        {
            Cleanup();
            release = null;
            plan = null;
            trust.Checked = false;
            details.Font = Font;
        }

        void ControlsForStep()
        {
            installed.ReadOnly = busy || release != null;
            target.ReadOnly = busy || finished;
            browse.Visible = previews.Visible = !installed.ReadOnly;
            edition.Visible = installed.ReadOnly;
            edition.Text = release == null ? GitHubReleases.Repo :
                (release.Preview ? "Pre-release   " : "Stable   ") + release.Tag;
            notes.Text = release == null ? "View releases" : "Release notes";
            back.Visible = release != null;
            back.Enabled = !busy || downloading;
            back.Text = finished ? "Close" : downloading ? "Cancel" : "Back";
            trust.Visible = plan != null && !finished;
            trust.Enabled = !busy;
            state.Text = finished ? "04    Installed" : plan != null ? "03    Review changes" :
                release != null ? "02    Download" : "01    Check for updates";
            confirm.Text = finished ? "Open new folder" : plan != null ? "Install new copy" :
                release != null ? "Download and review" : "Check for updates";
            confirm.Enabled = !busy && (finished || plan == null || trust.Checked);
            confirm.BackColor = confirm.Enabled ? Gold : Soft;
        }

        void Report(string message, int value)
        {
            if (InvokeRequired) { Invoke(new Action<string, int>(Report), message, value); return; }
            status.Text = message;
            bar.Width = track.ClientSize.Width * value / 100;
        }

        async Task CheckFeed(string root)
        {
            if (!File.Exists(Path.Combine(root, "re3.exe")) || !File.Exists(Path.Combine(root, @"modloader\.data\layout.gz")))
                throw new IOException("Choose the Race’n’Chase installation containing re3.exe and modloader.");
            bool preview = previews.Checked;
            Report("Checking GitHub Releases…", 0);
            release = await Task.Run(() => GitHubReleases.Find(preview));
            if (release == null)
            {
                caption.Text = preview ? "No player release is available" : "No stable player release is available";
                details.Text = "GitHub returned no matching Windows build for this channel.\r\n\r\n" +
                    (preview ? "You can check again after a release is published." :
                    "To check for beta builds, select Include pre-releases and check again.");
                Report("Checked " + GitHubReleases.Repo, 100);
                return;
            }
            Report("Comparing the engine and mod pack with " + release.Tag, 50);
            bool matches;
            string temp = NewDownload();
            try { matches = await Task.Run(() => GitHubReleases.Matches(release, temp, root)); }
            finally { Cleanup(); }
            if (matches)
            {
                caption.Text = "You’re up to date";
                details.Text = "The engine and bundled files match " + release.Tag + ".";
                release = null;
                Report("Checked " + GitHubReleases.Repo, 100);
                return;
            }
            caption.Text = "A different build is available";
            details.Text = String.Format("{0}    •    {1:N0} MB\r\n\r\nCheck the release notes before downloading. " +
                "A custom installation can differ from the latest published build.", release.Tag, Math.Ceiling(release.Size / 1048576.0));
            Report("Ready to download from GitHub", 100);
        }

        async Task Review(string root)
        {
            string temp = NewDownload();
            cancelled = false;
            downloading = true;
            ControlsForStep();
            Report("Requesting release files…", 0);
            try
            {
                await Task.Run(() => GitHubReleases.Download(release, temp, (message, value) => {
                    if (cancelled) throw new OperationCanceledException();
                    Report(message, value * 7 / 10);
                }));
                if (cancelled) throw new OperationCanceledException();
            }
            finally { downloading = false; ControlsForStep(); }
            plan = await Task.Run(() => UpdateEngine.Inspect(root, Path.Combine(temp, release.Zip),
                (message, value) => Report(message, 70 + value * 3 / 10)));
            caption.Text = plan.Summary;
            details.Font = new Font("Consolas", 10);
            details.Text = "SHA-256  " + plan.PackageHash + "\r\n\r\n" +
                (plan.Warnings.Length == 0 ? "No migration conflicts found." : String.Join("\r\n", plan.Warnings));
            Report(plan.Warnings.Length == 0 ? "Ready for review" : plan.Warnings.Length == 1 ?
                "Review the warning before installing" : "Review " + plan.Warnings.Length + " warnings before installing", 100);
        }

        internal async Task Advance()
        {
            if (busy) return;
            string root = installed.Text.Trim(), folder = target.Text.Trim();
            busy = true;
            ControlsForStep();
            try
            {
                if (finished)
                {
                    if (Directory.Exists(folder)) Process.Start(new ProcessStartInfo(folder) { UseShellExecute = true });
                    return;
                }
                if (release == null) await CheckFeed(root);
                else if (plan == null) await Review(root);
                else if (trust.Checked)
                {
                    await Task.Run(() => UpdateEngine.Install(plan, folder, Report));
                    finished = true;
                    caption.Text = "Your new copy is ready";
                    details.Font = Font;
                    details.Text = "Launch re3.exe or a profile shortcut in the new folder. " +
                        "Check your saves and mods before retiring the original copy.\r\n\r\n" +
                        "To roll back, close the game and use your original folder. New saves stay in the new copy.";
                    Cleanup();
                }
            }
            catch (OperationCanceledException)
            {
                Cleanup();
                Report("Download cancelled", 0);
            }
            catch (Exception ex)
            {
                if (!finished) ResetReview();
                caption.Text = finished ? "Could not open the folder" : "Could not finish this step";
                details.Text = ex.Message;
                Report("Your original installation is unchanged", 0);
            }
            finally
            {
                busy = false;
                ControlsForStep();
            }
        }
    }
}
