// ExtSdr.cs – Custom Form pro DXLog.net: ovládání SDR (TRX-DUO), ze kterého
// přijímá IonoTTY. Volby VFO A / B a Stereo A / B, anténa, kmitočet obou VFO a
// zisk ze sterea. Koho VFO sledují, se volí jen v IonoTTY. Okno posílá IonoTTY kmitočty rádií z DXLogu, takže SDR sleduje
// rádio i bez TCI. Popis zpráv: win/sdrctl.h a DXlog/docs/PROTOCOL.md.
//
// Build: .NET Framework 4.8, x86, reference na DXLog.net.exe (build.bat).
// Instalace: DLL do %appdata%\DXLog.net\CustomForms, v DXLogu menu Custom.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace DXLog.net
{
    public partial class ExtSdr : KForm
    {
        // --- identifikace pro DXLog (unikátní; 1101–1105 mají ostatní okna IonoTTY) ---
        public static string CusWinName { get { return "IonoTTY SDR"; } }
        public static int CusFormID { get { return 1106; } }
        private const string Title = "IonoTTY SDR";
        private const string Magic = "IONOSDR1;";
        private const int Port1 = 52066;         // druhé okno IonoTTY má port o 1 vyšší

        // --- nastavení (%appdata%\DXLog.net\ExtSdr.ini) ---
        private int Which = 0;                   // 0 první, 1 druhé okno IonoTTY
        private bool Light = false;
        private bool Jump = true;                // VFO A / B podle rádia, na kterém se v DXLogu pracuje

        private static string IniPath
        {
            get
            {
                return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "DXLog.net", "ExtSdr.ini");
            }
        }

        private readonly ContestData _cdata;
        private FrmMain _main;
        private UdpClient _udp;
        private volatile bool _running;
        private System.Windows.Forms.Timer _timer;
        private Dictionary<string, string> _st = new Dictionary<string, string>();   // poslední stav z IonoTTY
        private int _tAnswer, _tSent, _tOther;
        private bool _live;
        private long _dx1 = -1, _dx2 = -1;
        private int _focus;                      // naposled zaměřené rádio, 0 = ještě neznámé

        private static readonly string[] Modes = { "A", "B", "AS", "BS" };
        private readonly Button[] _mode = new Button[4];
        private Button _ant, _band;
        private readonly Label[] _name = new Label[2], _side = new Label[2];
        private readonly TextBox[] _khz = new TextBox[2];
        private Label _status;
        private readonly GainBar[] _bar = new GainBar[2];
        private ContextMenuStrip _menu;
        private ToolTip _tip;

        public ExtSdr() { BuildUi(); }

        public ExtSdr(ContestData cdata)
        {
            _cdata = cdata;
            BuildUi();
            FormLayoutChangeEvent += InitializeLayout;
        }

        // ================= vzhled =================
        private Button Btn(string text, string tip, Action click)
        {
            var b = new Button { Text = text, FlatStyle = FlatStyle.Flat, TabStop = false, UseMnemonic = false, Margin = Padding.Empty };
            b.FlatAppearance.BorderSize = 1;
            b.Click += (s, e) => { click(); BackToLog(); };
            _tip.SetToolTip(b, tip);
            Controls.Add(b);
            return b;
        }

        private void BuildUi()
        {
            Text = Title;
            FormID = CusFormID;
            Name = "ExtSdrIonoTTY";              // DXLog rozlišuje okna podle Name a FormID
            ClientSize = new Size(390, 112);
            LoadConfig();
            _tip = new ToolTip();
            string[] mt = { "VFO A", "VFO B", "Stereo A", "Stereo B" };
            string[] tt = { "Decode VFO A (radio 1), one antenna", "Decode VFO B (radio 2), one antenna",
                            "Decode VFO A from both antennas (Stereo RX)", "Decode VFO B from both antennas (Stereo RX)" };
            for (int i = 0; i < 4; i++) { int k = i; _mode[i] = Btn(mt[i], tt[i], () => Send("mode=" + Modes[k] + ";")); }
            _ant = Btn("ANT 1", "Antenna input of the SDR: IN1 / IN2", () => Send("ant=" + (Val("ant") == "2" ? 1 : 2) + ";"));
            _band = Btn("Band", "IonoTTY's spectrum and waterfall of the whole 48 kHz", () => Send("show=band;"));
            for (int v = 0; v < 2; v++)
            {
                int k = v;
                _name[v] = new Label { Text = v == 0 ? "A" : "B", TextAlign = ContentAlignment.MiddleCenter, AutoSize = false };
                _side[v] = new Label { TextAlign = ContentAlignment.MiddleLeft, AutoSize = false };
                _khz[v] = new TextBox { TextAlign = HorizontalAlignment.Right, TabStop = false, BorderStyle = BorderStyle.FixedSingle };
                _khz[v].KeyDown += (s, e) =>
                {
                    if (e.KeyCode == Keys.Enter) { e.SuppressKeyPress = true; Typed(k); BackToLog(); }
                    else if (e.KeyCode == Keys.Escape) { e.SuppressKeyPress = true; BackToLog(); }
                };
                _khz[v].MouseUp += (s, e) => { if (!_khz[k].ReadOnly && _khz[k].SelectionLength == 0) _khz[k].SelectAll(); };
                _khz[v].LostFocus += (s, e) => ShowState();
                _khz[v].MouseWheel += (s, e) => Step(k, Math.Sign(e.Delta));
                Controls.AddRange(new Control[] { _name[v], _khz[v], _side[v] });
            }
            _status = new Label { AutoSize = false, TextAlign = ContentAlignment.MiddleLeft, UseMnemonic = false };
            Controls.Add(_status);
            for (int v = 0; v < 2; v++)
            {
                _bar[v] = new GainBar();
                _tip.SetToolTip(_bar[v], "VFO " + "AB"[v] + ", Stereo RX: what combining the two antennas gives over the better one.\n"
                    + "Green, right of the line (+): it helps. Red, left of it (\u2212): it is worse than one antenna.\n"
                    + "\u2013: no station yet, or a mode with a fixed phase (Manual, Sum), which is not measured.\n"
                    + "The VFO not in use needs A + B in IonoTTY and to have been left in Stereo.");
                Controls.Add(_bar[v]);
            }
            _menu = new ContextMenuStrip();
            _menu.Opening += (s, e) => { FillMenu(); e.Cancel = false; };
            FillMenu();
            ContextMenuStrip = _menu;
            Resize += (s, e) => Arrange();
            Colour();
            Arrange();
            ShowState();
            _timer = new System.Windows.Forms.Timer { Interval = 150 };
            _timer.Tick += (s, e) => { try { Tick(); } catch (Exception) { } };   // chyba tady nesmí shodit DXLog
        }

        // řádky se roztáhnou na šířku okna, výška je daná písmem
        private void Arrange()
        {
            if (_status == null) return;
            int w = Math.Max(200, ClientSize.Width), m = 4, h = Font.Height + 9, y = m;
            int[] part = { 15, 15, 19, 19, 17, 15 };
            Button[] row = { _mode[0], _mode[1], _mode[2], _mode[3], _ant, _band };
            int sum = 0, x0 = m, free = w - 2 * m - 5 * 3;
            for (int i = 0; i < 6; i++)
            {
                int x1 = m + free * (sum + part[i]) / 100 + 3 * i;
                row[i].SetBounds(x0, y, x1 - x0, h);
                x0 = x1 + 3;
                sum += part[i];
            }
            y += h + 4;
            int kw = TextRenderer.MeasureText("00000.00", _khz[0].Font).Width + 8, lsb = TextRenderer.MeasureText("LSB", Font).Width + 4;
            bool one = w >= 2 * (m + 24 + kw + lsb);     // obě VFO vedle sebe, v úzkém okně pod sebou
            for (int v = 0; v < 2; v++)
            {
                int x = m + (one && v == 1 ? (w - m) / 2 : 0), xe = one && v == 0 ? m + (w - m) / 2 : w;
                _name[v].SetBounds(x, y, 18, h);
                _khz[v].SetBounds(x + 20, y + (h - _khz[v].Height) / 2, kw, h);
                _side[v].SetBounds(x + 24 + kw, y, Math.Max(lsb, xe - x - 26 - kw), h);
                int by = y + h + 2;
                _bar[v].SetBounds(x, by, xe - x - (one && v == 0 ? 8 : m), h - 4);
                if (!one || v == 1) y = by + h;
            }
            _status.SetBounds(m, y, w - 2 * m, Math.Max(h - 4, ClientSize.Height - y - 2));
            _need = y + h - 2;
        }
        private int _need;                       // výška, do které se všechno vejde
        private bool _grown;

        private struct Pal { public Color Bg, Text, Dim, Face, Edge, On, OnText, Field; }
        private Pal P
        {
            get
            {
                return Light
                    ? new Pal { Bg = SystemColors.Control, Text = Color.Black, Dim = Color.DimGray, Face = Color.WhiteSmoke, Edge = Color.Silver,
                                On = Color.FromArgb(219, 164, 28), OnText = Color.Black, Field = Color.White }
                    : new Pal { Bg = Color.FromArgb(24, 24, 24), Text = Color.FromArgb(232, 228, 218), Dim = Color.FromArgb(154, 154, 154),
                                Face = Color.FromArgb(42, 42, 42), Edge = Color.FromArgb(80, 80, 80),
                                On = Color.FromArgb(219, 164, 28), OnText = Color.Black, Field = Color.FromArgb(12, 12, 12) };
            }
        }

        private void Paint1(Button b, bool on)
        {
            Pal p = P;
            Color bg = on ? p.On : p.Face, fg = on ? p.OnText : p.Text, ed = on ? p.On : p.Edge;
            if (b.BackColor != bg) b.BackColor = bg;
            if (b.ForeColor != fg) b.ForeColor = fg;
            if (b.FlatAppearance.BorderColor != ed) b.FlatAppearance.BorderColor = ed;
        }

        private void Colour()
        {
            Pal p = P;
            BackColor = p.Bg;
            foreach (Label l in new[] { _name[0], _name[1], _side[0], _side[1], _status }) { l.BackColor = p.Bg; l.ForeColor = p.Text; }
            for (int v = 0; v < 2; v++) { _khz[v].BackColor = p.Field; _khz[v].ForeColor = p.Text; }
            Paint1(_band, false);
            foreach (GainBar g in _bar) { g.Light = Light; g.Invalidate(); }
        }

        private static void Set(Control c, string t) { if (c.Text != t) c.Text = t; }

        private void ShowState()
        {
            if (_status == null) return;
            bool run = _live && Val("rx") != "off";
            string mode = run ? Val("mode") : "", ant = Val("ant") == "2" ? "2" : "1";
            for (int i = 0; i < 4; i++) { Paint1(_mode[i], mode == Modes[i]); _mode[i].Enabled = run; }
            Set(_ant, "ANT " + ant);
            Paint1(_ant, false);
            _ant.Enabled = run && !mode.EndsWith("S");
            _band.Enabled = run;
            Pal p = P;
            for (int v = 0; v < 2; v++)
            {
                string n = (v + 1).ToString();
                bool led = Val("led" + n) == "1";
                long hz;
                bool ok = long.TryParse(Val("hz" + n), NumberStyles.Integer, CultureInfo.InvariantCulture, out hz) && run;
                bool ro = !run || led;
                if (_khz[v].ReadOnly != ro) _khz[v].ReadOnly = ro;
                _khz[v].BackColor = p.Field;                 // ReadOnly by ho přebarvil
                Color fc = ro ? p.Dim : p.Text;
                if (_khz[v].ForeColor != fc) _khz[v].ForeColor = fc;
                if (ro || !_khz[v].Focused) Set(_khz[v], ok ? (hz / 1000.0).ToString("0.00", CultureInfo.InvariantCulture) : "");
                string src = Val("src" + n);
                Set(_side[v], !ok ? "" : Val("sb" + n) + (src == "dxlog" && !led ? "  no frequency yet" : src == "dxlog" ? "" : "  " + SrcName(src)));
                string tip = !run ? "" : src == "here"
                    ? "Type kHz and Enter, or turn the wheel (100 Hz, with Ctrl 1 kHz).\nTo follow DXLog: right-click, SDR settings in IonoTTY."
                    : "Follows " + (src == "dxlog" ? "DXLog radio " + n : SrcName(src)) + ". Set in IonoTTY: right-click, SDR settings.";
                if (_tip.GetToolTip(_khz[v]) != tip) _tip.SetToolTip(_khz[v], tip);
                bool act = mode.Length > 0 && mode[0] == 'A' + v;
                Color nc = act ? p.On : p.Text;
                if (_name[v].ForeColor != nc) _name[v].ForeColor = nc;
            }
            Set(_status, Status());
            bool one = Val("same") == "1";
            for (int v = 0; v < 2; v++)
            {
                double g;
                string n = (v + 1).ToString();
                bool main = mode.StartsWith(v == 0 ? "A" : "B"), on = Val("st" + n) == "1" && !one;
                bool has = double.TryParse(Val("gain" + n), NumberStyles.Float, CultureInfo.InvariantCulture, out g);
                _bar[v].Set(on ? "" : !main && Val("both") != "1" ? "A+B off" : "Stereo off", on && has ? g : double.NaN);
                if (_bar[v].Visible != run) _bar[v].Visible = run;
            }
            if (run && !_grown)                  // DXLog obnovil nižší okno ze starší verze
            {
                _grown = true;
                if (ClientSize.Height < _need) ClientSize = new Size(ClientSize.Width, _need);
            }
        }

        private string Status()
        {
            if (!_live) return "No answer from IonoTTY" + (Which == 1 ? " (second window)" : "") + ". It must run on this computer.";
            switch (Val("rx"))
            {
                case "off": return "IonoTTY does not receive from the SDR: its Settings, Receive from.";
                case "search": return "IonoTTY is looking for the SDR\u2026";
                case "busy": return "The SDR " + Val("ip") + " is in use by another program.";
            }
            if (Val("mode").EndsWith("S") && Val("same") == "1") return "IN1 and IN2 are one input: no Stereo RX (start.sh).";
            return "IN1 " + Val("in1") + "  IN2 " + Val("in2") + " dBFS";
        }

        private static string SrcName(string s)
        {
            return s == "tci" ? "TCI" : s == "n1mm" ? "N1MM" : s == "dxlog" ? "DXLog" : "by hand";
        }

        private string Val(string k)
        {
            string s;
            return _st.TryGetValue(k, out s) ? s : "";
        }

        // ================= ladění =================
        private void Typed(int v)
        {
            double k;
            if (_khz[v].ReadOnly) return;
            if (!double.TryParse(_khz[v].Text.Trim().Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture, out k)) return;
            if (k >= 10 && k <= 61000) Send("hz" + (v + 1) + "=" + (long)Math.Round(k * 1000) + ";");
        }

        private void Step(int v, int dir)
        {
            long hz;
            if (_khz[v].ReadOnly || !long.TryParse(Val("hz" + (v + 1)), out hz)) return;
            int st = (ModifierKeys & Keys.Control) != 0 ? 1000 : 100;
            hz = (hz / st + dir) * st;
            _st["hz" + (v + 1)] = hz.ToString(CultureInfo.InvariantCulture);     // další zub kolečka nečeká na odpověď
            _khz[v].Text = (hz / 1000.0).ToString("0.00", CultureInfo.InvariantCulture);
            Send("hz" + (v + 1) + "=" + hz + ";");
        }

        // ================= DXLog, IonoTTY =================
        public override void InitializeLayout()
        {
            // celá velikost písma a try: viz ExtDecoder.cs (pád KForm v novém logu)
            try { base.InitializeLayout(new Font("Segoe UI", 9f)); }
            catch (Exception) { }
            if (_main == null) _main = (ParentForm ?? Owner) as FrmMain;
            Colour();                            // KForm mohl nastavit barvy a písmo DXLogu
            Arrange();
            ShowState();
            StartUdp();
            _timer.Start();
        }

        private void StartUdp()
        {
            if (_running) return;
            try { _udp = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0)); }
            catch (SocketException) { return; }
            _running = true;
            UdpClient u = _udp;
            new Thread(() => RxLoop(u)) { IsBackground = true, Name = "ExtSdrRx" }.Start();
        }

        private void StopUdp()
        {
            _running = false;
            try { if (_udp != null) _udp.Close(); } catch (Exception) { }
            _udp = null;
        }

        private void RxLoop(UdpClient u)
        {
            var from = new IPEndPoint(IPAddress.Any, 0);
            while (_running)
            {
                try
                {
                    string s = Encoding.ASCII.GetString(u.Receive(ref from));
                    int port = from.Port;
                    if (!s.StartsWith(Magic, StringComparison.Ordinal)) continue;
                    var d = new Dictionary<string, string>();
                    foreach (string kv in s.Substring(Magic.Length).Split(';'))
                    {
                        int eq = kv.IndexOf('=');
                        if (eq > 0) d[kv.Substring(0, eq)] = kv.Substring(eq + 1);
                    }
                    BeginInvoke((Action)(() => Answer(port, d)));
                }
                catch (SocketException) { if (!_running) break; Thread.Sleep(20); }    // IonoTTY neběží: port unreachable
                catch (ObjectDisposedException) { break; }
                catch (InvalidOperationException) { }    // okno ještě/už nemá handle
            }
        }

        private void Answer(int port, Dictionary<string, string> d)
        {
            if (IsDisposed || port != Port1 + Which) return;
            _st = d;
            _tAnswer = Environment.TickCount;
            _live = true;
            ShowState();
        }

        private void Out(string s, int port)
        {
            if (_udp == null) return;
            byte[] b = Encoding.ASCII.GetBytes(Magic + s);
            try { _udp.Send(b, b.Length, new IPEndPoint(IPAddress.Loopback, port)); }
            catch (SocketException) { }
            catch (ObjectDisposedException) { }
        }

        private string Dials() { return "dx1=" + _dx1 + ";dx2=" + _dx2 + ";"; }

        private void Send(string cmd)
        {
            Out(Dials() + cmd, Port1 + Which);
            _tSent = Environment.TickCount;
        }

        private void Tick()
        {
            int now = Environment.TickCount;
            long a, b;
            IonoWorkedBands.RadiosHz(_cdata, out a, out b);
            bool moved = a != _dx1 || b != _dx2;
            _dx1 = a; _dx2 = b;
            // jen při přeskoku: ručně zvolené VFO vydrží do dalšího
            int f = IonoWorkedBands.Focused(_cdata);
            bool jump = f != 0 && _focus != 0 && f != _focus && Jump && _live;
            if (f != 0) _focus = f;
            if (jump) Send(f == 2 ? "vfo=B;" : "vfo=A;");
            else if (moved || unchecked(now - _tSent) >= (Val("st1") == "1" || Val("st2") == "1" ? 140 : 450)) Send("");   // ukazatel zisku ať je živý
            if (moved || unchecked(now - _tOther) >= 1500)      // i druhé okno IonoTTY může sledovat DXLog
            {
                Out(Dials(), Port1 + 1 - Which);
                _tOther = now;
            }
            if (_live && unchecked(now - _tAnswer) > 2000) { _live = false; ShowState(); }
        }

        // klávesnice patří vstupnímu řádku DXLogu
        private void BackToLog()
        {
            try { ActiveControl = null; if (_main != null) _main.Activate(); } catch (Exception) { }
        }

        // ================= menu =================
        private static void Empty(ContextMenuStrip m)
        {
            var old = new ToolStripItem[m.Items.Count];
            m.Items.CopyTo(old, 0);
            m.Items.Clear();
            foreach (var o in old) o.Dispose();
        }

        private ToolStripMenuItem Item(string text, bool on, Action a)
        {
            return new ToolStripMenuItem(text, null, (s, e) => { a(); BackToLog(); }) { Checked = on };
        }

        private void FillMenu()
        {
            Empty(_menu);
            _menu.Items.Add(Item("SDR settings in IonoTTY\u2026", false, () => Send("show=sdr;")));
            _menu.Items.Add(Item("Band window in IonoTTY", false, () => Send("show=band;")));
            _menu.Items.Add(Item("Show IonoTTY", false, () => Send("show=main;")));
            _menu.Items.Add(new ToolStripSeparator());
            _menu.Items.Add(Item("Control the first IonoTTY window", Which == 0, () => SetWhich(0)));
            _menu.Items.Add(Item("Control the second IonoTTY window", Which == 1, () => SetWhich(1)));
            _menu.Items.Add(new ToolStripSeparator());
            _menu.Items.Add(Item("Decode the other VFO too (window IonoTTY other VFO)", Val("both") == "1",
                () => Send("both=" + (Val("both") == "1" ? 0 : 1) + ";")));
            _menu.Items.Add(Item("Change VFO A / B with the radio in use in DXLog", Jump, () => { Jump = !Jump; SaveConfig(); }));
            _menu.Items.Add(Item("Light colours", Light, () => { Light = !Light; Colour(); ShowState(); SaveConfig(); }));
        }

        private void SetWhich(int w)
        {
            Which = w;
            _live = false;
            ShowState();
            Send("");
            SaveConfig();
        }

        // ================= zisk ze sterea =================
        // Jako řádek Gain v okně Stereo RX v IonoTTY: 24 dílků po 0,75 dB od -6 do
        // +12 dB, čárka je 0. Vpravo hodnota se znaménkem.
        private sealed class GainBar : Control
        {
            public bool Light;
            private string _off = "";            // proč nesvítí, "" = stereo běží
            private double _db = double.NaN;

            public GainBar()
            {
                SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint
                    | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
                SetStyle(ControlStyles.Selectable, false);
                TabStop = false;
                Visible = false;
            }

            public void Set(string off, double db)
            {
                if (_off == off && (_db == db || double.IsNaN(_db) && double.IsNaN(db))) return;
                _off = off; _db = db;
                Invalidate();
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                Graphics g = e.Graphics;
                g.Clear(Parent != null ? Parent.BackColor : Color.Black);
                Color text = Light ? Color.Black : Color.FromArgb(232, 228, 218), dim = Light ? Color.DimGray : Color.FromArgb(120, 120, 120);
                const double lo = -6, step = 0.75;
                const int n = 24;
                int vw = Math.Max(TextRenderer.MeasureText("+00.0 dB", Font).Width, TextRenderer.MeasureText("Stereo off", Font).Width), w = Width - vw, h = Height;
                if (w < 2 * n) return;
                bool has = _off == "" && !double.IsNaN(_db);
                using (var b = new SolidBrush(Color.FromArgb(14, 18, 26))) g.FillRectangle(b, 0, 3, w, h - 6);
                for (int k = 0; k < n; k++)
                {
                    double a = lo + k * step, z = a + step;
                    bool lit = has && (_db >= 0 ? a >= -1e-9 && a < _db : z <= 1e-9 && z > _db);
                    Color c = z <= 1e-9 ? Color.FromArgb(235, 80, 60) : a < 2.99 ? Color.FromArgb(120, 200, 90) : Color.FromArgb(60, 230, 110);
                    if (!lit) c = Color.FromArgb(c.R / 5 + 12, c.G / 5 + 14, c.B / 5 + 20);
                    int x0 = 1 + (w - 2) * k / n, x1 = 1 + (w - 2) * (k + 1) / n;
                    using (var b = new SolidBrush(c)) g.FillRectangle(b, x0, 5, x1 - x0 - 1, h - 10);
                }
                using (var b = new SolidBrush(Light ? Color.Black : Color.FromArgb(232, 228, 218)))
                    g.FillRectangle(b, (w - 2) * 8 / n, 1, 1, h - 2);            // 0 dB
                string s = _off != "" ? _off : !has ? "\u2013" : (_db < 0 ? "\u2212" : "+") + Math.Abs(_db).ToString("0.0", CultureInfo.InvariantCulture) + " dB";
                Color tc = !has ? dim : _db < -0.05 ? (Light ? Color.FromArgb(190, 40, 20) : Color.FromArgb(255, 110, 90)) : text;
                TextRenderer.DrawText(g, s, Font, new Rectangle(w, 0, vw, h), tc,
                    TextFormatFlags.Right | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.NoPadding);
            }
        }

        // ================= ini =================
        private void LoadConfig()
        {
            try
            {
                if (!File.Exists(IniPath)) return;
                foreach (string line in File.ReadAllLines(IniPath))
                {
                    string l = line.Replace(" ", "").ToLowerInvariant();
                    if (l == "window=2") Which = 1;
                    else if (l == "light=1") Light = true;
                    else if (l == "jump=0") Jump = false;
                }
            }
            catch (Exception) { }                // zůstanou výchozí hodnoty
        }

        private void SaveConfig()
        {
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(IniPath));
                File.WriteAllLines(IniPath, new[] { "window=" + (Which + 1), "light=" + (Light ? 1 : 0), "jump=" + (Jump ? 1 : 0) });
            }
            catch (Exception) { }
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            try { _timer.Stop(); _timer.Dispose(); } catch (Exception) { }
            StopUdp();
            base.OnFormClosed(e);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing) StopUdp();
            base.Dispose(disposing);
        }
    }
}
