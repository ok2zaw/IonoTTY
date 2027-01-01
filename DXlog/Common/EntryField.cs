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
using System.Windows.Forms;

namespace DXLog.net
{
    internal sealed class IonoEntryField
    {
        private static readonly Regex CallTextRx = new Regex(
            @"^(?:[A-Z0-9]{1,4}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?$", RegexOptions.Compiled);
        private static readonly Regex ReportRx = new Regex(@"^59{1,2}$", RegexOptions.Compiled);

        private Control _call, _number;   // pole, kam šla poslední značka / poslední číslo
        private bool _fresh;              // od poslední značky ještě nešlo žádné číslo
        private string _callText = "";    // poslední zapsaná značka
        private int _pos = -1;            // pole, kde jsme skončili: -1 Callsign, 0 první pole za RST...
        private Control _last;            // prvek, kde jsme skončili
        private readonly Dictionary<Control, int> _known = new Dictionary<Control, int>();
        private readonly HashSet<int> _filled = new HashSet<int>();   // pole vyplněná pro _filledFor
        private string _filledFor = "";
        private const int Unknown = -99;

        [DllImport("user32.dll")]
        private static extern IntPtr GetFocus();

        private static Control Focused()
        {
            IntPtr h = GetFocus();
            return h == IntPtr.Zero ? null : Control.FromChildHandle(h);
        }

        private static string TextOf(Control c) { return (c.Text ?? "").Trim().ToUpperInvariant(); }

        private static bool NameHas(Control c, string part)
        {
            return (c.Name ?? "").IndexOf(part, StringComparison.OrdinalIgnoreCase) >= 0;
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
            _number = null;
            _fresh = true;
        }

        private bool IsCall(Control c)
        {
            if (c == null) return _fresh;
            // Není-li to textové pole, může být celý řádek jeden prvek: posun jen jednou po značce.
            if (c == _call) return c is TextBoxBase || _fresh;
            if (c == _number || _known.ContainsKey(c)) return false;
            return NameHas(c, "call") || (c is TextBoxBase && CallTextRx.IsMatch(TextOf(c)));
        }

        private bool IsReport(Control c)
        {
            if (c == null || c == _number || _known.ContainsKey(c)) return false;
            return NameHas(c, "rst") || (c is TextBoxBase && ReportRx.IsMatch(TextOf(c)));
        }

        // Stojí-li kurzor v Callsign nebo v RST, posune ho na první pole za nimi; jinde
        // ho nechá být. Report (599) smí do pole RST. false = z pole Callsign se posunout
        // nepodařilo, číslo by přepsalo značku.
        public bool GoToNumber(string number, Action<string> log)
        {
            Control c = Focused();
            log?.Invoke("number " + number + ": focus " + Describe(c));
            for (int i = 0; i < 4; i++)
            {
                bool call = IsCall(c);
                if (!call && (!IsReport(c) || (i == 0 && ReportRx.IsMatch(number)))) break;
                string before = c?.Text;
                SendKeys.SendWait(" ");
                Control n = Focused();
                if (n == c && c is TextBoxBase)
                {
                    if (c.Text != before) c.Text = before;   // mezera se napsala do pole
                    SendKeys.SendWait("{TAB}");
                    n = Focused();
                }
                _fresh = false;
                c = n;
                log?.Invoke("  moved to " + Describe(c));
            }
            if (IsCall(c)) return false;
            _fresh = false;
            if (!IsReport(c))
            {
                _number = c;
                if (c is TextBoxBase) _known[c] = 0;
                _filled.Add(0);
            }
            _last = c;
            _pos = 0;
            return true;
        }

        // ================= údaj podle závodu =================
        public enum Result { Ready, Ignored, Failed }

        // Najde pro údaj pole podle definice závodu a postaví do něj kurzor.
        // Ignored = v tomto závodě a od této stanice to není předávaný údaj,
        // Failed = do pole se nepodařilo dostat (nic se nemá psát).
        public Result GoTo(string word, object cdata, object main, Action<string> log)
        {
            Control c = Focused();
            bool digits = IonoContest.AllDigits(word);
            // kurzor ve RST a klik na report: patří tam
            if (digits && IsReport(c) && ReportRx.IsMatch(word)) return Result.Ready;
            string call = CurrentCall(c, main);
            if (!string.Equals(call, _filledFor, StringComparison.OrdinalIgnoreCase)) { _filled.Clear(); _filledFor = call; }
            IonoContest k = IonoContest.Current(cdata);
            log?.Invoke("data " + word + " call " + call + " (" + IonoContest.Dxcc(call) + ") contest " +
                        (k == null ? "not recognised" : k.Name + " [" + k.File + "]") + ": focus " + Describe(c));
            int to;
            if (k == null || k.Fields.Count == 0)
            {
                // neznámý závod: číslo do prvního pole, stát/provincie K a VE za číslo, které už tam je
                if (digits) return GoToNumber(word, log) ? Result.Ready : Result.Failed;
                if (!IonoContest.IsStateOrProvince(word.ToUpperInvariant(), IonoContest.Dxcc(call))) return Result.Ignored;
                to = _filled.Contains(0) ? 1 : 0;
                return MoveTo(to, int.MaxValue, log) ? Result.Ready : Result.Failed;
            }
            var acc = new List<int>();
            for (int i = 0; i < k.Fields.Count; i++) if (IonoContest.Accepts(k.Fields[i], word, call)) acc.Add(i);
            if (acc.Count == 0) return Result.Ignored;
            int cur = c != null && _known.TryGetValue(c, out int q) ? q : Unknown;
            if (cur != Unknown && c != _last && acc.Contains(cur)) to = cur;       // kurzor tam dal uživatel
            else
            {
                to = acc.Find(i => !_filled.Contains(i));                           // první ještě nevyplněné
                if (!acc.Contains(to) || _filled.Contains(to)) to = acc.Contains(cur) ? cur : acc[0];   // oprava
            }
            if (!MoveTo(to, k.Fields.Count, log)) return Result.Failed;
            _filled.Add(to);
            return Result.Ready;
        }

        // Mezerník jde Callsign -> první pole -> druhé ... -> Callsign. Neví-li se, kde
        // kurzor stojí, dojde se nejdřív na Callsign.
        private bool MoveTo(int to, int count, Action<string> log)
        {
            Control c = Focused();
            int pos = c != null && !(c is TextBoxBase) ? _pos                       // celý řádek jeden prvek
                    : c != null && _known.TryGetValue(c, out int q) ? q
                    : IsCall(c) || IsReport(c) ? -1 : Unknown;
            for (int i = 0; i < 10 && pos != to; i++)
            {
                string before = c?.Text;
                SendKeys.SendWait(" ");
                Control n = Focused();
                if (n == c && c is TextBoxBase)
                {
                    if (c.Text != before) c.Text = before;   // mezera se napsala do pole
                    SendKeys.SendWait("{TAB}");
                    n = Focused();
                    if (n == c) break;
                }
                c = n;
                if (c is TextBoxBase && IsCall(c)) pos = -1;
                else if (IsReport(c)) { if (pos != Unknown) pos = -1; }
                else if (pos != Unknown && ++pos >= count) pos = c is TextBoxBase ? Unknown : -1;
                if (pos >= 0 && c is TextBoxBase) _known[c] = pos;
                log?.Invoke("  moved to " + Describe(c) + " = field " + pos);
            }
            if (pos != to) return false;
            _fresh = false;
            _pos = pos;
            _last = c;
            return true;
        }

        private string CurrentCall(Control c, object main)
        {
            if (c is TextBoxBase && IsCall(c) && TextOf(c).Length > 0) return TextOf(c);
            if (_call is TextBoxBase && !_call.IsDisposed && c != null && c.Parent == _call.Parent && TextOf(_call).Length > 0) return TextOf(_call);
            // stejné členy čtou veřejné ukázky skriptů (CurrentNewEntryLine.ActualQSO.Callsign)
            string s = Get(Get(Get(main, "CurrentNewEntryLine"), "ActualQSO"), "Callsign") as string;
            return string.IsNullOrWhiteSpace(s) ? _callText : s.Trim().ToUpperInvariant();
        }

        private static object Get(object o, string name)
        {
            const BindingFlags f = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
            try { return o == null ? null : o.GetType().GetProperty(name, f)?.GetValue(o, null) ?? o.GetType().GetField(name, f)?.GetValue(o); }
            catch { return null; }
        }

        private static string Describe(Control c)
        {
            return c == null ? "(none)" : c.GetType().Name + " '" + c.Name + "' text '" + c.Text + "'";
        }
    }
}
