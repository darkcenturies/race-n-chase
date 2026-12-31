using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Text;
using System.Windows.Forms;

namespace GtaCollection
{
    static class ModPriorities
    {
        internal const int Default = 50;

        // The loader installs in ascending priority and normalized folder order.
        // A later provider replaces an earlier provider of the same resource.
        internal static string Folder(Mod mod)
        {
            string path = mod.AssetRoot;
            if (String.IsNullOrEmpty(path)) return mod.Id;
            if (String.Equals(Path.GetFileName(path), "files", StringComparison.OrdinalIgnoreCase))
                path = Path.GetDirectoryName(path);
            return Path.GetFileName(path) ?? mod.Id;
        }

        internal static IOrderedEnumerable<Mod> Ordered(IEnumerable<Mod> mods)
        {
            return mods.Where(m => m.Priority != 0).OrderBy(m => m.Priority)
                .ThenBy(Folder, StringComparer.OrdinalIgnoreCase).ThenBy(m => m.Id, StringComparer.Ordinal);
        }

        internal static bool Wins(Mod candidate, Mod current)
        {
            int order = StringComparer.OrdinalIgnoreCase.Compare(Folder(candidate), Folder(current));
            if (order == 0) order = StringComparer.Ordinal.Compare(candidate.Id, current.Id);
            return candidate.Priority > current.Priority || (candidate.Priority == current.Priority && order > 0);
        }

        static string Settings(Edition edition)
        {
#if PORTABLE_BETA
            return Path.Combine(PortableBeta.Folder(edition.Name), "mod-priorities.txt");
#else
            return Path.Combine(Collection.Root, "profiles", edition.Name, "mod-priorities.txt");
#endif
        }

        static string[] Lines(string file)
        {
            return File.Exists(file) ? File.ReadAllLines(file) : new string[0];
        }

        internal static void Load(Edition edition, List<Mod> mods)
        {
            var values = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            bool beta = PortableBeta.Active(edition);
            foreach (string line in beta ? PortableBeta.Priorities(edition) : Lines(Settings(edition)))
            {
                string[] pair = line.Split('=');
                int number;
                if (pair.Length == 2 && int.TryParse(pair[1], out number))
                    values[pair[0].Trim()] = Math.Max(0, Math.Min(number, 100));
            }
            foreach (Mod mod in mods)
            {
                int value;
                // Older Beta profiles have no station entry. Keep the tower, banks
                // and collision together above Portland (99) and Mixed Lighting (85).
                if (!values.TryGetValue(mod.Id, out value) && !values.TryGetValue(Folder(mod), out value))
                    value = beta && mod.Id == "torrington-early-hq" ? 100 : Default;
                mod.Priority = value;
            }
        }

        static void Write(string file, IEnumerable<string> lines)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            string temp = file + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                File.WriteAllLines(temp, lines, new UTF8Encoding(false));
                if (File.Exists(file)) File.Replace(temp, file, null);
                else File.Move(temp, file);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        internal static void Save(Edition edition, Mod mod, int value)
        {
            if (value < 0 || value > 100) throw new ArgumentOutOfRangeException("value");
            SaveChanges(edition, new Dictionary<Mod, int> { { mod, value } });
            mod.Priority = value;
        }

        internal static void SaveChanges(Edition edition, Dictionary<Mod,int> changes)
        {
            var edits = changes.ToDictionary(pair => pair.Key.Id, pair => pair.Value, StringComparer.OrdinalIgnoreCase);
            if (PortableBeta.Active(edition))
            {
                PortableBeta.SetPriorities(edition, edits);
                return;
            }
            string file = Settings(edition);
            Write(file, Lines(file).Where(s => !edits.ContainsKey(s.Split('=')[0].Trim()))
                .Concat(edits.Select(p => p.Key + "=" + p.Value)));
        }

        // Native components can share a mount. Mod Loader sees one folder,
        // so resolve its internal file conflicts first, then rank the folder.
        internal static void StageNative(string scratch, IEnumerable<Mod> enabled)
        {
            string file = Path.Combine(scratch, "modloader", "modloader.ini");
            if (!File.Exists(file)) return;
            var mounts = enabled.GroupBy(m => String.IsNullOrEmpty(m.MountAs) ? m.NativeFolder : m.MountAs,
                StringComparer.OrdinalIgnoreCase).Where(g => !String.IsNullOrEmpty(g.Key) && g.Any(m => m.Priority != 50))
                .ToDictionary(g => g.Key, g => g.Max(m => m.Priority), StringComparer.OrdinalIgnoreCase);
            if (mounts.Count == 0) return;
            const string section = "[Profiles.Default.Priority]";
            var lines = Lines(file).ToList();
            int start = lines.FindIndex(s => s.Trim().Equals(section, StringComparison.OrdinalIgnoreCase));
            if (start < 0) { start = lines.Count; lines.Add(section); }
            int index = start + 1;
            while (index < lines.Count && !lines[index].TrimStart().StartsWith("["))
            {
                if (mounts.ContainsKey(lines[index].Split('=')[0].Trim())) lines.RemoveAt(index);
                else index++;
            }
            lines.InsertRange(index, mounts.Select(p => p.Key + "=" + p.Value));
            Write(file, lines);
        }

        static string Title(Edition edition)
        {
            if (edition.IsBetaStory) return "GTA III Beta (Story)";
            return edition.Name == "GTA III Beta" ? "Demo" : edition.Name;
        }

        internal static Form Editor(Edition initial)
        {
            var form = new Form { Text = "GTA Forever Collection  вЂў  Mod Priorities", StartPosition = FormStartPosition.CenterScreen,
                Font = SystemFonts.MessageBoxFont, AutoScaleMode = AutoScaleMode.Dpi, ClientSize = new Size(850, 560),
                MinimumSize = new Size(720, 440) };
            var edition = new ComboBox { Name = "Edition", DropDownStyle = ComboBoxStyle.DropDownList };
            var search = new TextBox { Name = "Search" };
            var list = new ListView { Name = "Mods", View = View.Details, FullRowSelect = true,
                HideSelection = false, MultiSelect = false, ShowItemToolTips = true };
            list.Columns.Add("Mod", 375);
            list.Columns.Add("Pack or source", 290);
            list.Columns.Add("Priority", 90, HorizontalAlignment.Right);
            var number = new NumericUpDown { Name = "Priority", Minimum = 0, Maximum = 100, Value = 50 };
            var save = new Button { Name = "Save", Text = "Save priority", Enabled = false };
            var reset = new Button { Name = "Reset", Text = "Reset to 50", Enabled = false };
            var status = new Label { AutoEllipsis = true, TextAlign = ContentAlignment.MiddleLeft };
            var close = new Button { Text = "Close", DialogResult = DialogResult.Cancel };
            form.CancelButton = close;
            Action<Control, int, int, int, int, AnchorStyles> add = (c, x, y, w, h, anchor) => {
                c.SetBounds(x, y, w, h);
                c.Anchor = anchor;
                form.Controls.Add(c);
            };
            var top = AnchorStyles.Left | AnchorStyles.Top;
            var bottom = AnchorStyles.Left | AnchorStyles.Bottom;
            var right = AnchorStyles.Right;
            add(new Label { Text = "Game" }, 18, 19, 52, 22, top);
            add(edition, 70, 15, 260, 28, top);
            add(new Label { Text = "Search" }, 355, 19, 65, 22, top);
            add(search, 420, 15, 410, 28, top | right);
            add(new Label { Text = "Higher numbers win file conflicts on the next launch. Default is 50. Zero disables a mod." },
                18, 54, 815, 30, top | right);
            add(list, 18, 85, 812, 380, top | bottom | right);
            add(new Label { Text = "Priority" }, 18, 486, 66, 24, bottom);
            add(number, 84, 482, 74, 26, bottom);
            add(save, 172, 478, 128, 32, bottom);
            add(reset, 311, 478, 118, 32, bottom);
            add(close, 724, 478, 106, 32, AnchorStyles.Bottom | right);
            add(status, 18, 518, 812, 28, bottom | right);
            var mods = new List<Mod>();
#if PORTABLE_BETA
            form.Text = "GTA III Beta  •  Mod Priorities";
            var choices = Collection.Editions.Where(item => item.ContentPreset == "GTA III Beta").ToArray();
#else
            var choices = Collection.Editions.Concat(Collection.CleanEditions).ToArray();
#endif
            Func<Edition> current = () => choices[edition.SelectedIndex];
            Action refresh = () => {
                list.BeginUpdate();
                list.Items.Clear();
                save.Enabled = reset.Enabled = false;
                string term = search.Text.Trim();
                foreach (Mod m in mods)
                {
                    string source = m.PackName ?? m.Scope;
                    if ((m.Name + " " + source + " " + m.Id).IndexOf(term, StringComparison.OrdinalIgnoreCase) < 0) continue;
                    list.Items.Add(new ListViewItem(new[] { m.Name, source, m.Priority.ToString() }) { Tag = m, ToolTipText = m.Id });
                }
                list.EndUpdate();
                status.Text = list.Items.Count + " mods listed, including disabled mods.";
            };
            edition.Items.AddRange(choices.Select(Title).ToArray());
            edition.SelectedIndexChanged += delegate {
                mods.Clear();
                try { mods = Collection.Discover(current()); refresh(); }
                catch (Exception ex) { refresh(); status.Text = ex.Message; }
            };
            search.TextChanged += delegate { refresh(); };
            list.SelectedIndexChanged += delegate {
                save.Enabled = reset.Enabled = list.SelectedItems.Count == 1;
                if (save.Enabled)
                {
                    var mod = (Mod)list.SelectedItems[0].Tag;
                    number.Value = mod.Priority;
                    status.Text = mod.Name + "   /   " + mod.Id;
                }
            };
            Action<int> apply = value => {
                if (list.SelectedItems.Count != 1) return;
                var row = list.SelectedItems[0];
                var mod = (Mod)row.Tag;
                try
                {
                    Save(current(), mod, value);
                    row.SubItems[2].Text = value.ToString();
                    number.Value = value;
                    status.Text = "Saved " + mod.Name + " at " + value + " for " + Title(current()) + ".";
                }
                catch (Exception ex) { status.Text = ex.Message; }
            };
            save.Click += delegate { apply((int)number.Value); };
            reset.Click += delegate { apply(50); };
            edition.SelectedIndex = Array.IndexOf(choices, initial);
            return form;
        }
    }
}
