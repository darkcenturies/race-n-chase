using System;
using System.Collections.Generic;

namespace GtaCollection
{
    // Stage only the filenames declared by the same table as the player's dial.
    internal sealed class RadioPolicy
    {
        internal string Folder, CutComponent, Provider, Resources, Filename;
        internal readonly List<string> Cuts = new List<string>();

        static bool Token(string value, bool allowUpper = false)
        {
            if (value.Length == 0 || value.Length > 64) return false;
            foreach (char c in value)
                if (!(c >= 'a' && c <= 'z') && !(allowUpper && c >= 'A' && c <= 'Z') &&
                    !(c >= '0' && c <= '9') && c != '_' && c != '-') return false;
            return true;
        }

        internal static RadioPolicy Read()
        {
            var plan = new RadioPolicy();
            foreach (var row in Collection.ModTable("radio"))
            {
                if (row[0] == "config")
                {
                    if (row.Length != 5 || plan.Folder != null || !Token(row[1]) || !Token(row[4]))
                        return new RadioPolicy();
                    plan.Folder = row[1];
                    plan.CutComponent = row[4];
                }
                else if (row[0] == "cut")
                {
                    if (row.Length != 2 || !Token(row[1]) || plan.Cuts.Count == 8)
                        return new RadioPolicy();
                    plan.Cuts.Add(row[1] + ".wav");
                }
                else if (row[0] == "fallback")
                {
                    if (row.Length != 4 || plan.Provider != null || !Token(row[1]) || !Token(row[2]))
                        return new RadioPolicy();
                    int dot = row[3].IndexOf('.');
                    if (dot <= 0 || !Token(row[3].Substring(0, dot), true) ||
                        (row[3].Substring(dot) != ".mp3" && row[3].Substring(dot) != ".wav"))
                        return new RadioPolicy();
                    plan.Provider = row[1];
                    plan.Resources = row[2];
                    plan.Filename = row[3];
                }
            }
            return plan.Folder == null ? new RadioPolicy() : plan;
        }
    }
}
