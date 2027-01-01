// EntryField.cs – posun kurzoru ve vstupním řádku DXlogu před zápisem předaného údaje
// (číslo, zóna, stát...; co kam patří, určí ContestFields.cs).
// Sdílí všechna okna s textem (IonoTTY, GRITTY, druhé VFO).
//
// Po kliku na značku stojí kurzor v poli Callsign, po Tab v poli RST. Číslo patří
// až do prvního pole za nimi. Mezerník v DXlogu skáče po polích a RST vynechává,
// Tab jde i přes RST (dxlog.net, Keyboard and text functions). Jména polí nejsou
// zdokumentovaná, proto se pole pozná podle jména, obsahu i podle toho, kam jsme
// naposledy psali značku a číslo.

using System;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace DXLog.net
{
    internal sealed class IonoEntryField
    {
        private static readonly Regex CallTextRx = new Regex(
            @"^(?:[A-Z0-9]{1,4}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?$", RegexOptions.Compiled);
        private static readonly Regex ReportRx = new Regex(@"^59{1,2}$", RegexOptions.Compiled);

        // Pole se pozná podle prvku a jeho místa v okně: DXLog může mít na každé pole
        // vlastní prvek, nebo jeden, který po řádku přesouvá.
        private struct Spot : IEquatable<Spot>
        {
            public Control C;
            public int X, Y;
            public bool Equals(Spot o) { return ReferenceEquals(C, o.C) && X == o.X && Y == o.Y; }
            public override bool Equals(object o) { return o is Spot s && Equals(s); }
            public override int GetHashCode() { return (C == null ? 0 : C.GetHashCode()) ^ (X * 397) ^ Y; }
            public bool IsText { get { return C is TextBoxBase; } }
            public string Text { get { return C == null ? "" : (C.Text ?? "").Trim().ToUpperInvariant(); } }
        }

        private const int Unknown = -99;  // -1 Callsign, 0 první pole za RST, 1 druhé...
        private Spot _call, _last;        // pole poslední značky; kde jsme naposledy skončili
        private string _callText = "";
        private Control _dumped;
        private bool _inPlace;            // všechna pole jsou jeden prvek na jednom místě
        private int _pos = Unknown;       // číslo pole _last
        private readonly Dictionary<Spot, int> _known = new Dictionary<Spot, int>();
        private readonly HashSet<int> _filled = new HashSet<int>();   // pole vyplněná pro _filledFor
        private string _filledFor = "";

        [DllImport("user32.dll")]
        private static extern IntPtr GetFocus();

        private static Spot Focused()
        {
            IntPtr h = GetFocus();
            Control c = h == IntPtr.Zero ? null : Control.FromChildHandle(h);
            var s = new Spot { C = c };
            Form f = c?.FindForm();
            if (f != null)
            {
                var p = f.PointToClient(c.PointToScreen(System.Drawing.Point.Empty));
                s.X = p.X; s.Y = p.Y;
            }
            return s;
        }

        private static bool NameHas(Spot s, string part)
        {
            return s.C != null && (s.C.Name ?? "").IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0;
        }

        // DXLog může pole přepínat i dodatečně (po aktivaci okna, po klávese): nechat ho to dokončit.
        private static void Settle(int ms)
        {
            int t = Environment.TickCount;
            do { Application.DoEvents(); Thread.Sleep(5); } while (unchecked(Environment.TickCount - t) < ms);
            Application.DoEvents();
        }

        // Volat po zápisu značky, kurzor ještě stojí v poli Callsign.
        public void CallWritten(string call)
        {
            _call = _last = Focused();
            _callText = call;
            _pos = -1;
            _known.Clear();
            _filled.Clear();
            _filledFor = call;
        }

        // Číslo pole, kde kurzor stojí: -1 i pro RST (mezerník z něj jde na první pole).
        private int PosOf(Spot s)
        {
            if (s.Equals(_last)) return _pos;      // i když je celý řádek jeden prvek
            if (!s.IsText) return Unknown;
            if (s.Equals(_call)) return -1;
            if (_known.TryGetValue(s, out int k)) return k;
            return IsCall(s) || IsReport(s) ? -1 : Unknown;
        }

        private bool IsCall(Spot s)
        {
            if (!s.IsText || _known.ContainsKey(s)) return false;
            return s.Equals(_call) || NameHas(s, "call") || CallTextRx.IsMatch(s.Text);
        }

        private bool IsReport(Spot s)
        {
            if (!s.IsText || _known.ContainsKey(s) || s.Equals(_call)) return false;
            return NameHas(s, "rst") || ReportRx.IsMatch(s.Text);
        }

        public enum Result { Ready, Ignored, Failed }

        // Najde pro údaj pole podle definice závodu a postaví do něj kurzor.
        // Ignored = v tomto závodě a od této stanice to není předávaný údaj,
        // Failed = do pole se nepodařilo dostat (nic se nemá psát).
        public Result GoTo(string word, object cdata, object main, Action<string> log)
        {
            Settle(40);
            Spot c = Focused();
            bool digits = IonoContest.AllDigits(word);
            IonoContest k = IonoContest.Current(cdata);
            string call = CurrentCall(c, main);
            log?.Invoke("data " + word + " call " + call + " (" + IonoContest.Dxcc(call) + ") contest " +
                        (k == null ? "not recognised" : k.Name + " [" + k.File + "]") + ": focus " + Describe(c) + " = field " + PosOf(c));
            if (log != null && c.C?.Parent != null && !ReferenceEquals(_dumped, c.C.Parent))
            {
                _dumped = c.C.Parent;            // jednou: co je na vstupním řádku
                foreach (Control x in _dumped.Controls)
                    log("    " + x.GetType().FullName + " '" + x.Name + "' " + x.Bounds + (x.Visible ? "" : " hidden") + " text '" + x.Text + "'");
            }
            // kurzor v RST a klik na report: patří tam
            if (digits && IsReport(c) && ReportRx.IsMatch(word)) return Result.Ready;
            if (!string.Equals(call, _filledFor, StringComparison.OrdinalIgnoreCase)) { _filled.Clear(); _filledFor = call; }
            int cur = PosOf(c), to, count = int.MaxValue;
            if (k == null || k.Fields.Count == 0)
            {
                // neznámý závod: číslo do prvního pole (jinde zůstane), stát/provincie K a VE za ně
                if (digits) { if (cur != -1) return Result.Ready; to = 0; }
                else if (!IonoContest.IsStateOrProvince(word.ToUpperInvariant(), IonoContest.Dxcc(call))) return Result.Ignored;
                else to = _filled.Contains(0) ? 1 : 0;
            }
            else
            {
                count = k.Fields.Count;
                var acc = new List<int>();
                for (int i = 0; i < count; i++) if (IonoContest.Accepts(k.Fields[i], word, call)) acc.Add(i);
                if (acc.Count == 0) { log?.Invoke("  not an exchange item here"); return Result.Ignored; }
                if (acc.Contains(cur) && !c.Equals(_last)) to = cur;                    // kurzor tam dal uživatel
                else
                {
                    int free = acc.FindIndex(i => !_filled.Contains(i));
                    to = free >= 0 ? acc[free] : acc.Contains(cur) ? cur : acc[0];      // první nevyplněné, jinak oprava
                }
            }
            if (!MoveTo(to, count, log)) { log?.Invoke("  failed"); return Result.Failed; }
            if (digits || k != null) _filled.Add(to);
            return Result.Ready;
        }

        // Mezerník jde Callsign -> první pole -> druhé ... -> Callsign a RST vynechává.
        // Kroky se počítají od Callsign; neví-li se, kde kurzor stojí, dojde se nejdřív tam.
        private bool MoveTo(int to, int count, Action<string> log)
        {
            Spot c = Focused();
            int pos = PosOf(c);
            for (int i = 0; i < 12; i++)
            {
                if (pos == to)
                {
                    // DXLog mohl kurzor mezitím vrátit: chvíli počkat a ověřit
                    Settle(40);
                    Spot n = Focused();
                    if (n.Equals(c)) { _last = c; _pos = pos; return true; }
                    log?.Invoke("  moved away to " + Describe(n));
                    c = n;
                    pos = PosOf(c);
                    continue;
                }
                string before = c.C?.Text;
                SendKeys.SendWait(" ");
                Spot m = Focused();
                if (c.IsText && !_inPlace)
                {
                    int t = Environment.TickCount;      // přesun poznáme podle prvku, místa nebo obsahu
                    while (m.Equals(c) && m.C.Text == before && unchecked(Environment.TickCount - t) < 250) { Settle(10); m = Focused(); }
                    if (m.Equals(c) && (m.C.Text == before || m.C.Text == before + " "))
                    {
                        if (m.C.Text != before) m.C.Text = before;      // mezera se napsala do pole
                        log?.Invoke("  Space did not move from " + Describe(c));
                        _last = new Spot();             // kde kurzor stojí, se neví
                        _pos = Unknown;
                        return false;
                    }
                }
                bool inPlace = m.Equals(c);             // pole se liší jen obsahem: dál jen počítat
                if (inPlace && c.IsText) _inPlace = true;
                c = m;
                if (pos != Unknown)
                {
                    if (!(IsReport(c) && !inPlace && NameHas(c, "rst"))) pos++;
                    if (pos >= count) pos = -1;
                }
                if (!inPlace && c.IsText && (c.Equals(_call) || NameHas(c, "call"))) pos = -1;
                else if (pos == Unknown && !inPlace && IsCall(c)) pos = -1;
                if (pos >= 0 && !inPlace && c.IsText) _known[c] = pos;
                log?.Invoke("  Space: " + Describe(c) + " = field " + pos);
            }
            return false;
        }

        private string CurrentCall(Spot c, object main)
        {
            if (PosOf(c) == -1 && IsCall(c) && c.Text.Length > 0) return c.Text;
            // stejné členy čtou veřejné ukázky skriptů (CurrentNewEntryLine.ActualQSO.Callsign)
            string s = Get(Get(Get(main, "CurrentNewEntryLine"), "ActualQSO"), "Callsign") as string;
            if (!string.IsNullOrWhiteSpace(s)) return s.Trim().ToUpperInvariant();
            return _callText;
        }

        private static object Get(object o, string name)
        {
            const BindingFlags f = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
            try { return o == null ? null : o.GetType().GetProperty(name, f)?.GetValue(o, null) ?? o.GetType().GetField(name, f)?.GetValue(o); }
            catch { return null; }
        }

        public static string FocusText() { return Describe(Focused()); }

        private static string Describe(Spot s)
        {
            if (s.C == null) return "(none)";
            return s.C.GetType().FullName + " '" + s.C.Name + "' #" + s.C.Handle.ToInt64().ToString("X") + " at " + s.X + "," + s.Y +
                   " text '" + s.C.Text + "' in " + (s.C.Parent == null ? "-" : s.C.Parent.GetType().FullName + " '" + s.C.Parent.Name + "'");
        }
    }
}
