using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace GtaCollection
{
    // Private paired Story mode. Generate session TXDs from the player's PC files.
    internal sealed class StoryLoading
    {
        internal const string Id = "story-blue-loading";
        const int Side = 512, Count = Side * Side, Palette = 140, Raster = 1168;
        readonly string source;
        readonly byte[] settings;
        readonly byte[] logo = new byte[Count];
        readonly Dictionary<string, int> pictures = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);

        internal StoryLoading(string assets, string baseline)
        {
            source = Path.Combine(baseline, "txd");
            settings = File.ReadAllBytes(Path.Combine(assets, "blue.bin"));
            var ids = settings.Skip(768).Select(x => (int)x).ToArray();
            if (ids.Length != 23 || ids.Distinct().Count() != 23 ||
                ids.Any(i => i < 1 || i > 25 || i == 10 || i == 24))
                throw new InvalidDataException("Invalid Blue Loading Screens palette or artwork list.");

            // LOADSC13 has solid black around the white logo. Use its glyph coverage
            // on every picture so white never leaks into faces, weapons or scenery.
            var mask = Original(13);
            for (int y = 379; y <= 449; ++y)
                for (int x = 28; x <= 100; ++x)
                {
                    int i = y * Side + x;
                    int level = Luminance(mask, Palette + 4 * mask[Raster + i]);
                    if (level > 3) logo[i] = (byte)level;
                }

            // The engine draws a random member from each of six groups of four.
            // Shuffle on every launch. Reuse a distant slot for the excluded half-face.
            var rng = new Random();
            for (int i = ids.Length - 1; i > 0; --i)
            {
                int j = rng.Next(i + 1), tmp = ids[i];
                ids[i] = ids[j];
                ids[j] = tmp;
            }
            int next = 0;
            for (int slot = 1; slot <= 25; ++slot)
                if (slot != 24)
                    pictures.Add(@"txd\loadsc" + slot + ".txd", slot == 10 ? ids[21] : ids[next++]);
        }

        static int Luminance(byte[] data, int p)
        {
            return (int)Math.Round(.2126 * data[p] + .7152 * data[p + 1] + .0722 * data[p + 2]);
        }

        byte[] Original(int id)
        {
            string name = "loadsc" + id;
            byte[] d = File.ReadAllBytes(Path.Combine(source, name + ".txd"));
            if (d.Length != Raster + Count + 24 || BitConverter.ToInt32(d, 52) != 8 ||
                !String.Equals(Encoding.ASCII.GetString(d, 60, 32).TrimEnd('\0'), name, StringComparison.OrdinalIgnoreCase) ||
                BitConverter.ToUInt16(d, 132) != Side || BitConverter.ToUInt16(d, 134) != Side ||
                d[136] != 8 || d[137] != 1 || d[139] != 0 || BitConverter.ToInt32(d, Raster - 4) != Count)
                throw new InvalidDataException("Blue Loading Screens requires the original PC " + name + ".txd.");
            return d;
        }

        static void Set(byte[] data, int offset, int value)
        {
            Buffer.BlockCopy(BitConverter.GetBytes(value), 0, data, offset, 4);
        }

        // A warm launch can reshuffle the existing full-size rasters by renaming
        // their links. Only shuffle a complete, unmodified set of generated slots.
        internal static void Shuffle(string root)
        {
            string folder = Path.Combine(root, "txd");
            var files = Directory.GetFiles(folder).ToDictionary(Path.GetFileName, StringComparer.OrdinalIgnoreCase);
            var slots = Enumerable.Range(1, 25).Where(i => i != 24).Select(i => "loadsc" + i + ".txd").ToArray();
            if (!slots.All(files.ContainsKey)) return;
            var random = new Random();
            // The two duplicates stay in separate groups of four.
            var unique = slots.Where((p, i) => i != 9 && i != 22).Select(name => files[name]).ToArray();
            for (int i = unique.Length - 1; i > 0; --i)
            {
                int j = random.Next(i + 1);
                if (i == j) continue;
                string temp = unique[i] + ".swap";
                File.Move(unique[i], temp);
                File.Move(unique[j], unique[i]);
                File.Move(temp, unique[j]);
            }
        }

        internal bool Write(string key, string destination, int priority, Dictionary<string, Mod> owners)
        {
            int id;
            if (!pictures.TryGetValue(key, out id)) return false;
            Mod other;
            if (owners.TryGetValue(key, out other))
            {
                if (other.Priority == priority)
                    throw new InvalidDataException("Set different priorities for Blue Loading Screens and " + other.Name);
                if (other.Priority > priority) return false;
            }

            byte[] input = Original(id);
            // Convert D3D8 PAL8 to a single 32-bit BGRA raster. Keep the entire
            // 512 x 512 canvas and the stock loading bar space beneath the logo.
            const int pixels = 144;
            byte[] output = new byte[pixels + Count * 4 + 24];
            Buffer.BlockCopy(input, 0, output, 0, Palette);
            Buffer.BlockCopy(input, Raster + Count, output, pixels + Count * 4, 24);
            foreach (int offset in new[] { 4, 32, 44 })
                Set(output, offset, BitConverter.ToInt32(input, offset) + output.Length - input.Length);
            Array.Clear(output, 60, 32);
            string name = Path.GetFileNameWithoutExtension(key).ToLowerInvariant();
            Encoding.ASCII.GetBytes(name, 0, name.Length, output, 60);
            Set(output, 124, 0x600);
            Set(output, 128, 0);
            output[136] = 32;
            Set(output, 140, Count * 4);
            var lookup = new int[256];
            for (int i = 0; i < lookup.Length; ++i)
                lookup[i] = 3 * Luminance(input, Palette + 4 * i);
            for (int i = 0, p = pixels; i < Count; ++i, p += 4)
            {
                int c = lookup[input[Raster + i]];
                output[p] = settings[c + 2];
                output[p + 1] = settings[c + 1];
                output[p + 2] = settings[c];
                if (logo[i] != 0) output[p] = output[p + 1] = output[p + 2] = logo[i];
                output[p + 3] = 255;
            }
            // Never open the original, potentially hard-linked, game file for writing.
            using (var stream = File.Open(destination, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                stream.Write(output, 0, output.Length);
            return true;
        }
    }
}
