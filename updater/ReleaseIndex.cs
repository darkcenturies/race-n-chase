using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Text;

namespace RaceNChase.Updater
{
    // Only the single-volume ZIP layout emitted by the release packager.
    // The caller authenticates the inventory and the extracted bytes separately.
    internal sealed class ReleaseIndex
    {
        internal sealed class Entry
        {
            internal readonly string Name;
            internal readonly long Start, End, Length;
            internal readonly byte[] Header;

            internal Entry(byte[] directory, int pos, string name, int nameBytes)
            {
                Name = name;
                Start = U32(directory, pos + 42);
                Length = U32(directory, pos + 24);
                End = Start + 30 + nameBytes + U32(directory, pos + 20);

                // Recreate the expected local header, including the exact encoded
                // path, timestamps, size fields and CRC. No data descriptors.
                Header = new byte[30 + nameBytes];
                Header[0] = 0x50; Header[1] = 0x4b; Header[2] = 3; Header[3] = 4;
                Buffer.BlockCopy(directory, pos + 6, Header, 4, 26);
                Buffer.BlockCopy(directory, pos + 46, Header, 30, nameBytes);
            }
        }

        internal Dictionary<string,Entry> Files { get; private set; }
        readonly Action<long,long,Stream> copy;
        static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);

        static ushort U16(byte[] data, int index) { return BitConverter.ToUInt16(data, index); }
        static uint U32(byte[] data, int index) { return BitConverter.ToUInt32(data, index); }

        static void Check(bool ok)
        {
            if (!ok) throw new InvalidDataException("Invalid or unsupported release ZIP.");
        }

        byte[] Read(long offset, int count)
        {
            var bytes = new byte[count];
            using (var stream = new MemoryStream(bytes, true))
            {
                try { copy(offset, count, stream); }
                catch (NotSupportedException) { throw new InvalidDataException("Excess ZIP metadata."); }
                Check(stream.Position == count);
            }
            return bytes;
        }

        internal ReleaseIndex(long length, Action<long,long,Stream> copy)
        {
            if (copy == null) throw new ArgumentNullException("copy");
            this.copy = copy;
            Files = new Dictionary<string,Entry>(StringComparer.OrdinalIgnoreCase);
            Check(length >= 22 && length <= UInt32.MaxValue);
            var end = Read(length - 22, 22);
            Check(U32(end, 0) == 0x06054b50 && U32(end, 4) == 0 && U16(end, 20) == 0);
            int count = U16(end, 10);
            long size = U32(end, 12), start = U32(end, 16);
            Check(count > 0 && count <= 50000 && count == U16(end, 8) &&
                size >= 47L * count && size <= 16L << 20 && start + size == length - 22);

            var directory = Read(start, (int)size);
            int pos = 0;
            long next = 0, total = 0;
            for (int i = 0; i < count; i++)
            {
                Check(pos + 46 <= size && U32(directory, pos) == 0x02014b50);
                int flags = U16(directory, pos + 8), method = U16(directory, pos + 10);
                int n = U16(directory, pos + 28);
                uint attr = U32(directory, pos + 38), packed = U32(directory, pos + 20);
                Check(U16(directory, pos + 6) == 20 && (flags == 0 || flags == 0x800) &&
                    (method == 0 || method == 8) && n > 0 && n <= 720 && pos + 46 + n <= size);
                // No extra fields, comments, other volumes, reparse points,
                // directories, devices or Unix file types other than regular files.
                Check(U32(directory, pos + 30) == 0 && U16(directory, pos + 34) == 0 &&
                    (attr & 0x0000ffde) == 0 && (attr >> 28 == 0 || attr >> 28 == 8));
                string name;
                try { name = Utf8.GetString(directory, pos + 46, n); }
                catch (DecoderFallbackException) { throw new InvalidDataException("Invalid release path encoding."); }
                Check(flags != 0 || n == name.Length);
                var entry = new Entry(directory, pos, UpdateEngine.Relative(name), n);
                Check(!Files.ContainsKey(name) && entry.Start == next && entry.End <= start &&
                    packed <= 2L << 30 && entry.Length <= 2L << 30 && (total += entry.Length) <= 16L << 30 &&
                    (method == 0 ? packed == entry.Length : packed >= 2));
                Files.Add(name, entry);
                next = entry.End;
                pos += 46 + n;
            }
            Check(pos == size && next == start);
            foreach (string name in Files.Keys)
                for (int p = name.IndexOf('/'); p >= 0; p = name.IndexOf('/', p + 1))
                    Check(!Files.ContainsKey(name.Substring(0, p)));
        }

        // DeflateStream pulls data. Buffer one compressed member at a time,
        // spilling large members to an exclusive delete-on-close temporary file.
        sealed class Member : Stream
        {
            readonly Stream source;
            readonly long size;
            internal bool Deflated;

            internal Member(long size)
            {
                this.size = size;
                if (size <= 4L << 20) source = new MemoryStream((int)size);
                else source = new FileStream(Path.Combine(UpdateEngine.Local(Path.GetTempPath()), Path.GetRandomFileName()),
                    FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None, 65536,
                    FileOptions.DeleteOnClose | FileOptions.SequentialScan);
            }

            internal void Validate(byte[] header)
            {
                Check(source.Length == size);
                source.Position = 0;
                foreach (byte value in header) Check(source.ReadByte() == value);
            }

            public override int Read(byte[] buffer, int offset, int count)
            {
                if (Deflated && count > 0)
                {
                    // Withhold the final byte until requested. Framework inflate
                    // can otherwise swallow trailing bytes or silently accept EOF.
                    long left = size - Position;
                    Check(left > 0);
                    count = (int)Math.Min(count, Math.Max(1L, left - 1));
                }
                return source.Read(buffer, offset, count);
            }
            public override void Write(byte[] buffer, int offset, int count)
            {
                Check(count <= size - Position);
                source.Write(buffer, offset, count);
            }
            protected override void Dispose(bool disposing)
            {
                if (disposing) source.Dispose();
                base.Dispose(disposing);
            }
            public override bool CanRead { get { return true; } }
            public override bool CanWrite { get { return true; } }
            public override bool CanSeek { get { return false; } }
            public override long Length { get { return source.Length; } }
            public override long Position { get { return source.Position; } set { throw new NotSupportedException(); } }
            public override void Flush() { source.Flush(); }
            public override void SetLength(long value) { throw new NotSupportedException(); }
            public override long Seek(long offset, SeekOrigin origin) { throw new NotSupportedException(); }
        }

        internal void Extract(Entry entry, Stream destination)
        {
            Entry known;
            Check(entry != null && Files.TryGetValue(entry.Name, out known) && entry == known);
            long size = entry.End - entry.Start;
            using (var member = new Member(size))
            {
                copy(entry.Start, size, member);
                member.Validate(entry.Header);
                member.Deflated = U16(entry.Header, 8) == 8;
                if (member.Deflated)
                {
                    using (var input = new DeflateStream(member, CompressionMode.Decompress, true))
                        Unpack(input, entry, destination);
                }
                else Unpack(member, entry, destination);
                Check(member.Position == size);
            }
        }

        static void Unpack(Stream input, Entry entry, Stream destination)
        {
            byte[] buffer = new byte[65536];
            long left = entry.Length;
            int n;
            while ((n = input.Read(buffer, 0, buffer.Length)) != 0)
            {
                Check(n <= left);
                destination.Write(buffer, 0, n);
                left -= n;
            }
            Check(left == 0);
        }
    }
}
