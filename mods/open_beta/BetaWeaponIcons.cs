using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace GtaCollection
{
    static class BetaWeaponIcons
    {
        const uint TextureDictionary = 0x16;
        const uint NativeTexture = 0x15;
        const uint Struct = 1;

        sealed class Chunk
        {
            internal uint Kind;
            internal int Start, Body, End;
        }

        static Chunk ReadChunk(byte[] bytes, int start, int end)
        {
            if (end - start < 12)
                throw new InvalidDataException("Truncated RenderWare header in the Beta weapon HUD.");
            int body = start + 12;
            uint size = BitConverter.ToUInt32(bytes, start + 4);
            if (size > end - body)
                throw new InvalidDataException("Truncated RenderWare chunk in the Beta weapon HUD.");
            return new Chunk { Kind = BitConverter.ToUInt32(bytes, start), Start = start, Body = body, End = body + (int)size };
        }

        static IEnumerable<Chunk> ReadDictionary(byte[] bytes)
        {
            Chunk dictionary = ReadChunk(bytes, 0, bytes.Length);
            if (dictionary.Kind != TextureDictionary || dictionary.End != bytes.Length)
                throw new InvalidDataException("The Beta weapon HUD needs a complete TXD dictionary.");
            for (int position = dictionary.Body; position < dictionary.End;)
            {
                Chunk chunk = ReadChunk(bytes, position, dictionary.End);
                yield return chunk;
                position = chunk.End;
            }
        }

        static string ReadName(byte[] bytes, Chunk texture)
        {
            Chunk data = ReadChunk(bytes, texture.Body, texture.End);
            if (data.Kind != Struct || data.End - data.Body < 40)
                throw new InvalidDataException("Truncated native weapon texture.");
            uint platform = BitConverter.ToUInt32(bytes, data.Body);
            if (platform != 8 && platform != 9)
                throw new InvalidDataException("The Beta weapon HUD uses PC native textures.");
            int start = data.Body + 8;
            int end = Array.IndexOf<byte>(bytes, 0, start, 32);
            if (end == start) throw new InvalidDataException("A native HUD texture has no name.");
            return Encoding.ASCII.GetString(bytes, start, end == -1 ? 32 : end - start);
        }

        // Seven rows of five LCD dots, encoded as five-bit values in base 32.
        // Keep punctuation, numerals and localized characters from the active font.
        const string Upper =
            "ehhhvhh"+"uhhuhhu"+"ehggghe"+"uhhhhhu"+"vgguggv"+"vgguggg"+"ehgnhhe"+"hhhvhhh"+"e44444e"+"72222ic"+"hikokih"+"ggggggv"+"hrllhhh"+"hpljhhh"+"ehhhhhe"+"uhhuggg"+"ehhhlid"+"uhhukih"+"fgge11u"+"v444444"+"hhhhhhe"+"hhhhha4"+"hhhllla"+"hha4ahh"+"hha4444"+"v1248gv";
        const string Lower =
            "00e1fhf"+"gguhhhu"+"00egghe"+"11fhhhf"+"00ehvge"+"3464e44"+"00fhf1e"+"ggmphhh"+"40c444e"+"206222c"+"ggikoki"+"c44444e"+"00qllll"+"00ephhh"+"00ehhhe"+"00uhugg"+"00fhd11"+"00mpggg"+"00fge1u"+"4e44452"+"00hhhhf"+"00hhha4"+"00hhlla"+"00ha4ah"+"00hhf1e"+"00v248v";

        // The pager samples up to the full height of each 16x16 cell. Linear
        // filtering can pick up the first row of the next cell (e.g. under p).
        // Move edge-touching glyphs as a unit only if both gutters will fit.
        static void PadPagerRows(byte[] data, int pixels)
        {
            const int stride = 256, size = 16;
            for (int slot = 0; slot < 256; slot++)
            {
                int start = pixels + (slot / size) * size * stride + (slot % size) * size;
                bool touchesTop = false, room = true;
                for (int x = 0; x < size; x++)
                {
                    if (data[start+x] != 0) touchesTop = true;
                    if (data[start+14*stride+x] != 0 || data[start+15*stride+x] != 0) room = false;
                }
                if (!touchesTop || !room) continue;
                for (int row = 14; row > 0; row--)
                    Buffer.BlockCopy(data, start+(row-1)*stride, data, start+row*stride, size);
                Array.Clear(data, start, size);
            }
        }

        internal static void PagerMask(string original, string output)
        {
            byte[] data = File.ReadAllBytes(original);
            foreach (var texture in ReadDictionary(data))
            {
                if (texture.Kind != NativeTexture || !String.Equals(ReadName(data, texture), "pager",
                    StringComparison.OrdinalIgnoreCase)) continue;
                var native = ReadChunk(data, texture.Body, texture.End);
                int at = native.Body;
                if (native.Kind != Struct || native.End - at < 88 + 1024 ||
                    BitConverter.ToUInt32(data, at) != 8 || BitConverter.ToUInt32(data, at + 72) != 0x2500 ||
                    data[at + 84] != 8) continue;
                for (int i = at + 88; i < at + 88 + 1024; i += 4)
                    data[i] = data[i + 1] = data[i + 2] = 255;
                int pixels = at + 88 + 1024 + 4;
                if (BitConverter.ToUInt16(data, at+80) != 256 || BitConverter.ToUInt16(data, at+82) != 256 ||
                    native.End - pixels < 65536 || data[at+91] != 0 || data[at+95] != 255) continue;
                // Five square dots fit across six atlas columns. Use the
                // coverage of each dot to avoid doubling an entire stem.
                // Only use spare indices on the original two-colour atlas.
                bool binary = true;
                for (int i = pixels; i < pixels+65536; i++)
                    if (data[i] > 1) { binary = false; break; }
                if (!binary) continue;
                PadPagerRows(data, pixels);
                for (int entry=1; entry<=5; entry++)
                {
                    int color = at+88+entry*4;
                    data[color] = data[color+1] = data[color+2] = 228;
                    data[color+3] = (byte)(entry == 1 ? 255 : 51*(entry-1));
                }
                for (int n = 0; n < 52; n++)
                {
                    int slot = (n < 26 ? 'A' : 'a') - 32 + n % 26;
                    int start = pixels + (slot/16)*4096 + (slot%16)*16;
                    string rows = n < 26 ? Upper : Lower;
                    for (int y=0; y<16; y++)
                    {
                        int bits = y == 0 || y == 15 ? 0 :
                            "0123456789abcdefghijklmnopqrstuv".IndexOf(rows[7*(n%26) + (y-1)/2]);
                        int line = start+y*256;
                        data[line] = data[line+7] = 0;
                        for (int x=0; x<6; x++)
                        {
                            int covered = 0;
                            for (int sample=0; sample<5; sample++)
                                if ((bits & (16 >> ((x*5+sample)/6))) != 0) covered++;
                            data[line+1+x] = (byte)(covered == 5 ? 1 : covered == 0 ? 0 : covered+1);
                        }
                    }
                }
            }
            File.WriteAllBytes(output, data);
        }

        internal static void Merge(string original, string icons, string output, bool allowDarkel = false)
        {
            byte[] baseline = File.ReadAllBytes(original);
            byte[] artwork = File.ReadAllBytes(icons);
            var replacements = new Dictionary<string, Chunk>(StringComparer.OrdinalIgnoreCase);
            foreach (Chunk texture in ReadDictionary(artwork))
                if (texture.Kind == NativeTexture) replacements.Add(ReadName(artwork, texture), texture);

            using (var body = new MemoryStream())
            {
                bool appendDarkel = allowDarkel && replacements.ContainsKey("radar_darkel");
                foreach (Chunk texture in ReadDictionary(baseline))
                    if (texture.Kind == NativeTexture && string.Equals(ReadName(baseline, texture), "radar_darkel", StringComparison.OrdinalIgnoreCase))
                        appendDarkel = false;
                int countOffset = -1;
                foreach (Chunk chunk in ReadDictionary(baseline))
                {
                    if (appendDarkel && chunk.Kind == Struct && chunk.End - chunk.Body >= 4)
                        countOffset = checked((int)body.Position + 12);
                    // The III dictionary has no Darkel slot. Insert before its extension.
                    if (appendDarkel && chunk.Kind == 3)
                    {
                        if (countOffset < 0) throw new InvalidDataException("Missing HUD texture count.");
                        var added = replacements["radar_darkel"];
                        body.Write(artwork, added.Start, added.End - added.Start);
                        replacements.Remove("radar_darkel");
                        var buffer = body.GetBuffer();
                        ushort count = checked((ushort)(BitConverter.ToUInt16(buffer, countOffset) + 1));
                        BitConverter.GetBytes(count).CopyTo(buffer, countOffset);
                        appendDarkel = false;
                    }
                    Chunk replacement;
                    string name = chunk.Kind == NativeTexture ? ReadName(baseline, chunk) : "";
                    if (replacements.TryGetValue(name, out replacement))
                    {
                        body.Write(artwork, replacement.Start, replacement.End - replacement.Start);
                        replacements.Remove(name);
                    }
                    else body.Write(baseline, chunk.Start, chunk.End - chunk.Start);
                }
                if (replacements.Count != 0)
                    throw new InvalidDataException("The original GTA III HUD is missing a Beta weapon texture slot.");
                using (var writer = new BinaryWriter(File.Create(output)))
                {
                    writer.Write(TextureDictionary);
                    writer.Write((uint)body.Length);
                    writer.Write(BitConverter.ToUInt32(baseline, 8));
                    body.WriteTo(writer.BaseStream);
                }
            }
        }
    }
}
