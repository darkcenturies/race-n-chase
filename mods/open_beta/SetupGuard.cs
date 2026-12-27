using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

namespace GtaCollection
{
    internal static class SetupGuard
    {
        const string Missing = "The game engine is missing. Check Windows Security > Protection history. " +
            "If Windows quarantined the engine, leave it quarantined and wait for a reviewed build.";
        const string Blocked = "Windows Security blocked a game file. Leave it quarantined. " +
            "Check Protection history and wait for a reviewed build.";

        internal static FileStream OpenSession(string folder)
        {
            try
            {
                return File.Open(Path.Combine(folder, "session.lock"), FileMode.OpenOrCreate,
                    FileAccess.ReadWrite, FileShare.None);
            }
            catch (IOException error)
            {
                int code = Marshal.GetHRForException(error) & 0xffff;
                if (code != 32 && code != 33) throw;
                throw new InvalidOperationException("Race'n'Chase is already starting or running. " +
                    "Return to the first window. If it is setting up game files, let it finish.", error);
            }
        }

        internal static void CheckEngine(string file, string expected, Func<string, string> hash)
        {
            try
            {
                if (!String.Equals(hash(file), expected, StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("The game engine does not match this package. Setup stopped.");
            }
            catch (FileNotFoundException error) { throw new InvalidDataException(Missing, error); }
            catch (DirectoryNotFoundException error) { throw new InvalidDataException(Missing, error); }
        }

        internal static string Describe(Exception error)
        {
            for (Exception cause = error; cause != null; cause = cause.InnerException)
            {
                var native = cause as Win32Exception;
                int code = native == null ? Marshal.GetHRForException(cause) & 0xffff : native.NativeErrorCode;
                if (code == 225 || code == 226) return Blocked;
            }
            return error.Message;
        }
    }
}
