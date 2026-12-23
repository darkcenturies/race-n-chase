using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace GtaCollection
{
    static class FrontendText
    {
        static readonly Encoding KeyEncoding = Encoding.GetEncoding(28591);

        sealed class MainTable
        {
            public readonly byte[] Bytes;
            public readonly int Start, End, TextOffset, TextLength, TableLength;
            public readonly SortedDictionary<string, int> Keys = new SortedDictionary<string, int>(StringComparer.Ordinal);

            public MainTable(byte[] bytes)
            {
                Bytes = bytes;
                if (Tag(bytes, 0) == "TABL")
                {
                    TableLength = Length(bytes, 0, "TABL");
                    if (TableLength % 12 != 0) throw new InvalidDataException("Invalid Vice City GXT table index.");
                    for (int i = 8; i < 8 + TableLength; i += 12)
                        if (Key(bytes, i) == "MAIN") Start = BitConverter.ToInt32(bytes, i + 8);
                    if (Start < 8 + TableLength) throw new InvalidDataException("Missing Vice City GXT MAIN table.");
                }
                int keyLength = Length(bytes, Start, "TKEY");
                if (keyLength % 12 != 0) throw new InvalidDataException("Invalid GXT keys.");
                int textBlock = Start + 8 + keyLength;
                TextLength = Length(bytes, textBlock, "TDAT");
                TextOffset = textBlock + 8;
                End = TextOffset + TextLength;
                for (int i = Start + 8; i < textBlock; i += 12)
                {
                    int offset = BitConverter.ToInt32(bytes, i);
                    if (offset < 0 || offset >= TextLength || offset % 2 != 0)
                        throw new InvalidDataException("Invalid GXT string offset.");
                    Keys.Add(Key(bytes, i + 4), offset);
                }
            }

            public void CopyText(string name, Stream to)
            {
                int start = TextOffset + Keys[name];
                for (int end = start; end < End - 1; end += 2)
                    if (Bytes[end] == 0 && Bytes[end + 1] == 0)
                    {
                        to.Write(Bytes, start, end + 2 - start);
                        return;
                    }
                throw new InvalidDataException("Unterminated GXT string: " + name);
            }
        }

        static string Tag(byte[] bytes, int position)
        {
            return position >= 0 && position <= bytes.Length - 8 ? Encoding.ASCII.GetString(bytes, position, 4) : "";
        }

        static int Length(byte[] bytes, int position, string tag)
        {
            if (Tag(bytes, position) != tag) throw new InvalidDataException("Missing GXT " + tag + " block.");
            int length = BitConverter.ToInt32(bytes, position + 4);
            if (length < 0 || length > bytes.Length - position - 8)
                throw new InvalidDataException("Invalid GXT " + tag + " length.");
            return length;
        }

        static string Key(byte[] bytes, int position)
        {
            return KeyEncoding.GetString(bytes, position, 8).Split('\0')[0];
        }

        public static bool RestoreMissingLabels(string overlay, string original, string destination)
        {
            byte[] data = File.ReadAllBytes(overlay);
            string format = Tag(data, 0);
            if (format != "TKEY" && format != "TABL") return false;
            var mod = new MainTable(data);
            var retail = new MainTable(File.ReadAllBytes(original));
            var missing = retail.Keys.Keys.Where(key => key.StartsWith("FE", StringComparison.Ordinal) &&
                !mod.Keys.ContainsKey(key)).ToArray();
            if (missing.Length == 0) return false;

            using (var texts = new MemoryStream())
            {
                texts.Write(data, mod.TextOffset, mod.TextLength);
                foreach (string key in missing)
                {
                    mod.Keys.Add(key, (int)texts.Position);
                    retail.CopyText(key, texts);
                }
                WriteTable(mod, texts, destination);
            }
            return true;
        }

        // A live language table takes priority over the story's mounted American text.
        // Fill only the campaign-specific bridge prompt, keeping any local translation.
        internal static void StageCampaignHelp(string scratch, string nativeFolder)
        {
            const string key = "FALPHA1";
            string live = Path.Combine(scratch, "collection-live", "world-language");
            string story = Path.Combine(scratch, "modloader", nativeFolder, "world", "text", "american.gxt");
            if (!Directory.Exists(live) || !File.Exists(story)) return;
            var campaign = new MainTable(File.ReadAllBytes(story));
            if (!campaign.Keys.ContainsKey(key)) return;
            foreach (string file in Directory.GetFiles(live, "*.gxt"))
            {
                var selected = new MainTable(File.ReadAllBytes(file));
                if (selected.Keys.ContainsKey(key)) continue;
                using (var texts = new MemoryStream())
                {
                    texts.Write(selected.Bytes, selected.TextOffset, selected.TextLength);
                    selected.Keys.Add(key, (int)texts.Position);
                    campaign.CopyText(key, texts);
                    if (selected.Bytes.Length - selected.TextLength + texts.Position + 12 > 0x40000)
                        throw new InvalidDataException("Campaign help exceeds the GTA III language file limit.");
                    // StageLiveFiles creates private copies for both switch positions.
                    WriteTable(selected, texts, file);
                }
            }
        }

        // Preserve the retail dialogue for shared mission keys, with the selected
        // overlay's frontend labels and its own additional keys.
        internal static void MergeRetailStory(string original, string overlay, string destination, string onlyKey = null)
        {
            var retail = new MainTable(File.ReadAllBytes(original));
            var selected = new MainTable(File.ReadAllBytes(overlay));
            if (onlyKey != null && !selected.Keys.ContainsKey(onlyKey))
                throw new InvalidDataException("Missing mission text " + onlyKey);
            int originalKeys = retail.Keys.Count;
            using (var texts = new MemoryStream())
            {
                texts.Write(retail.Bytes, retail.TextOffset, retail.TextLength);
                foreach (string key in selected.Keys.Keys)
                {
                    if (onlyKey != null && key != onlyKey) continue;
                    bool exists = retail.Keys.ContainsKey(key);
                    if (exists && !key.StartsWith("FE", StringComparison.Ordinal)) continue;
                    int offset = (int)texts.Position;
                    selected.CopyText(key, texts);
                    // The pinned GTA III reader reserves 256 KiB for the whole GXT.
                    if (retail.Bytes.Length - retail.TextLength + texts.Position +
                        (retail.Keys.Count - originalKeys + (exists ? 0 : 1)) * 12 > 0x40000)
                    {
                        if (onlyKey != null) throw new InvalidDataException("Mission text exceeds the GXT limit.");
                        texts.SetLength(offset);
                        texts.Position = offset;
                        continue;
                    }
                    retail.Keys[key] = offset;
                }
                WriteTable(retail, texts, destination);
            }
        }

        static void WriteTable(MainTable table, MemoryStream texts, string destination)
        {
            byte[] data = table.Bytes;
            int keyBytes = table.Keys.Count * 12;
            int shift = 16 + keyBytes + (int)texts.Length - (table.End - table.Start);
            if (table.TableLength != 0)
                for (int i = 8; i < 8 + table.TableLength; i += 12)
                {
                    int offset = BitConverter.ToInt32(data, i + 8);
                    if (offset >= table.End) BitConverter.GetBytes(offset + shift).CopyTo(data, i + 8);
                }
            using (var output = new BinaryWriter(File.Create(destination)))
            {
                output.Write(data, 0, table.Start);
                output.Write(Encoding.ASCII.GetBytes("TKEY"));
                output.Write(keyBytes);
                foreach (var key in table.Keys)
                {
                    output.Write(key.Value);
                    var field = new byte[8];
                    KeyEncoding.GetBytes(key.Key).CopyTo(field, 0);
                    output.Write(field);
                }
                output.Write(Encoding.ASCII.GetBytes("TDAT"));
                output.Write((int)texts.Length);
                texts.WriteTo(output.BaseStream);
                output.Write(data, table.End, data.Length - table.End);
            }
        }

    }
}
