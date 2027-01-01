// ContestFields.cs – která pole má otevřený závod a co do nich patří.
//
// DXLog má každý závod popsaný textovým souborem (dxlog.net, Contest definition):
// za RST následují pole RCVD, RECINFO, RECINFO2, RECINFO3 v pořadí předávaných údajů,
// každé s typem, délkou a případně podmínkou podle země stanice. Název závodu se
// hledá v polích objektu ContestData.activeContest; jména členů nejsou
// zdokumentovaná, proto se porovnají všechny jeho řetězce s CONTESTNAME a jménem
// souboru. Nečtou se vlastnosti (getter by mohl něco spustit) ani nic mimo DXLog.

using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;

namespace DXLog.net
{
    internal sealed class IonoContest
    {
        internal sealed class Field
        {
            public string Name = "", Type = "", Rgx = "", MandatoryExc = "";
            public bool Numeric, Visible;
            public int MaxLength = 6;
        }

        public string Name, File;
        public bool RstVisible;                                   // pole Rcvd začíná reportem
        public readonly List<Field> Fields = new List<Field>();   // jen viditelná, v pořadí na řádku

        // ---------- definice ----------
        private static Dictionary<string, string> _files;         // CONTESTNAME i jméno souboru -> cesta
        private static readonly Dictionary<string, IonoContest> _parsed = new Dictionary<string, IonoContest>();

        private static IEnumerable<string> Dirs()
        {
            string app = Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData);
            yield return Path.Combine(app, "DXLog.net", "Contest");
            yield return Path.Combine(app, "DXLog", "Contest");
            yield return Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "Contest");
        }

        private static void Index()
        {
            _files = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            _parsed.Clear();
            foreach (string d in Dirs())
            {
                string[] list;
                try { if (!Directory.Exists(d)) continue; list = Directory.GetFiles(d, "*.txt"); }
                catch { continue; }
                foreach (string f in list)
                {
                    try
                    {
                        foreach (string line in System.IO.File.ReadLines(f))
                        {
                            if (!line.StartsWith("CONTESTNAME=", StringComparison.OrdinalIgnoreCase)) continue;
                            string n = line.Substring(12).Trim();
                            if (n.Length > 0 && !_files.ContainsKey(n)) _files[n] = f;
                            break;
                        }
                        string stem = Path.GetFileNameWithoutExtension(f);
                        if (!_files.ContainsKey(stem)) _files[stem] = f;
                    }
                    catch { }
                }
            }
        }

        // Otevřený závod, nebo null (nenalezen).
        public static IonoContest Current(object cdata)
        {
            try
            {
                object ac = FieldValue(cdata, "activeContest");
                if (ac == null) return null;
                if (_files == null) Index();
                string path = Match(ac);
                if (path == null) return null;
                if (!_parsed.TryGetValue(path, out var c)) _parsed[path] = c = Parse(path);
                return c;
            }
            catch { return null; }
        }

        private const BindingFlags Flags = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.DeclaredOnly;

        private static object FieldValue(object o, string name)
        {
            for (Type t = o?.GetType(); t != null && t != typeof(object); t = t.BaseType)
            {
                foreach (var f in t.GetFields(Flags))
                    if (string.Equals(f.Name, name, StringComparison.OrdinalIgnoreCase) ||
                        string.Equals(f.Name, "<" + name + ">k__BackingField", StringComparison.OrdinalIgnoreCase)) return f.GetValue(o);
                var p = t.GetProperty(name, Flags | BindingFlags.IgnoreCase);
                if (p != null && p.CanRead && p.GetIndexParameters().Length == 0) return p.GetValue(o, null);
            }
            return null;
        }

        // řetězce objektu závodu a objektů DXLogu v něm (do hloubky 2), nejbližší vyhrává
        private static string Match(object root)
        {
            var level = new List<object> { root };
            var seen = new List<object>();
            for (int depth = 0; depth < 3 && level.Count > 0; depth++)
            {
                var next = new List<object>();
                string byStem = null;
                foreach (object o in level)
                {
                    if (seen.Count > 200) return byStem;
                    if (seen.Exists(s => ReferenceEquals(s, o))) continue;
                    seen.Add(o);
                    for (Type t = o.GetType(); t != null && t != typeof(object); t = t.BaseType)
                        foreach (var f in t.GetFields(Flags))
                        {
                            object v;
                            try { v = f.GetValue(o); } catch { continue; }
                            if (v is string s)
                            {
                                s = s.Trim();
                                if (s.Length == 0 || s.Length > 260) continue;
                                if (s.EndsWith(".txt", StringComparison.OrdinalIgnoreCase))
                                    try { s = Path.GetFileNameWithoutExtension(s); } catch { continue; }
                                if (!_files.TryGetValue(s, out string p)) continue;
                                if (!string.Equals(s, Path.GetFileNameWithoutExtension(p), StringComparison.OrdinalIgnoreCase)) return p;
                                if (byStem == null) byStem = p;
                            }
                            else if (v != null && v.GetType().IsClass && !(v is System.ComponentModel.Component) &&
                                     v.GetType().Assembly.GetName().Name.StartsWith("DXLog", StringComparison.OrdinalIgnoreCase)) next.Add(v);
                        }
                }
                if (byStem != null) return byStem;
                level = next;
            }
            return null;
        }

        public static IonoContest Parse(string path)
        {
            var k = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string line in System.IO.File.ReadLines(path))
            {
                int e = line.IndexOf('=');
                if (e <= 0 || !(line.StartsWith("FIELD_") || line.StartsWith("CONTESTNAME"))) continue;
                k[line.Substring(0, e).Trim()] = line.Substring(e + 1).Trim();
            }
            string Key(string n) { return k.TryGetValue(n, out string v) ? v : ""; }
            var c = new IonoContest { File = path, Name = Key("CONTESTNAME"), RstVisible = Key("FIELD_RST_VISIBLE").ToUpperInvariant() != "NO" };
            foreach (string n in new[] { "RCVD", "RECINFO", "RECINFO2", "RECINFO3" })
            {
                string p = "FIELD_" + n + "_", vis = Key(p + "VISIBLE").ToUpperInvariant();
                var f = new Field
                {
                    Name = n,
                    Type = Key(p + "TYPE"),
                    Rgx = Key(p + "RGX_CHECK"),
                    MandatoryExc = Key(p + "MANDATORY_RGX_EXC"),
                    Numeric = Key(p + "NUMERIC").ToUpperInvariant() == "YES",
                    Visible = n == "RCVD" ? vis != "NO" && vis != "HIDDEN" && vis != "READONLY" : vis == "YES"
                };
                if (!int.TryParse(Key(p + "MAX_LENGTH"), out f.MaxLength) || f.MaxLength <= 0) f.MaxLength = n == "RCVD" ? 10 : 6;
                if (f.Visible) c.Fields.Add(f);
            }
            return c;
        }

        // ---------- patří údaj do pole? ----------
        private const string States = " AL AK AZ AR CA CO CT DE FL GA HI ID IL IN IA KS KY LA ME MD MA MI MN MS MO MT NE NV NH NJ NM NY NC ND OH OK OR PA RI SC SD TN TX UT VT VA WA WV WI WY DC ";
        private const string Provinces = " AB BC MB NB NL NF LB NS NT NU ON PE PEI QC SK YT ";

        private static readonly Regex KRx = new Regex(@"^(?:KG4[A-Z]{2}$)|^(?:[KNW][HLP]\d|A[HL]\d)", RegexOptions.Compiled);

        // země stanice, jen tolik, kolik je potřeba k podmínkám podle země v definicích závodů
        public static string Dxcc(string call)
        {
            string c = (call ?? "").Trim().ToUpperInvariant();
            int s = c.IndexOf('/');
            if (s > 0 && s <= 3 && c.Length - s > 3) c = c.Substring(0, s) + "0X";   // VE3/OK2ZAW
            if (c.Length < 2) return "?";
            if (KRx.IsMatch(c)) return "?";                                           // KH6, KL7, KP4, KG4xx
            if (Regex.IsMatch(c, @"^(?:[KNW]|A[A-K])[A-Z]?\d")) return "K";
            if (Regex.IsMatch(c, @"^(?:V[A-GOXY]|C[F-KYZ]|X[J-O])\d")) return "VE";
            Match m = Regex.Match(c, @"^(?:E[A-H]|A[MNO])(\d)");
            if (m.Success) return m.Groups[1].Value == "6" || m.Groups[1].Value == "8" || m.Groups[1].Value == "9" ? "EA" + m.Groups[1].Value : "EA";
            return "?";
        }

        private static bool Rx(string rx, string s)
        {
            try { return Regex.IsMatch(s, rx, RegexOptions.IgnoreCase); } catch { return false; }
        }

        private static string TypeFor(Field f, string dxcc)
        {
            if (f.Type.IndexOf("DXCC:", StringComparison.OrdinalIgnoreCase) < 0) return f.Type.Trim().ToUpperInvariant();
            foreach (string part in f.Type.Split(';'))      // DXCC:regex=TYP;!DXCC:regex=TYP
            {
                int e = part.LastIndexOf('=');
                Match m = e < 0 ? null : Regex.Match(part.Substring(0, e).Trim(), @"^(!?)DXCC:(.*)$", RegexOptions.IgnoreCase);
                if (m == null || !m.Success) continue;
                if (Rx(m.Groups[2].Value, dxcc) != (m.Groups[1].Length > 0)) return part.Substring(e + 1).Trim().ToUpperInvariant();
            }
            return "";
        }

        // pole se pro tuto zemi nevyplňuje (CQ WW: stát jen K a VE)
        private static bool NotFor(Field f, string dxcc)
        {
            Match m = Regex.Match(f.MandatoryExc, @"^(!?)DEST->DXCC:(.*)$", RegexOptions.IgnoreCase);
            return m.Success && Rx(m.Groups[2].Value, dxcc) != (m.Groups[1].Length > 0);
        }

        public static bool IsStateOrProvince(string w, string dxcc)
        {
            return (dxcc == "K" && States.Contains(" " + w + " ")) || (dxcc == "VE" && Provinces.Contains(" " + w + " "));
        }

        public static bool AllDigits(string w) { return w.Length > 0 && Regex.IsMatch(w, "^[0-9]+$"); }

        public static bool Accepts(Field f, string word, string call)
        {
            string w = word.ToUpperInvariant(), dxcc = Dxcc(call);
            if (w.Length == 0 || w.Length > f.MaxLength) return false;
            bool digits = AllDigits(w);
            if (f.Numeric && !digits) return false;
            if (NotFor(f, dxcc)) return false;
            // jen prostý regex nebo DEST->pole:regex; složitější podmínky posoudí DXLog
            Match m = Regex.Match(f.Rgx, @"^(?:DEST->" + f.Name + @":)?(\^[^;]*\$)$", RegexOptions.IgnoreCase);
            if (m.Success && !Rx(m.Groups[1].Value, f.Type.ToUpperInvariant() == "CQZONE" && w.Length == 1 ? "0" + w : w)) return false;
            switch (TypeFor(f, dxcc))
            {
                case "NR": return digits;
                case "CQZONE": return digits && int.Parse(w) >= 1 && int.Parse(w) <= 40;
                case "ITUZONE": return digits && int.Parse(w) >= 1 && int.Parse(w) <= 90;
                case "CONT": return Rx("^(EU|AS|AF|NA|SA|OC)$", w);
                case "GRID": case "GRID4": case "GRID6": return Rx(@"^[A-R]{2}\d\d([A-X]{2})?$", w);
                case "MULT":
                    if (dxcc == "K" || dxcc == "VE") return digits ? f.Numeric : IsStateOrProvince(w, dxcc);
                    return !Noise(w);
                case "NAME": return !digits && !Noise(w);
                default: return !Noise(w);
            }
        }

        // slova, která v relaci nejsou předávaný údaj
        private static bool Noise(string w)
        {
            return " CQ DE TU TEST QRZ QRV QSL QSY UR RST NR TNX TKS THX PSE AGN BK KN SK GL GM GA GE HI ES OM K R NW NOW ".Contains(" " + w + " ");
        }
    }
}
