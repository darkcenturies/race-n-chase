using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace GtaCollection
{
    // One connection for the lifetime of the child game. No account login,
    // bot token, activity polling, or network service is required.
    internal sealed class BetaPresence : IDisposable
    {
        readonly string client;
        readonly string activity;
        readonly string prefix;
        readonly Thread worker;
        readonly object gate = new object();
        bool stopped;
        NamedPipeClientStream connection;

        internal static BetaPresence Start(IEnumerable<string> lines, int pid,
                                           string prefix = "discord-ipc-")
        {
            string id = "";
            bool enabled = true;
            foreach (string line in lines)
            {
                string[] pair = line.Split(new[] { '=' }, 2);
                if (pair.Length != 2) continue;
                string key = pair[0].Trim(), value = pair[1].Trim();
                if (key.Equals("ApplicationId", StringComparison.OrdinalIgnoreCase)) id = value;
                if (key.Equals("Enabled", StringComparison.OrdinalIgnoreCase))
                    enabled = value.Equals("true", StringComparison.OrdinalIgnoreCase) || value == "1";
            }
            ulong number;
            if (!enabled || id.Length < 17 || id.Length > 20 || id[0] == '0' ||
                !UInt64.TryParse(id, NumberStyles.None, CultureInfo.InvariantCulture, out number) ||
                id != number.ToString(CultureInfo.InvariantCulture)) return null;
            return new BetaPresence(id, pid, prefix);
        }

        BetaPresence(string id, int pid, string prefix)
        {
            this.prefix = prefix;
            client = "{\"v\":1,\"client_id\":\"" + id + "\"}";
            long start = (DateTime.UtcNow.Ticks - new DateTime(1970, 1, 1).Ticks) / TimeSpan.TicksPerSecond;
            activity = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + pid.ToString(CultureInfo.InvariantCulture)
                + ",\"activity\":{\"name\":\"GTA III Beta\",\"type\":0"
                + ",\"timestamps\":{\"start\":" + start.ToString(CultureInfo.InvariantCulture)
                + "}}},\"nonce\":\"" + Guid.NewGuid().ToString("N") + "\"}";
            worker = new Thread(Run) { IsBackground = true, Name = "Beta Discord presence" };
            worker.Start();
        }

        void Run()
        {
            for (;;)
            {
                for (int i = 0; i < 10; ++i)
                {
                    bool connected = false;
                    try
                    {
                        using (var pipe = new NamedPipeClientStream(".", prefix + i, PipeDirection.InOut,
                            PipeOptions.Asynchronous, TokenImpersonationLevel.Anonymous))
                        {
                            lock (gate)
                            {
                                if (stopped) return;
                                connection = pipe;
                            }
                            pipe.Connect(60);
                            connected = true;
                            Serve(pipe);
                        }
                    }
                    catch (TimeoutException) { }
                    catch (IOException) { }
                    catch (UnauthorizedAccessException) { }
                    catch (ObjectDisposedException) { return; }
                    catch (SerializationException) { }
                    catch (Exception) { return; } // A failed optional connection must never exit the launcher.
                    finally { lock (gate) connection = null; }
                    if (connected) break;
                }
                lock (gate)
                {
                    if (stopped) return;
                    Monitor.Wait(gate, 15000);
                    if (stopped) return;
                }
            }
        }

        [DataContract]
        sealed class Frame
        {
            [DataMember(Name = "evt")] public string Event { get; set; }
        }

        static void Send(BinaryWriter writer, int opcode, byte[] bytes)
        {
            writer.Write(opcode);
            writer.Write(bytes.Length);
            writer.Write(bytes);
            writer.Flush();
        }

        void Serve(Stream pipe)
        {
            var reader = new BinaryReader(pipe);
            var writer = new BinaryWriter(pipe);
            var parser = new DataContractJsonSerializer(typeof(Frame));
            Send(writer, 0, Encoding.UTF8.GetBytes(client));
            bool ready = false;
            for (;;)
            {
                int op = reader.ReadInt32(), size = reader.ReadInt32();
                if (op == 2 || size < 0 || size > 65536) return;
                byte[] data = reader.ReadBytes(size);
                if (data.Length != size) return;
                if (op == 3) { Send(writer, 4, data); continue; }
                if (op != 1) continue;
                var frame = (Frame)parser.ReadObject(new MemoryStream(data));
                if (frame == null || frame.Event == "ERROR") return;
                if (ready || frame.Event != "READY") continue;
                ready = true;
                Send(writer, 1, Encoding.UTF8.GetBytes(activity));
            }
        }

        public void Dispose()
        {
            NamedPipeClientStream pipe;
            lock (gate)
            {
                stopped = true;
                Monitor.PulseAll(gate);
                pipe = connection;
            }
            // Closing the IPC session clears its activity, including on launcher exit.
            if (pipe != null) pipe.Dispose();
            worker.Join(250);
        }
    }
}
