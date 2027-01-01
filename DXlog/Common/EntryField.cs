// EntryField.cs – posun kurzoru ve vstupním řádku DXlogu před zápisem čísla spojení.
// Sdílí všechna okna s textem (IonoTTY, GRITTY, druhé VFO).
//
// Po kliku na značku stojí kurzor v poli Callsign, po Tab v poli RST. Číslo patří
// až do prvního pole za nimi. Mezerník v DXlogu skáče po polích a RST vynechává,
// Tab jde i přes RST (dxlog.net, Keyboard and text functions). Jména polí nejsou
// zdokumentovaná, proto se pole pozná podle jména, obsahu i podle toho, kam jsme
// naposledy psali značku a číslo.

using System;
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
        public void CallWritten()
        {
            _call = Focused();
            _number = null;
            _fresh = true;
        }

        private bool IsCall(Control c)
        {
            if (c == null) return _fresh;
            // Není-li to textové pole, může být celý řádek jeden prvek: posun jen jednou po značce.
            if (c == _call) return c is TextBoxBase || _fresh;
            if (c == _number) return false;
            return NameHas(c, "call") || (c is TextBoxBase && CallTextRx.IsMatch(TextOf(c)));
        }

        private bool IsReport(Control c)
        {
            if (c == null || c == _number) return false;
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
            if (!IsReport(c)) _number = c;
            return true;
        }

        private static string Describe(Control c)
        {
            return c == null ? "(none)" : c.GetType().Name + " '" + c.Name + "' text '" + c.Text + "'";
        }
    }
}
