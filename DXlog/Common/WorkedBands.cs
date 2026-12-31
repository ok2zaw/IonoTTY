// WorkedBands.cs – které značky jsou v logu DXlogu a na kterém pásmu.
// Sdílí okna IonoTTY (ExtDecoder*.cs) i GRITTY (ExtDecoder_gritty.cs).
//
// Pásmo QSO a aktuální pásmo se čtou reflexí (vlastnost nebo pole podle jména),
// ne přímou referencí. DXLog.net.exe není podepsaný a DLL přeložená proti
// pahýlu se váže jen na členy přesně stejného druhu; reflexe tak nemůže shodit
// DXLog, když se člen jmenuje jinak nebo chybí – pak se jen vrátí "pásmo neznámé"
// a značka se bere jako v logu na všech pásmech (dřívější chování).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Reflection;

namespace DXLog.net
{
    internal sealed class IonoWorkedBands
    {
        public const int Unknown = 0;   // pásmo nezjištěno -> platí pro všechna pásma

        private readonly Dictionary<string, HashSet<int>> _calls =
            new Dictionary<string, HashSet<int>>(StringComparer.OrdinalIgnoreCase);

        public void Clear() { _calls.Clear(); }

        public void Add(string call, int band)
        {
            if (string.IsNullOrEmpty(call)) return;
            if (!_calls.TryGetValue(call, out var set)) _calls[call] = set = new HashSet<int>();
            set.Add(band);
        }

        // Přidá QSO z logu DXlogu (DXQSO); pásmo z jeho kmitočtu, případně ze sloupce Band.
        public void AddQso(object qso, string call) { Add(call, QsoBand(qso)); }

        // V logu na pásmu band? (band = Unknown: na kterémkoli pásmu)
        public bool Contains(string call, int band)
        {
            if (string.IsNullOrEmpty(call) || !_calls.TryGetValue(call, out var set)) return false;
            if (band == Unknown || set.Contains(Unknown)) return true;
            return set.Contains(band);
        }

        // ---------- pásma ----------
        // Pásmo = dolní okraj v kHz (1800, 3500, 7000, 14000, ...); 0 = neznámé.
        private static readonly int[,] Bands =
        {
            {   1800,    2000 }, {   3500,    4000 }, {   5250,    5450 }, {   7000,    7300 },
            {  10100,   10150 }, {  14000,   14350 }, {  18068,   18168 }, {  21000,   21450 },
            {  24890,   24990 }, {  28000,   29700 }, {  50000,   54000 }, {  70000,   71000 },
            { 144000,  148000 }, { 220000,  225000 }, { 420000,  450000 }, { 902000,  928000 },
            {1240000, 1300000 }, {2300000, 2450000 }, {3300000, 3500000 }, {5650000, 5925000 },
            {10000000,10500000},
        };

        public static int BandOfKHz(double khz)
        {
            if (double.IsNaN(khz) || khz <= 0) return Unknown;
            if (khz > 11000000) khz /= 1000.0;           // zadáno v Hz
            else if (khz < 1000) khz *= 1000.0;          // zadáno v MHz
            for (int i = 0; i < Bands.GetLength(0); i++)
                if (khz >= Bands[i, 0] - 100 && khz <= Bands[i, 1] + 100) return Bands[i, 0];
            return Unknown;
        }

        // Sloupec Band: "20m"/"160M" (metry) nebo "14"/"3.5"/"1.8"/"144" (MHz).
        public static int BandOfText(string s)
        {
            if (string.IsNullOrWhiteSpace(s)) return Unknown;
            s = s.Trim().ToLowerInvariant().Replace(',', '.');
            bool meters = s.EndsWith("m") && !s.EndsWith("cm");
            string num = s.TrimEnd('m', 'h', 'z', 'k', 'c', ' ');
            if (!double.TryParse(num, NumberStyles.Float, CultureInfo.InvariantCulture, out double v) || v <= 0) return Unknown;
            if (s.EndsWith("cm"))
            {
                switch ((int)v) { case 70: return 420000; case 33: return 902000; case 23: return 1240000; case 13: return 2300000; }
                return Unknown;
            }
            if (meters)
            {
                switch ((int)v)
                {
                    case 160: return 1800; case 80: return 3500; case 60: return 5250; case 40: return 7000;
                    case 30: return 10100; case 20: return 14000; case 17: return 18068; case 15: return 21000;
                    case 12: return 24890; case 10: return 28000; case 6: return 50000; case 4: return 70000;
                    case 2: return 144000;
                }
                return Unknown;
            }
            return BandOfKHz(v * 1000.0);
        }

        public static int QsoBand(object qso)
        {
            if (qso == null) return Unknown;
            int b = BandOfKHz(GetDouble(qso, "Frequency_kHz", "Freq", "Frequency", "RXFrequency_kHz"));
            if (b != Unknown) return b;
            object band = Get(qso, "Band");
            if (band == null) return Unknown;
            if (band is string bs) return BandOfText(bs);
            if (IsNumber(band)) return BandOfKHz(Convert.ToDouble(band, CultureInfo.InvariantCulture) * 1000.0);
            return BandOfText(band.ToString());
        }

        // Aktuální pásmo zaměřeného (aktivního) rádia v DXlogu.
        public static int CurrentBand(object cdata) { return CurrentBand(cdata, 0); }

        // totéž pro dané rádio (1, 2; SO2V: VFO A, B); 0 = to, na kterém se pracuje
        public static int CurrentBand(object cdata, int radio)
        {
            if (cdata == null) return Unknown;
            try
            {
                if (radio == 0) radio = (int)GetDouble(cdata, "FocusedRadio", "ActiveRadio");
                if (radio < 1 || radio > 2) radio = 1;
                object tech = Get(cdata, "OPTechnique");
                double f;
                if (tech != null && tech.ToString() == "SO2V")
                    f = GetDouble(cdata, radio == 1 ? "Radio1_FreqA" : "Radio1_FreqB", "Radio1_ActiveFreq");
                else
                    f = GetDouble(cdata, radio == 1 ? "Radio1_ActiveFreq" : "Radio2_ActiveFreq", "Radio1_ActiveFreq");
                int b = BandOfKHz(f);
                if (b != Unknown) return b;
                object band = Get(cdata, radio == 1 ? "Radio1_ActiveBand" : "Radio2_ActiveBand") ?? Get(cdata, "ActiveBand");
                return band == null ? Unknown
                     : band is string bs ? BandOfText(bs)
                     : IsNumber(band) ? BandOfKHz(Convert.ToDouble(band, CultureInfo.InvariantCulture) * 1000.0)
                     : BandOfText(band.ToString());
            }
            catch { return Unknown; }
        }

        // Kmitočty (Hz), které mají sledovat VFO A a B přijímače: rádio 1 a 2, při
        // jednom rádiu (SO2V) jeho VFO A a B. 0 = DXLog ho nezná.
        public static void RadiosHz(object cdata, out long a, out long b)
        {
            a = b = 0;
            if (cdata == null) return;
            try
            {
                object tech = Get(cdata, "OPTechnique");
                if (tech != null && tech.ToString() == "SO2V")
                {
                    a = Hz(GetDouble(cdata, "Radio1_FreqA", "Radio1_ActiveFreq"));
                    b = Hz(GetDouble(cdata, "Radio1_FreqB"));
                    return;
                }
                a = Hz(GetDouble(cdata, "Radio1_ActiveFreq", "Radio1_FreqA"));
                b = tech != null && tech.ToString() == "SO2R" ? Hz(GetDouble(cdata, "Radio2_ActiveFreq"))
                                                              : Hz(GetDouble(cdata, "Radio2_ActiveFreq", "Radio1_FreqB"));
            }
            catch { }
        }

        // Rádio, na kterém se právě pracuje: 1 nebo 2 (SO2V: VFO A nebo B), 0 = neznámé.
        public static int Focused(object cdata)
        {
            if (cdata == null) return 0;
            try
            {
                double r = GetDouble(cdata, "FocusedRadio", "ActiveRadio");
                return r == 1 ? 1 : r == 2 ? 2 : 0;
            }
            catch { return 0; }
        }

        private static long Hz(double khz)
        {
            return double.IsNaN(khz) || khz < 10 || khz > 1e6 ? 0 : (long)Math.Round(khz * 1000.0);
        }

        // ---------- reflexe ----------
        private const BindingFlags Flags = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
        private static readonly Dictionary<string, MemberInfo> _members = new Dictionary<string, MemberInfo>();

        private static object Get(object o, string name)
        {
            if (o == null) return null;
            Type t = o.GetType();
            string key = t.FullName + "|" + name;
            MemberInfo m;
            lock (_members)
            {
                if (!_members.TryGetValue(key, out m))
                {
                    m = (MemberInfo)t.GetProperty(name, Flags) ?? t.GetField(name, Flags);
                    _members[key] = m;
                }
            }
            try
            {
                if (m is PropertyInfo p && p.GetIndexParameters().Length == 0) return p.GetValue(o, null);
                if (m is FieldInfo f) return f.GetValue(o);
            }
            catch { }
            return null;
        }

        private static double GetDouble(object o, params string[] names)
        {
            foreach (var n in names)
            {
                object v = Get(o, n);
                if (v == null) continue;
                try
                {
                    double d = v is string s
                        ? double.Parse(s.Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture)
                        : Convert.ToDouble(v, CultureInfo.InvariantCulture);
                    if (d != 0) return d;
                }
                catch { }
            }
            return 0;
        }

        private static bool IsNumber(object v)
        {
            return v is int || v is long || v is short || v is byte || v is double || v is float || v is decimal;
        }
    }
}
