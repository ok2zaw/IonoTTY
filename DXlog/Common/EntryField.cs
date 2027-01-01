// EntryField.cs – zápis předaného údaje (číslo, zóna, stát...) do vstupního řádku DXlogu.
// Co kam patří, určí ContestFields.cs. Sdílí všechna okna s textem (IonoTTY, GRITTY, druhé VFO).
//
// Vstupní řádek v DXLogu 2.6 (z logu uživatele, 1. 1. 2027): UCQSO s prvky KTBox
// txtCallSign, txtSent, txtNr, txtRcvd, txtRecInfo, txtRecInfo2, txtRecInfo3.
// txtRcvd drží report i první údaj dohromady: "599 " nebo "599 ON". KTBox píše přes
// stávající text a výběr nezná, starý údaj se proto musí nejdřív smazat.
// Mezerník jde Callsign -> Rcvd (kurzor za report) -> RecInfo ... -> Callsign.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace DXLog.net
{
    internal sealed class IonoEntryField
    {
        private const string CallField = "txtCallSign", RcvdField = "txtRcvd";
        private static readonly string[] Order = { CallField, RcvdField, "txtRecInfo", "txtRecInfo2", "txtRecInfo3" };
        private static readonly Regex ReportRx = new Regex(@"^[1-5][0-9]{1,2}[A-Z]?(?: +|$)", RegexOptions.Compiled);

        private readonly HashSet<int> _filled = new HashSet<int>();   // pole závodu, která jsme pro _filledFor zapsali
        private string _filledFor = "";
        private Control _last, _dumped;   // kam jsme naposledy psali; řádek už vypsaný do logu

        [DllImport("user32.dll")]
        private static extern IntPtr GetFocus();

        private static Control Focused()
        {
            IntPtr h = GetFocus();
            return h == IntPtr.Zero ? null : Control.FromChildHandle(h);
        }

        private static bool Is(Control c, string name)
        {
            return c != null && string.Equals(c.Name, name, StringComparison.OrdinalIgnoreCase);
        }

        private static bool IsEntry(Control c) { return Array.Exists(Order, n => Is(c, n)); }

        private static Control Sibling(Control c, string name)
        {
            if (c?.Parent == null) return null;
            foreach (Control x in c.Parent.Controls) if (Is(x, name)) return x;
            return null;
        }

        // DXLog může pole přepínat i dodatečně (po aktivaci okna, po klávese): nechat ho to dokončit.
        private static void Settle(int ms)
        {
            int t = Environment.TickCount;
            do { Application.DoEvents(); Thread.Sleep(5); } while (unchecked(Environment.TickCount - t) < ms);
            Application.DoEvents();
        }

        // Volat po zápisu značky.
        public void CallWritten(string call)
        {
            _filled.Clear();
            _filledFor = call;
            _last = null;
        }

        public enum Result { Done, Ignored, Failed }

        // Zapíše údaj do pole podle definice závodu.
        // Ignored = v tomto závodě a od této stanice to není předávaný údaj, nic se nenapsalo.
        public Result Put(string word, object cdata, Action<string> log)
        {
            Settle(30);
            Control c = Focused();
            IonoContest k = IonoContest.Current(cdata);
            string call = (Sibling(c, CallField)?.Text ?? _filledFor).Trim().ToUpperInvariant();
            log?.Invoke("data " + word + " call " + call + " (" + IonoContest.Dxcc(call) + ") contest " +
                        (k == null ? "not recognised" : k.Name + " [" + k.File + "]") + ": focus " + Describe(c));
            Dump(c, log);
            if (!IsEntry(c) && !Is(c, "txtSent") && !Is(c, "txtNr"))
            {
                log?.Invoke("  not an entry field");
                return Result.Failed;
            }
            if (!string.Equals(call, _filledFor, StringComparison.OrdinalIgnoreCase)) { _filled.Clear(); _filledFor = call; _last = null; }

            bool digits = IonoContest.AllDigits(word);
            string target;
            int to;
            if (k == null || k.Fields.Count == 0)
            {
                // neznámý závod: číslo do Rcvd, stát/provincie K a VE za ně, je-li tam další pole
                if (!digits && !IonoContest.IsStateOrProvince(word.ToUpperInvariant(), IonoContest.Dxcc(call))) return Result.Ignored;
                Control second = Sibling(c, Order[2]);
                to = !digits && _filled.Contains(0) && second != null && second.Visible ? 1 : 0;
                target = Order[to + 1];
            }
            else
            {
                var acc = new List<int>();
                for (int i = 0; i < k.Fields.Count; i++) if (IonoContest.Accepts(k.Fields[i], word, call)) acc.Add(i);
                if (acc.Count == 0) { log?.Invoke("  not an exchange item here"); return Result.Ignored; }
                int cur = k.Fields.FindIndex(f => Is(c, "txt" + f.Name));
                if (acc.Contains(cur) && c != _last) to = cur;                          // kurzor tam dal uživatel
                else
                {
                    int free = acc.FindIndex(i => !_filled.Contains(i));
                    to = free >= 0 ? acc[free] : acc.Contains(cur) ? cur : acc[0];      // první nevyplněné, jinak oprava
                }
                target = "txt" + k.Fields[to].Name;
            }
            if (!MoveTo(target, log) || !Write(word, k == null || k.RstVisible, log)) return Result.Failed;
            _filled.Add(to);
            _last = Focused();
            return Result.Done;
        }

        // Zapíše text do pole s kurzorem (Ctrl+klik); report v txtRcvd nechá.
        // false = kurzor není ve vstupním řádku.
        public bool PutHere(string word, object cdata, Action<string> log)
        {
            Settle(30);
            Control c = Focused();
            log?.Invoke("text " + word + ": focus " + Describe(c));
            if (c == null || !IsEntry(c)) return false;
            IonoContest k = IonoContest.Current(cdata);
            if (!Write(word, k == null || k.RstVisible, log)) System.Media.SystemSounds.Beep.Play();
            return true;
        }

        private static bool MoveTo(string target, Action<string> log)
        {
            Control c = Focused();
            for (int i = 0; i < 10; i++)
            {
                if (Is(c, target))
                {
                    Settle(30);                     // nevrátil DXLog kurzor jinam?
                    Control n = Focused();
                    if (n == c) return true;
                    c = n;
                    continue;
                }
                SendKeys.SendWait(" ");
                int t = Environment.TickCount;
                Control m = Focused();
                while (m == c && unchecked(Environment.TickCount - t) < 250) { Settle(10); m = Focused(); }
                log?.Invoke("  Space: " + Describe(m));
                if (m == c || m == null) return false;
                c = m;
            }
            return false;
        }

        // Starý údaj smaže a napíše nový; v txtRcvd zůstane report. Výsledek ověří v poli.
        private static bool Write(string word, bool rstVisible, Action<string> log)
        {
            Control c = Focused();
            string text = c.Text ?? "";
            Match m = Is(c, RcvdField) && rstVisible ? ReportRx.Match(text) : Match.Empty;
            string report = m.Value;
            for (int i = 0; i < 4; i++)
            {
                string now = c.Text ?? "";
                int old = now.TrimEnd().Length - report.Length;
                if (old <= 0) break;
                SendKeys.SendWait("{END}{BS " + old + "}");
                if (c.Text == now)                  // Backspace nezabral: mazat zepředu
                    SendKeys.SendWait("{HOME}" + (report.Length > 0 ? "{RIGHT " + report.Length + "}" : "") + "{DEL " + old + "}");
                log?.Invoke("  cleared: text '" + c.Text + "'");
            }
            if (!Same(c.Text, report)) return false;
            SendKeys.SendWait("{END}" + Escape(word));
            bool ok = Same(c.Text, report + word);
            log?.Invoke((ok ? "  written: text '" : "  WRONG: text '") + c.Text + "'");
            return ok;
        }

        private static bool Same(string a, string b)
        {
            return string.Equals((a ?? "").Replace(" ", ""), (b ?? "").Replace(" ", ""), StringComparison.OrdinalIgnoreCase);
        }

        private static string Escape(string s)
        {
            var sb = new StringBuilder();
            foreach (char c in s)
                if ("+^%~(){}[]".IndexOf(c) >= 0) sb.Append('{').Append(c).Append('}');
                else sb.Append(c);
            return sb.ToString();
        }

        private void Dump(Control c, Action<string> log)
        {
            if (log == null || c?.Parent == null || _dumped == c.Parent) return;
            _dumped = c.Parent;
            foreach (Control x in _dumped.Controls)
                log("    " + x.GetType().FullName + " '" + x.Name + "' " + x.Bounds + (x.Visible ? "" : " hidden") + " text '" + x.Text + "'");
        }

        private static string Describe(Control c)
        {
            if (c == null) return "(none)";
            return c.GetType().FullName + " '" + c.Name + "' text '" + c.Text + "' in " +
                   (c.Parent == null ? "-" : c.Parent.GetType().FullName + " '" + c.Parent.Name + "'");
        }
    }
}
