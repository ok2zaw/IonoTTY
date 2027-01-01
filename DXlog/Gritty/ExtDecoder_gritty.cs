// GrittyDecoder.cs – Custom Form pro DXLog.net
// Okno zobrazuje text z dekodéru GRITTY (VE3NEA). GRITTY je TCP server
// (výchozí port 7500), posílá řádky JSON. Po zprávě mtSystemInfo si okno
// vyžádá zprávy mtCorrChar: {"Ch":"A","NewLine":false,"Weak":false,
// "WordKind":"ctCall","DeleteCount":0,...}. DeleteCount = kolik posledních
// znaků GRITTY dodatečně opravil (smazat před připsáním nového znaku).
// Protokol převzat z ukázky GrittyClient.zip na dxatlas.com/gritty.
//
// Build: .NET Framework 4.8, Platform target x86, reference na DXLog.net.exe,
// DXLogDAL.dll (a další podle vzoru github.com/bjornekelund/DXLogCustomForms).
// Instalace: DLL do %appdata%\DXLog.net\CustomForms, v DXlogu menu Custom.

using System;
using System.Drawing;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace DXLog.net
{
    public partial class GrittyDecoder : KForm
    {
        // --- identifikace pro DXlog (unikátní jméno a ID v rámci DLL) ---
        public static string CusWinName { get { return "Ext RTTY decoder (GRITTY)"; } }
        public static int CusFormID { get { return 1102; } }

        // --- nastavení ---
        // GRITTY TCP server; lze změnit v %appdata%\DXLog.net\ExtDecoder_gritty.ini (host=, port=)
        private string GrittyHost = "127.0.0.1";
        private int UdpPort = 7500;
        private Color WeakCol = Color.FromArgb(120, 120, 120);   // nejisté znaky (Weak)
        private volatile bool RawLog = false;                      // zápis surových dat z GRITTY do souboru
        private System.IO.StreamWriter _rawLog;
        private static string RawLogPath => System.IO.Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "DXLog.net", "ExtDecoder_gritty_raw.log");

        // Model obsahu okna (bez Tail): text + příznak "weak" pro každý znak.
        // Opravy z GRITTY (DeleteCount) se provádějí na modelu, okno se pak
        // přepíše od prvního změněného znaku. Nezávisí to na mazání v RichTextBoxu.
        private readonly StringBuilder _model = new StringBuilder();
        private readonly System.Collections.Generic.List<bool> _weak = new System.Collections.Generic.List<bool>();
        private int _rendered = -1;   // délka modelu, která je právě vykreslená v okně

        private struct CorrChar { public string Ch; public bool NewLine, Weak; public int Del; }
        private string WipeKey = "%w";          // Alt+W; v ini lze změnit: wipekey=...
        private Color BackCol = Color.Black;
        private Color ForeCol = Color.LightGreen;
        private string FontName = "Consolas";
        private float FontSize = 10f;
        // zvýraznění značek
        private bool Highlight = true;
        private bool UseScp = true;
        private Color CallBack = Color.FromArgb(0, 70, 140);     // značka (nová / známá v SCP)
        private Color DupeBack = Color.FromArgb(110, 110, 110);  // už je v logu
        private Color UnknownBack = Color.FromArgb(150, 80, 0);  // není v MASTER.SCP (možná chyba)
        private string ScpFile = "";
        private readonly System.Collections.Generic.HashSet<string> _scp =
            new System.Collections.Generic.HashSet<string>(StringComparer.OrdinalIgnoreCase);
        // značky v logu DXlogu i s pásmem; podbarví se jen ty z aktuálního pásma
        private readonly IonoWorkedBands _worked = new IonoWorkedBands();
        private int _curBand = IonoWorkedBands.Unknown;

        private static string IniPath => System.IO.Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "DXLog.net", "ExtDecoder_gritty.ini");
        private const int MaxChars = 20000;     // délka historie v okně

        private ContestData _cdata;
        private FrmMain _main;
        private RichTextBox _rtb;
        private TcpClient _tcp;
        private Thread _rxThread;
        private volatile bool _running;

        // jednoduchý regex na značky (K1ABC, OK2ZAW, 9A5K, OK2ZAW/P …)
        private static readonly Regex CallRx = new Regex(
            @"\b(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?\b",
            RegexOptions.Compiled);

        public GrittyDecoder() { BuildUi(); }

        public GrittyDecoder(ContestData cdata)
        {
            _cdata = cdata;
            BuildUi();
            FormLayoutChangeEvent += InitializeLayout;
        }

        private void BuildUi()
        {
            Text = "Ext RTTY decoder (GRITTY) – connecting…";
            FormID = CusFormID;
            Name = "ExtDecoderGritty";            // DXlog rozlišuje okna podle Name a FormID – musí být unikátní
            ClientSize = new Size(520, 160);
            _rtb = new RichTextBox
            {
                Dock = DockStyle.Fill,
                ReadOnly = true,
                BackColor = Color.Black,
                ForeColor = Color.LightGreen,
                Font = new Font("Consolas", 10f),
                DetectUrls = false,
                HideSelection = false
            };
            _rtb.MouseDown += Rtb_MouseDown;
            _rtb.MouseUp += Rtb_MouseUp;
            _rtb.MouseMove += Rtb_MouseMove;
            Controls.Add(_rtb);
            LoadConfig();
            ApplyLook();
            BuildMenu();
            BuildPauseButton();
            _rtb.AppendText(Tail);
        }

        public override void InitializeLayout()
        {
            // DXLog ukládá velikost písma okna jako celé číslo; se zlomkovou velikostí
            // (např. 15,75 po výběru písma) a v novém logu padal v KForm.InitializeLayout.
            // Proto celé číslo, a pád uvnitř DXLogu nesmí shodit celý DXLog.
            try { base.InitializeLayout(new Font(_rtb.Font.FontFamily, (float)Math.Round(_rtb.Font.Size))); }
            catch (Exception) { }
            ApplyLook();   // DXlog může při změně layoutu přepsat barvy/písmo
            if (_main == null)
            {
                _main = (FrmMain)(ParentForm ?? Owner);
                if (_main != null)
                    _main.NewQSOSaved += new FrmMain.NewQSOSavedEvent(MainForm_NewQSOSaved);
                LoadWorked();
                _curBand = IonoWorkedBands.CurrentBand(_cdata);
                LoadScp();
                StartFocusWatch();
                Rehighlight(0);
            }
            StartUdp();
        }

        // ================= příjem textu =================
        private void StartUdp()
        {
            if (_running) return;
            _running = true;
            _rxThread = new Thread(RxLoop) { IsBackground = true, Name = "GrittyRx" };
            _rxThread.Start();
        }

        private void LoadConfig()
        {
            try
            {
                string ini = IniPath;
                if (!System.IO.File.Exists(ini))   // starší verze používala GrittyDecoder.ini
                    ini = System.IO.Path.Combine(System.IO.Path.GetDirectoryName(IniPath), "GrittyDecoder.ini");
                if (!System.IO.File.Exists(ini)) return;
                foreach (var line in System.IO.File.ReadAllLines(ini))
                {
                    int eq = line.IndexOf('=');
                    if (eq < 0) continue;
                    string key = line.Substring(0, eq).Trim().ToLowerInvariant();
                    string val = line.Substring(eq + 1).Trim();
                    switch (key)
                    {
                        case "port":
                            if (int.TryParse(val, out int port) && port > 1024 && port < 65536) UdpPort = port;
                            break;
                        case "host": if (val.Length > 0) GrittyHost = val; break;
                        case "weakcolor": WeakCol = ParseColor(val, WeakCol); break;
                        case "rawlog": RawLog = val == "1"; break;
                        case "wipekey": if (val.Length > 0) WipeKey = val; break;
                        case "backcolor": BackCol = ParseColor(val, BackCol); break;
                        case "forecolor": ForeCol = ParseColor(val, ForeCol); break;
                        case "fontname": if (val.Length > 0) FontName = val; break;
                        case "highlight": Highlight = val == "1"; break;
                        case "usescp": UseScp = val == "1"; break;
                        case "callback": CallBack = ParseColor(val, CallBack); break;
                        case "dupeback": DupeBack = ParseColor(val, DupeBack); break;
                        case "unknownback": UnknownBack = ParseColor(val, UnknownBack); break;
                        case "scpfile": ScpFile = val; break;
                        case "fontsize":
                            if (float.TryParse(val, System.Globalization.NumberStyles.Float,
                                System.Globalization.CultureInfo.InvariantCulture, out float fs) && fs >= 6 && fs <= 48)
                                FontSize = (float)Math.Round(fs);
                            break;
                    }
                }
            }
            catch { /* ponech výchozí hodnoty */ }
        }

        private void SaveConfig()
        {
            try
            {
                System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(IniPath));
                var inv = System.Globalization.CultureInfo.InvariantCulture;
                System.IO.File.WriteAllLines(IniPath, new[]
                {
                    "host=" + GrittyHost,
                    "port=" + UdpPort,
                    "weakcolor=" + ColorTranslator.ToHtml(WeakCol),
                    "rawlog=" + (RawLog ? "1" : "0"),
                    "wipekey=" + WipeKey,
                    "backcolor=" + ColorTranslator.ToHtml(BackCol),
                    "forecolor=" + ColorTranslator.ToHtml(ForeCol),
                    "fontname=" + FontName,
                    "fontsize=" + FontSize.ToString(inv),
                    "highlight=" + (Highlight ? "1" : "0"),
                    "usescp=" + (UseScp ? "1" : "0"),
                    "callback=" + ColorTranslator.ToHtml(CallBack),
                    "dupeback=" + ColorTranslator.ToHtml(DupeBack),
                    "unknownback=" + ColorTranslator.ToHtml(UnknownBack),
                    "scpfile=" + ScpFile
                });
            }
            catch { /* uložení není kritické */ }
        }

        private static Color ParseColor(string s, Color fallback)
        {
            try { return ColorTranslator.FromHtml(s); } catch { return fallback; }
        }

        // ================= vzhled a kontextové menu =================
        private void ApplyLook()
        {
            _rtb.BackColor = BackCol;
            _rtb.ForeColor = ForeCol;
            BackColor = BackCol;
            try { _rtb.Font = new Font(FontName, FontSize); }
            catch { _rtb.Font = new Font("Consolas", FontSize); }
            // přebarvit i už vypsaný text
            int ss = _rtb.SelectionStart, sl = _rtb.SelectionLength;
            _rtb.SelectAll();
            _rtb.SelectionColor = ForeCol;
            _rtb.SelectionFont = _rtb.Font;
            _rtb.Select(ss, sl);
            if (_rendered >= 0 && _model.Length > 0) Render(0, true);
        }

        private void BuildMenu()
        {
            var m = new ContextMenuStrip();
            var pp = new ToolStripMenuItem("Pause (Space)", null, (o, e) => TogglePause());
            m.Items.Add(pp);
            m.Opening += (o, e) => pp.Text = _paused ? "Play: show held text (Space)" : "Pause (Space)";
            m.Items.Add(new ToolStripSeparator());
            m.Items.Add("Background color…", null, (o, e) => PickColor(true));
            m.Items.Add("Text color…", null, (o, e) => PickColor(false));
            m.Items.Add("Font and size…", null, (o, e) => PickFont());
            m.Items.Add("Larger font (Ctrl+wheel up)", null, (o, e) => ChangeSize(+1));
            m.Items.Add("Smaller font (Ctrl+wheel down)", null, (o, e) => ChangeSize(-1));
            m.Items.Add(new ToolStripSeparator());
            m.Items.Add(new ToolStripSeparator());
            var hl = new ToolStripMenuItem("Highlight callsigns") { Checked = Highlight, CheckOnClick = true };
            hl.CheckedChanged += (o, e) => { Highlight = hl.Checked; Rehighlight(0); SaveConfig(); };
            m.Items.Add(hl);
            var sc = new ToolStripMenuItem("Check against MASTER.SCP") { Checked = UseScp, CheckOnClick = true };
            sc.CheckedChanged += (o, e) => { UseScp = sc.Checked; LoadScp(); Rehighlight(0); SaveConfig(); };
            m.Items.Add(sc);
            m.Items.Add("Select MASTER.SCP file…", null, (o, e) => PickScp());
            var st = new ToolStripMenuItem("SCP:") { Enabled = false };
            m.Items.Add(st);
            m.Opening += (o, e) =>
            {
                st.Text = ScpStatus();
                // návrhy z MASTER.SCP pro značku pod myší: klik = zapsat do logu
                for (int i = m.Items.Count - 1; i >= 0; i--)
                    if ((m.Items[i].Tag as string) == "sug") m.Items.RemoveAt(i);
                var pt = _rtb.PointToClient(Cursor.Position);
                string w = WordAt(_rtb.Text, _rtb.GetCharIndexFromPosition(pt));
                if (w.Length == 0 || !CallRx.IsMatch(w) || _scp.Count == 0 || _scp.Contains(w)) return;
                var sug = Suggest(w, 8);
                int pos = 0;
                foreach (var c in sug)
                {
                    string call = c;
                    var it = new ToolStripMenuItem("→ " + call) { Tag = "sug", Font = new Font(m.Font, FontStyle.Bold) };
                    it.Click += (o2, e2) => PutCallToEntry(call);
                    m.Items.Insert(pos++, it);
                }
                if (pos > 0) m.Items.Insert(pos, new ToolStripSeparator { Tag = "sug" });
            };
            m.Items.Add("Callsign color…", null, (o, e) => PickHl(0));
            m.Items.Add("Callsign color – already in log…", null, (o, e) => PickHl(1));
            m.Items.Add("Callsign color – not in SCP…", null, (o, e) => PickHl(2));
            m.Items.Add("Uncertain characters color…", null, (o, e) => PickHl(3));
            m.Items.Add(new ToolStripSeparator());
            var rl = new ToolStripMenuItem("Log raw GRITTY data to file") { Checked = RawLog, CheckOnClick = true };
            rl.CheckedChanged += (o, e) => { RawLog = rl.Checked; SaveConfig(); };
            m.Items.Add(rl);
            m.Items.Add("Show raw log file", null, (o, e) =>
            {
                try { System.Diagnostics.Process.Start("explorer.exe", "/select,\"" + RawLogPath + "\""); } catch { }
            });
            m.Items.Add(new ToolStripSeparator());
            var cn = new ToolStripMenuItem("Contest:") { Enabled = false };
            m.Items.Add(cn);
            m.Opening += (o, e) => cn.Text = "Contest: " + (IonoContest.Current(_cdata)?.Name ?? "not recognised");
            m.Items.Add("Clear window", null, (o, e) => ClearWindow());
            _rtb.ContextMenuStrip = m;
            _rtb.MouseWheel += (o, e) =>
            {
                if ((ModifierKeys & Keys.Control) != Keys.Control) return;
                ChangeSize(e.Delta > 0 ? +1 : -1);
                if (e is HandledMouseEventArgs h) h.Handled = true;
            };
        }

        private void PickColor(bool background)
        {
            using (var d = new ColorDialog { Color = background ? BackCol : ForeCol, FullOpen = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                if (background) BackCol = d.Color; else ForeCol = d.Color;
            }
            ApplyLook(); SaveConfig();
        }

        private void PickHl(int which)
        {
            Color c = which == 0 ? CallBack : which == 1 ? DupeBack : which == 2 ? UnknownBack : WeakCol;
            using (var d = new ColorDialog { Color = c, FullOpen = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                if (which == 0) CallBack = d.Color; else if (which == 1) DupeBack = d.Color;
                else if (which == 2) UnknownBack = d.Color; else WeakCol = d.Color;
            }
            Rehighlight(0); SaveConfig();
        }

        private void PickScp()
        {
            using (var d = new OpenFileDialog { Filter = "SCP (*.scp)|*.scp|All files (*.*)|*.*", Title = "MASTER.SCP" })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                ScpFile = d.FileName;
            }
            LoadScp(); Rehighlight(0); SaveConfig();
        }

        // ================= kontrola značek =================
        // Značky už uložené v aktuálním logu DXlogu, s pásmem každého QSO.
        private void LoadWorked()
        {
            _worked.Clear();
            try
            {
                if (_cdata?.QSOList == null) return;
                for (int i = 0; i < _cdata.QSOList.Count; i++)
                {
                    var q = _cdata.QSOList[i];
                    _worked.AddQso(q, q.Callsign);
                }
            }
            catch { }
        }

        private void MainForm_NewQSOSaved(DXQSO qso)
        {
            if (InvokeRequired) { BeginInvoke((Action)(() => MainForm_NewQSOSaved(qso))); return; }
            if (qso != null && !string.IsNullOrEmpty(qso.Callsign)) _worked.AddQso(qso, qso.Callsign);
            Rehighlight(0);
        }

        // MASTER.SCP: jedna značka na řádek, řádky s # jsou komentáře.
        // Když cesta není v ini, zkusí se %APPDATA%\DXLog.net a instalační složka DXlogu.
        private string _scpPath;      // skutečně načtený soubor SCP (nebo null)

        // MASTER.SCP: jedna značka na řádek, řádky s # jsou komentáře.
        // Pořadí hledání: cesta z ini, %APPDATA%\DXLog.net\Database (kam DXlog stahuje
        // databáze), %APPDATA%\DXLog.net, instalační složka DXlogu (i \Database),
        // nakonec libovolný *.scp kdekoli pod %APPDATA%\DXLog.net.
        private void LoadScp()
        {
            _scp.Clear();
            _scpPath = null;
            if (!UseScp) return;
            try
            {
                string path = ScpFile;
                if (string.IsNullOrEmpty(path) || !System.IO.File.Exists(path))
                {
                    string app = System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DXLog.net");
                    string exe = AppDomain.CurrentDomain.BaseDirectory;
                    string[] cand =
                    {
                        System.IO.Path.Combine(app, "Database", "MASTER.SCP"),
                        System.IO.Path.Combine(app, "MASTER.SCP"),
                        System.IO.Path.Combine(exe, "Database", "MASTER.SCP"),
                        System.IO.Path.Combine(exe, "MASTER.SCP")
                    };
                    path = null;
                    foreach (var c in cand) if (System.IO.File.Exists(c)) { path = c; break; }
                    if (path == null && System.IO.Directory.Exists(app))
                    {
                        string best = null;
                        foreach (var f in System.IO.Directory.EnumerateFiles(app, "*.scp", System.IO.SearchOption.AllDirectories))
                        {
                            if (System.IO.Path.GetFileName(f).Equals("MASTER.SCP", StringComparison.OrdinalIgnoreCase)) { best = f; break; }
                            if (best == null) best = f;
                        }
                        path = best;
                    }
                }
                if (path == null) return;
                foreach (var line in System.IO.File.ReadLines(path))
                {
                    string t = line.Trim();
                    if (t.Length > 0 && t[0] != '#') _scp.Add(t);
                }
                _scpPath = path;
            }
            catch { }
        }

        private string ScpStatus()
        {
            if (!UseScp) return "SCP check: off";
            if (_scpPath == null) return "SCP: MASTER.SCP not found – use Select MASTER.SCP file…";
            return "SCP: " + _scp.Count.ToString("N0") + " calls – " + _scpPath;
        }

        // ---- našeptávání: tooltip nad značkou ----
        private readonly ToolTip _tip = new ToolTip { InitialDelay = 300, ReshowDelay = 100, AutoPopDelay = 8000 };
        private string _tipWord = "";

        private void Rtb_MouseMove(object sender, MouseEventArgs e)
        {
            int idx = _rtb.GetCharIndexFromPosition(e.Location);
            string w = WordAt(_rtb.Text, idx);
            if (w.Length == 0 || !CallRx.IsMatch(w)) { if (_tipWord != "") { _tip.Hide(_rtb); _tipWord = ""; } return; }
            if (w == _tipWord) return;
            _tipWord = w;
            _tip.SetToolTip(_rtb, CallInfo(w));
        }

        private string CallInfo(string call)
        {
            var sb = new StringBuilder(call);
            if (_worked.Contains(call, _curBand)) sb.Append(" – already in log on this band");
            if (!UseScp || _scp.Count == 0) { sb.Append(_scp.Count == 0 && UseScp ? " (MASTER.SCP not loaded)" : ""); return sb.ToString(); }
            if (_scp.Contains(call)) { sb.Append(" – in MASTER.SCP"); return sb.ToString(); }
            sb.Append(" – NOT in MASTER.SCP");
            var sug = Suggest(call, 8);
            if (sug.Count > 0) sb.Append("\nDid you mean: " + string.Join("  ", sug));
            return sb.ToString();
        }

        // Značky z SCP, které se od call liší o 1 znak (záměna, vložení, vynechání),
        // případně obsahují call jako část (partial check).
        private System.Collections.Generic.List<string> Suggest(string call, int max)
        {
            var res = new System.Collections.Generic.List<string>();
            foreach (var c in _scp)
                if (EditDist1(call, c)) { res.Add(c.ToUpperInvariant()); if (res.Count >= max) return res; }
            if (call.Length >= 3)
                foreach (var c in _scp)
                    if (c.IndexOf(call, StringComparison.OrdinalIgnoreCase) >= 0 && !res.Contains(c.ToUpperInvariant()))
                    { res.Add(c.ToUpperInvariant()); if (res.Count >= max) break; }
            return res;
        }

        private static bool EditDist1(string a, string b)
        {
            int la = a.Length, lb = b.Length;
            if (Math.Abs(la - lb) > 1 || string.Equals(a, b, StringComparison.OrdinalIgnoreCase)) return false;
            int i = 0, j = 0, diff = 0;
            while (i < la && j < lb)
            {
                if (char.ToUpperInvariant(a[i]) == char.ToUpperInvariant(b[j])) { i++; j++; continue; }
                if (++diff > 1) return false;
                if (la > lb) i++; else if (lb > la) j++; else { i++; j++; }
            }
            return diff + (la - i) + (lb - j) <= 1;
        }

        private Color? HlColorFor(string call)
        {
            if (_worked.Contains(call, _curBand)) return DupeBack;
            if (UseScp && _scp.Count > 0 && !_scp.Contains(call)) return UnknownBack;
            return CallBack;
        }

        // Přebarví pozadí značek od pozice start do konce textu.
        private void Rehighlight(int start) { Rehighlight(start, true); }

        // Přebarví pozadí značek od pozice start do konce textu.
        private void Rehighlight(int start, bool ownUpdate)
        {
            if (_rtb.TextLength == 0) return;
            bool follow = ownUpdate && IsAtBottom();
            Point keep = GetScrollPos();
            if (ownUpdate) BeginUpdate();
            try
            {
                int ss = _rtb.SelectionStart, sl = _rtb.SelectionLength;
                if (start < 0) start = 0;
                _rtb.Select(start, _rtb.TextLength - start);
                _rtb.SelectionBackColor = BackCol;
                if (Highlight)
                {
                    string text = _rtb.Text;
                    foreach (Match mt in CallRx.Matches(text, start))
                    {
                        Color? c = HlColorFor(mt.Value);
                        if (c == null) continue;
                        _rtb.Select(mt.Index, mt.Length);
                        _rtb.SelectionBackColor = c.Value;
                    }
                }
                _rtb.Select(ss, sl);
            }
            finally
            {
                if (ownUpdate)
                {
                    if (!follow) SetScrollPos(keep);
                    EndUpdate();
                }
            }
            if (follow) ScrollToBottom();
        }

        private void PickFont()
        {
            using (var d = new FontDialog { Font = _rtb.Font, ShowColor = false, FontMustExist = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                FontName = d.Font.Name; FontSize = Math.Max(6f, (float)Math.Round(d.Font.Size));
            }
            ApplyLook(); SaveConfig();
        }

        private void ChangeSize(int step)
        {
            float n = Math.Max(6f, Math.Min(48f, FontSize + step));
            if (n == FontSize) return;
            FontSize = n; ApplyLook(); SaveConfig();
        }

        private const string ReqCorrChar =
            "{\"Command\":\"cmdRequestMessageTypes\",\"Arguments\":[\"mtCorrChar\"]}\r\n";

        // Připojí se ke GRITTY, čte řádky JSON; při výpadku se každé 3 s zkouší znovu.
        private void RxLoop()
        {
            var json = new System.Web.Script.Serialization.JavaScriptSerializer();
            while (_running)
            {
                try
                {
                    _tcp = new TcpClient();
                    _tcp.Connect(GrittyHost, UdpPort);
                    SetStatus("connected " + GrittyHost + ":" + UdpPort);
                    var ns = _tcp.GetStream();
                    var line = new StringBuilder();
                    var buf = new byte[8192];
                    while (_running)
                    {
                        int n = ns.Read(buf, 0, buf.Length);
                        if (n <= 0) break;
                        var batch = new System.Collections.Generic.List<CorrChar>();
                        for (int i = 0; i < n; i++)
                        {
                            byte b = buf[i];
                            if (b == 0xFF && i + 2 < n) { i += 2; continue; }   // telnet IAC sekvence
                            if (b == (byte)'\n' || b == (byte)'\r')
                            {
                                string l = line.ToString().Trim();
                                line.Clear();
                                if (l.Length > 0) { LogRaw(l); ProcessLine(l, ns, json, batch); }
                            }
                            else line.Append((char)b);
                        }
                        if (batch.Count > 0) BeginInvoke((Action)(() => ApplyBatch(batch)));
                    }
                }
                catch (Exception ex) { LogRaw("# connection: " + ex.Message); }
                try { _tcp?.Close(); } catch { }
                if (!_running) break;
                SetStatus("waiting for GRITTY " + GrittyHost + ":" + UdpPort + "…");
                Thread.Sleep(3000);
            }
        }

        private void SetStatus(string s)
        {
            try { BeginInvoke((Action)(() => Text = "Ext RTTY decoder (GRITTY) – " + s)); } catch { }
        }

        private void LogRaw(string l)
        {
            try
            {
                if (!RawLog)
                {
                    if (_rawLog != null) { _rawLog.Dispose(); _rawLog = null; }
                    return;
                }
                if (_rawLog == null)
                {
                    System.IO.Directory.CreateDirectory(System.IO.Path.GetDirectoryName(RawLogPath));
                    _rawLog = new System.IO.StreamWriter(RawLogPath, true, Encoding.UTF8) { AutoFlush = true };
                }
                _rawLog.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff") + " " + l);
            }
            catch { }
        }

        private void ProcessLine(string l, NetworkStream ns, System.Web.Script.Serialization.JavaScriptSerializer json,
                                 System.Collections.Generic.List<CorrChar> batch)
        {
            if (l.Contains("mtSystemInfo"))
            {
                byte[] req = Encoding.ASCII.GetBytes(ReqCorrChar);
                ns.Write(req, 0, req.Length);
                LogRaw("> " + ReqCorrChar.Trim());
                return;
            }
            if (!l.Contains("mtCorrChar")) return;
            System.Collections.Generic.Dictionary<string, object> d;
            try { d = json.Deserialize<System.Collections.Generic.Dictionary<string, object>>(l); }
            catch (Exception ex) { LogRaw("# JSON error: " + ex.Message); return; }

            var c = new CorrChar { Ch = "" };
            object o;
            if (TryGet(d, "Ch", out o) && o != null)
                c.Ch = o is string str ? str : ((char)Convert.ToInt32(o)).ToString();
            c.NewLine = TryGet(d, "NewLine", out o) && ToBool(o);
            c.Weak = TryGet(d, "Weak", out o) && ToBool(o);
            c.Del = TryGet(d, "DeleteCount", out o) && o != null ? Convert.ToInt32(o) : 0;
            batch.Add(c);
        }

        // klíče bez ohledu na velikost písmen
        private static bool TryGet(System.Collections.Generic.Dictionary<string, object> d, string key, out object val)
        {
            foreach (var kv in d)
                if (string.Equals(kv.Key, key, StringComparison.OrdinalIgnoreCase)) { val = kv.Value; return true; }
            val = null; return false;
        }

        private static bool ToBool(object o)
        {
            if (o is bool b) return b;
            if (o is string s) return s == "1" || s.Equals("true", StringComparison.OrdinalIgnoreCase);
            try { return Convert.ToInt32(o) != 0; } catch { return false; }
        }

        // ---------- model ----------
        private void ModelDeleteEol(ref int minIdx)
        {
            while (_model.Length > 0 && _model[_model.Length - 1] == '\n')
            {
                _model.Length--; _weak.RemoveAt(_weak.Count - 1);
                minIdx = Math.Min(minIdx, _model.Length);
            }
        }

        private void ModelAppend(string t, bool weak)
        {
            foreach (char c0 in t)
            {
                char c = c0 == '\r' ? '\n' : char.ToUpperInvariant(c0);
                _model.Append(c); _weak.Add(weak && c != '\n');
            }
        }

        // Stejná logika jako GrittyClient (VE3NEA): DeleteCount -> smazat znaky
        // (konce řádků se přeskakují), NewLine -> nový řádek, pak připsat znak.
        private void ApplyBatch(System.Collections.Generic.List<CorrChar> batch)
        {
            if (_paused) { Hold(batch); return; }   // pauza: znaky i opravy jen do bufferu
            int minIdx = _model.Length;
            foreach (var c in batch)
            {
                for (int i = 0; i < c.Del; i++)
                {
                    ModelDeleteEol(ref minIdx);
                    if (_model.Length > 0)
                    {
                        _model.Length--; _weak.RemoveAt(_weak.Count - 1);
                        minIdx = Math.Min(minIdx, _model.Length);
                    }
                }
                if (c.Del > 0) ModelDeleteEol(ref minIdx);
                if (c.NewLine) ModelAppend("\n", false);
                if (!string.IsNullOrEmpty(c.Ch)) ModelAppend(c.Ch, c.Weak);
            }

            bool full = false;
            if (_model.Length > MaxChars)
            {
                int cut = _model.Length - MaxChars;
                int nl = _model.ToString().IndexOf('\n', cut);
                if (nl > 0) cut = nl + 1;
                _model.Remove(0, cut); _weak.RemoveRange(0, cut);
                full = true;
            }
            Render(full ? 0 : minIdx, full);
        }

        // Přepíše okno od pozice from do konce podle modelu.
        private void Render(int from, bool full)
        {
            bool follow = IsAtBottom();
            Point keep = GetScrollPos();
            BeginUpdate();
            try
            {
                // pojistka: když délka okna nesedí s modelem, vykreslit celé znovu
                if (full || _rendered < 0 || _rtb.TextLength != _rendered + Tail.Length || from > _rendered)
                {
                    from = 0;
                    _rtb.Clear();
                }
                string part = _model.ToString(from, _model.Length - from) + Tail;
                _rtb.Select(from, _rtb.TextLength - from);
                _rtb.SelectionBackColor = BackCol;
                _rtb.SelectionColor = ForeCol;
                _rtb.SelectedText = part;
                _rendered = _model.Length;

                // nejisté znaky šedě
                int i = from;
                while (i < _weak.Count)
                {
                    if (!_weak[i]) { i++; continue; }
                    int j = i;
                    while (j < _weak.Count && _weak[j]) j++;
                    _rtb.Select(i, j - i);
                    _rtb.SelectionColor = WeakCol;
                    i = j;
                }
                int hs = 0;
                if (from > 0 && _model.Length > 0)
                    hs = _model.ToString().LastIndexOfAny(new[] { '\n', ' ' }, Math.Min(from, _model.Length) - 1);
                Rehighlight(Math.Max(0, hs), false);
                _rtb.Select(_rtb.TextLength, 0);
            }
            finally
            {
                if (!follow) SetScrollPos(keep);
                EndUpdate();
            }
            if (follow) ScrollToBottom();
            PositionPauseButton();   // mohl se objevit posuvník
        }

        // Text v okně vždy končí jedním prázdným řádkem navíc (Tail), aby byl
        // poslední přijatý text vidět nad spodním okrajem okna.
        private const string Tail = "\n";

        private void ClearWindow()
        {
            _held.Clear(); _heldChars = 0;
            UpdatePauseButton();
            _model.Clear(); _weak.Clear();
            _rtb.Clear();
            _rtb.AppendText(Tail);
            _rendered = 0;
        }

        private void AppendText(string s)
        {
            if (string.IsNullOrEmpty(s)) return;
            bool follow = IsAtBottom();          // posouvat jen když uživatel neodscrolloval nahoru
            Point keep = GetScrollPos();
            BeginUpdate();
            try
            {
                if (!_rtb.Text.EndsWith(Tail)) _rtb.AppendText(Tail);
                int insertAt = _rtb.TextLength - Tail.Length;

                // od kterého místa přebarvit (značka může být rozdělená mezi dávky)
                int from = insertAt > 0 ? _rtb.Text.LastIndexOfAny(new[] { '\n', ' ' }, insertAt - 1) : 0;
                from = from < 0 ? 0 : from;

                _rtb.Select(insertAt, 0);
                _rtb.SelectedText = s.ToUpperInvariant();

                if (_rtb.TextLength > MaxChars)
                {
                    // ořezat celé řádky ze začátku
                    int cut = _rtb.TextLength - MaxChars;
                    int nl = _rtb.Text.IndexOf('\n', cut);
                    if (nl > 0 && nl < _rtb.TextLength - Tail.Length) cut = nl + 1;
                    _rtb.Select(0, cut);
                    _rtb.SelectedText = "";
                    from = Math.Max(0, from - cut);
                }
                Rehighlight(from, false);
                _rtb.Select(_rtb.TextLength, 0);
            }
            finally
            {
                if (!follow) SetScrollPos(keep);   // uživatel čte starší text: nechat ho tam
                EndUpdate();
            }
            if (follow) ScrollToBottom();
        }

        // ================= Pause / Play =================
        // Pauza zastaví výpis do okna, aby šlo v klidu číst a vybírat text.
        // Nově přijatý text se mezitím drží v bufferu a po Play se doplní.
        // Ovládání: tlačítko v pravém horním rohu, mezerník nebo klávesa Pause
        // v okně, položka v pravém menu.
        private PauseButton _pauseBtn;
        private bool _paused;
        private readonly ToolTip _pauseTip = new ToolTip { InitialDelay = 300 };

        private void BuildPauseButton()
        {
            _pauseBtn = new PauseButton();
            _pauseBtn.Click += (o, e) => TogglePause();
            Controls.Add(_pauseBtn);
            _pauseBtn.BringToFront();
            _rtb.Resize += (o, e) => PositionPauseButton();
            _rtb.KeyDown += (o, e) =>
            {
                if (e.KeyCode != Keys.Space && e.KeyCode != Keys.Pause) return;
                TogglePause();
                e.Handled = true; e.SuppressKeyPress = true;
            };
            UpdatePauseButton();
        }

        private void PositionPauseButton()
        {
            if (_pauseBtn == null) return;
            // ClientSize RichTextBoxu nezahrnuje posuvník, tlačítko ho tedy nezakryje
            _pauseBtn.Location = new Point(
                _rtb.Left + Math.Max(0, _rtb.ClientSize.Width - _pauseBtn.Width - 3), _rtb.Top + 3);
        }

        private void UpdatePauseButton()
        {
            if (_pauseBtn == null) return;
            _pauseBtn.Paused = _paused;
            _pauseBtn.Held = HeldCount();
            _pauseBtn.Width = _pauseBtn.PreferredW();
            _pauseTip.SetToolTip(_pauseBtn, _paused
                ? "Play: show the text received while paused (Space)"
                : "Pause: stop the text so you can read and select it (Space)");
            PositionPauseButton();
            _pauseBtn.Invalidate();
        }

        // Owner-drawn tlačítko: v běhu dvě svislé čárky, v pauze oranžové
        // se šipkou Play a počtem čekajících znaků.
        private sealed class PauseButton : Control
        {
            public bool Paused;
            public int Held;
            private bool _hover;

            public PauseButton()
            {
                SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                         ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
                SetStyle(ControlStyles.Selectable, false);
                TabStop = false;
                Cursor = Cursors.Hand;
                Font = new Font("Segoe UI", 8.25f, FontStyle.Bold);
                Size = new Size(24, 20);
            }

            protected override void OnMouseEnter(EventArgs e) { _hover = true; Invalidate(); base.OnMouseEnter(e); }
            protected override void OnMouseLeave(EventArgs e) { _hover = false; Invalidate(); base.OnMouseLeave(e); }

            private string Label => Paused && Held > 0 ? "+" + Held : "";

            public int PreferredW()
            {
                int w = 24;
                if (Label.Length > 0) w += TextRenderer.MeasureText(Label, Font).Width;
                return w;
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                var g = e.Graphics;
                g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                Color back = Paused ? Color.FromArgb(_hover ? 235 : 210, _hover ? 140 : 115, 0)
                                    : Color.FromArgb(_hover ? 90 : 60, _hover ? 90 : 60, _hover ? 90 : 60);
                g.Clear(Parent?.BackColor ?? Color.Black);
                var r = new Rectangle(0, 0, Width - 1, Height - 1);
                using (var path = Rounded(r, 4))
                using (var b = new SolidBrush(back))
                using (var p = new Pen(Color.FromArgb(150, 150, 150)))
                {
                    g.FillPath(b, path);
                    if (!Paused) g.DrawPath(p, path);
                }
                int cy = Height / 2;
                if (Paused)
                {
                    // šipka Play
                    var tri = new[] { new Point(8, cy - 5), new Point(8, cy + 5), new Point(17, cy) };
                    g.FillPolygon(Brushes.White, tri);
                    if (Label.Length > 0)
                        TextRenderer.DrawText(g, Label, Font, new Point(20, (Height - Font.Height) / 2), Color.White);
                }
                else
                {
                    // dvě svislé čárky = Pause
                    g.FillRectangle(Brushes.White, 8, cy - 5, 3, 10);
                    g.FillRectangle(Brushes.White, 14, cy - 5, 3, 10);
                }
            }

            private static System.Drawing.Drawing2D.GraphicsPath Rounded(Rectangle r, int rad)
            {
                var p = new System.Drawing.Drawing2D.GraphicsPath();
                int d = rad * 2;
                p.AddArc(r.X, r.Y, d, d, 180, 90);
                p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
                p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
                p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
                p.CloseFigure();
                return p;
            }
        }

        // Během pauzy se zprávy z GRITTY (znaky i opravy DeleteCount) jen řadí
        // do fronty; po Play se zpracují najednou ve stejném pořadí.
        private readonly System.Collections.Generic.List<CorrChar> _held = new System.Collections.Generic.List<CorrChar>();
        private int _heldChars;
        private const int MaxHeld = 200000;
        private int HeldCount() { return _heldChars; }

        private void Hold(System.Collections.Generic.List<CorrChar> batch)
        {
            _held.AddRange(batch);
            foreach (var c in batch) if (!string.IsNullOrEmpty(c.Ch)) _heldChars++;
            if (_held.Count > MaxHeld)
            {
                int cut = _held.Count - MaxHeld;
                for (int i = 0; i < cut; i++) if (!string.IsNullOrEmpty(_held[i].Ch)) _heldChars--;
                _held.RemoveRange(0, cut);
            }
            UpdatePauseButton();
        }

        private void TogglePause()
        {
            _paused = !_paused;
            if (_paused) { UpdatePauseButton(); return; }
            var b = new System.Collections.Generic.List<CorrChar>(_held);
            _held.Clear(); _heldChars = 0;
            UpdatePauseButton();
            if (b.Count > 0) ApplyBatch(b);
            ScrollToBottom();
        }

        // ---- posouvání bez blikání (Win32) ----
        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);
        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool GetScrollInfo(IntPtr hwnd, int bar, ref SCROLLINFO si);
        [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)]
        private struct SCROLLINFO { public int cbSize, fMask, nMin, nMax, nPage, nPos, nTrackPos; }
        private const int WM_SETREDRAW = 0x000B, WM_VSCROLL = 0x0115, SB_BOTTOM = 7, SB_VERT = 1, SIF_ALL = 0x17;

        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, ref Point lParam);
        private const int EM_GETSCROLLPOS = 0x04DD, EM_SETSCROLLPOS = 0x04DE;
        private Point GetScrollPos() { var p = Point.Empty; SendMessage(_rtb.Handle, EM_GETSCROLLPOS, IntPtr.Zero, ref p); return p; }
        private void SetScrollPos(Point p) { SendMessage(_rtb.Handle, EM_SETSCROLLPOS, IntPtr.Zero, ref p); }

        // Během úprav dočasně vypnout ReadOnly: read-only RichEdit nemusí
        // programové mazání (SelectedText = "") provést.
        private void BeginUpdate()
        {
            SendMessage(_rtb.Handle, WM_SETREDRAW, IntPtr.Zero, IntPtr.Zero);
            _rtb.ReadOnly = false;
        }
        private void EndUpdate()
        {
            _rtb.ReadOnly = true;
            SendMessage(_rtb.Handle, WM_SETREDRAW, (IntPtr)1, IntPtr.Zero);
            _rtb.Invalidate();
        }

        private bool IsAtBottom()
        {
            var si = new SCROLLINFO { cbSize = System.Runtime.InteropServices.Marshal.SizeOf(typeof(SCROLLINFO)), fMask = SIF_ALL };
            if (!GetScrollInfo(_rtb.Handle, SB_VERT, ref si)) return true;   // bez posuvníku = vše vidět
            int lineH = Math.Max(1, _rtb.Font.Height);
            return si.nPos + si.nPage >= si.nMax - 2 * lineH;
        }

        private void ScrollToBottom()
        {
            SendMessage(_rtb.Handle, WM_VSCROLL, (IntPtr)SB_BOTTOM, IntPtr.Zero);
        }

        // ================= klik na značku =================
        // Klik:
        //   značka            -> Alt+W (vymaže řádek) a zapíše značku do pole Callsign
        //                        (je-li otevřené okno QTC, zapíše ji do aktuálního pole QTC)
        //   číslo (např. 015) -> přepíše obsah pole, ve kterém je v DXlogu kurzor
        //   Shift+klik na řádek QTC (1300 DL1ABC 015, 1300-DL1ABC-015, 1300/DL1ABC/015)
        //                     -> vyplní Time, Call a Serial v okně QTC (Tab mezi poli)
        //   Shift+klik jinde  -> vynucený převod písmen na číslice (TOO -> 599)
        //   Ctrl+klik na cokoli -> přepíše obsah aktuálního pole celým slovem
        // Slovo se dělí i na znacích - = ' " ? ! atd., takže 599-015 nebo
        // 1300-DL1ABC-015 jde klikat po částech. Lomítko zůstává u značek (OK2ZAW/P),
        // jinde dělí (QTC 3/10 -> 3 nebo 10).
        private static readonly Regex NumRx = new Regex(@"^[0-9]{1,6}$", RegexOptions.Compiled);
        private static readonly Regex FullCallRx = new Regex(
            @"^(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?$",
            RegexOptions.Compiled);
        // číslo přijaté s chybou LTRS/FIGS (např. 1T4): jen číslice a QWERTYUIOP, aspoň jedna číslice
        private static readonly Regex ShiftNumRx = new Regex(@"^(?=.*[0-9])[0-9QWERTYUIOP]{1,6}$", RegexOptions.Compiled);
        // řádek QTC: čas, značka, číslo; oddělovače mezera - / . : =
        private static readonly Regex QtcLineRx = new Regex(
            @"^\s*([0-9QWERTYUIOP]{3,4})[\s\-/.:=]+((?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?)[\s\-/.:=]+([0-9QWERTYUIOP]{1,4})\s*$",
            RegexOptions.Compiled);
        private const string TrimChars = ",.:;'\"?!=-_*()";

        private void Rtb_MouseDown(object sender, MouseEventArgs e)
        {
            _downLeft = e.Button == MouseButtons.Left;   // pravé tlačítko = menu
            if (!_downLeft) return;
            _downPt = e.Location;
            _downMod = ModifierKeys;
        }

        // Přenos až po puštění tlačítka. Dřív se posílalo už při stisku: RichTextBox
        // tou dobou ještě bral fokus a držel myš, DXlog pak občas nedostal Alt+W
        // (nevymazal řádek) a nová značka se připsala za předchozí v poli Callsign.
        // Tažení myší (výběr textu) nic nepřenáší.
        private Point _downPt;
        private Keys _downMod;
        private bool _downLeft;

        private void Rtb_MouseUp(object sender, MouseEventArgs e)
        {
            if (e.Button != MouseButtons.Left || !_downLeft) return;
            _downLeft = false;
            Size d = SystemInformation.DragSize;
            if (Math.Abs(e.X - _downPt.X) > d.Width || Math.Abs(e.Y - _downPt.Y) > d.Height) return;
            int idx = _rtb.GetCharIndexFromPosition(_downPt);
            Keys mod = _downMod;
            BeginInvoke((Action)(() => LeftClick(idx, mod)));
        }

        private void LeftClick(int idx, Keys mod)
        {
            string text = _rtb.Text;

            if ((mod & Keys.Control) == Keys.Control)
            {
                string tok = TokenAt(text, idx);
                if (tok.Length > 0) PutToCurrentField(tok);
                return;
            }
            if ((mod & Keys.Shift) == Keys.Shift)
            {
                Match q = QtcLineRx.Match(LineAt(text, idx));
                if (q.Success)
                    PutQtcLine(ToFigures(q.Groups[1].Value), q.Groups[2].Value, ToFigures(q.Groups[3].Value));
                else
                {
                    string w = WordAt(text, idx);
                    if (w.Length > 0) PutData(ToFigures(w));
                }
                return;
            }

            string word = WordAt(text, idx);
            if (word.Length == 0) return;
            if (NumRx.IsMatch(word))
                PutData(word);
            else if (FullCallRx.IsMatch(word))
                PutCallToEntry(word);
            else if (ShiftNumRx.IsMatch(word))
                PutData(ToFigures(word));
            else if (QtcTarget() == null)
                PutData(word);                 // stát, provincie, jméno...: jen má-li je závod
        }

        // celé slovo mezi mezerami (pro Ctrl+klik)
        private static string TokenAt(string text, int i)
        {
            if (i < 0 || i >= text.Length || char.IsWhiteSpace(text[i])) return "";
            int a = i, b = i;
            while (a > 0 && !char.IsWhiteSpace(text[a - 1])) a--;
            while (b < text.Length && !char.IsWhiteSpace(text[b])) b++;
            return text.Substring(a, b - a).Trim(TrimChars.ToCharArray());
        }

        private static bool IsSep(char c) { return !char.IsLetterOrDigit(c) && c != '/'; }

        // část slova pod kurzorem: dělí i na - = ' ? ! … ; lomítko jen když nejde o značku
        private static string WordAt(string text, int i)
        {
            if (i < 0 || i >= text.Length || char.IsWhiteSpace(text[i])) return "";
            string tok = TokenAt(text, i);
            if (FullCallRx.IsMatch(tok)) return tok;
            if (IsSep(text[i])) return "";
            int a = i, b = i;
            while (a > 0 && !char.IsWhiteSpace(text[a - 1]) && !IsSep(text[a - 1])) a--;
            while (b < text.Length && !char.IsWhiteSpace(text[b]) && !IsSep(text[b])) b++;
            string piece = text.Substring(a, b - a);
            if (piece.IndexOf('/') < 0 || FullCallRx.IsMatch(piece)) return piece;
            if (text[i] == '/') return "";
            int p = i, q = i;
            while (p > a && text[p - 1] != '/') p--;
            while (q < b && text[q] != '/') q++;
            return text.Substring(p, q - p);
        }

        private static string LineAt(string text, int i)
        {
            if (i < 0 || i >= text.Length) return "";
            int a = text.LastIndexOf('\n', Math.Max(0, i - 1));
            int b = text.IndexOf('\n', i);
            a = a < 0 ? 0 : a + 1;
            if (b < 0) b = text.Length;
            return b > a ? text.Substring(a, b - a) : "";
        }

        // RTTY: chyba přeřazení písmena/číslice (QWERTYUIOP = 1234567890)
        private static string ToFigures(string s)
        {
            const string L = "QWERTYUIOP", F = "1234567890";
            var sb = new StringBuilder(s.Length);
            foreach (char c in s)
            {
                int k = L.IndexOf(char.ToUpperInvariant(c));
                sb.Append(k >= 0 ? F[k] : c);
            }
            return sb.ToString();
        }

        // ================= cílové okno: hlavní okno nebo okno QTC =================
        // Klik do našeho okna vezme DXlogu fokus. Pamatujeme si proto poslední aktivní
        // okno QTC (WAE) a vracíme fokus tam; jinak do hlavního okna.
        private System.Windows.Forms.Timer _focusTimer;
        private Form _qtcForm;

        private void StartFocusWatch()
        {
            if (_focusTimer != null) return;
            _focusTimer = new System.Windows.Forms.Timer { Interval = 250 };
            _focusTimer.Tick += (s, e) =>
            {
                // přepnutí pásma v DXlogu -> přebarvit značky
                int band = IonoWorkedBands.CurrentBand(_cdata);
                if (band != _curBand) { _curBand = band; Rehighlight(0); }
                Form f = Form.ActiveForm;
                if (f == null || f == this) return;
                if (f == _main) _qtcForm = null;
                else if (IsQtcForm(f)) _qtcForm = f;
            };
            _focusTimer.Start();
        }

        private static bool IsQtcForm(Form f)
        {
            string s = ((f.Text ?? "") + "|" + (f.Name ?? "") + "|" + f.GetType().Name).ToUpperInvariant();
            return s.Contains("QTC");
        }

        private Form QtcTarget()
        {
            Form q = _qtcForm;
            if (q == null || q.IsDisposed || !q.Visible) { _qtcForm = null; return null; }
            return q;
        }

        private void ActivateTarget()
        {
            Form q = QtcTarget();
            if (q != null) q.Activate(); else _main.Activate();
        }

        // ================= zápis do vstupního řádku DXlogu =================
        // POZOR: DXlog nemá zdokumentované API pro zápis značky.
        // Ověřené je jen čtení: _main.CurrentNewEntryLine.ActualQSO.Callsign
        // a _main.panelQSO.GetLogEntryLine(radio + 9).
        // Přesnou metodu je potřeba najít v DXLog.net.exe (ILSpy / Object Browser
        // ve Visual Studiu) – hledej, co volá vestavěné RTTY okno při kliknutí
        // na značku (grab call). Do té doby funguje varianta B.
        private void PutCallToEntry(string call)
        {
            if (_main == null || string.IsNullOrEmpty(call)) return;
            if (QtcTarget() != null) { PutToCurrentField(call); return; }   // okno QTC: jen aktuální pole
            _main.Activate();
            SendKeys.SendWait(WipeKey);        // Alt+W: vymaže vstupní řádek, kurzor skočí do Callsign
            // Kdyby Alt+W nezabral, stará značka v poli zůstane: označíme celé pole přímo
            // (SelectAll), takže ji nová značka přepíše. Shift+End se na to nedá použít,
            // DXlog modifikátory od SendKeys občas nezachytí (1.5.1: nová značka skončila
            // před starou). Po vymazání nevadí.
            SelectCurrentField("{END}{BS 24}");
            SendKeys.SendWait(Escape(call));
            _entry.CallWritten(call);
        }

        [System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint = "GetFocus")]
        private static extern IntPtr GetFocusHwnd();

        // Označí celý obsah pole s kurzorem přímo (TextBox.SelectAll), bez kláves
        // s modifikátorem. Není-li fokus v textovém poli, pošle náhradní klávesy.
        private static void SelectCurrentField(string fallbackKeys)
        {
            var tb = Control.FromHandle(GetFocusHwnd()) as TextBoxBase;
            if (tb != null) tb.SelectAll();
            else SendKeys.SendWait(fallbackKeys);
        }

        private readonly IonoEntryField _entry = new IonoEntryField();

        // Předaný údaj (číslo, zóna, stát...) do pole, kam podle závodu patří.
        // V okně QTC vždy aktuální pole.
        private void PutData(string data)
        {
            if (_main == null || string.IsNullOrEmpty(data)) return;
            if (QtcTarget() == null)
            {
                _main.Activate();
                var res = _entry.GoTo(data, _cdata, _main, null);
                if (res == IonoEntryField.Result.Failed || (res == IonoEntryField.Result.Ignored && IonoContest.AllDigits(data)))
                    System.Media.SystemSounds.Beep.Play();
                if (res != IonoEntryField.Result.Ready) return;
                // bez další aktivace okna: kurzor už stojí v poli
                SelectCurrentField("{HOME}+{END}");
                SendKeys.SendWait(Escape(data));
                return;
            }
            PutToCurrentField(data);
        }

        // Přepíše obsah pole, ve kterém v DXlogu právě stojí kurzor.
        private void PutToCurrentField(string text)
        {
            if (_main == null || string.IsNullOrEmpty(text)) return;
            ActivateTarget();
            SelectCurrentField("{HOME}+{END}"); // označí obsah pole
            SendKeys.SendWait(Escape(text));   // napsaný text ho nahradí
        }

        // Řádek QTC: Time, Tab, Call, Tab, Serial, Tab (DXlog skočí na další řádek QTC).
        // Kurzor musí v okně QTC stát v poli Time.
        private void PutQtcLine(string time, string call, string serial)
        {
            if (_main == null) return;
            ActivateTarget();
            SendKeys.SendWait("{HOME}+{END}" + Escape(time) + "{TAB}");
            SendKeys.SendWait("{HOME}+{END}" + Escape(call) + "{TAB}");
            SendKeys.SendWait("{HOME}+{END}" + Escape(serial) + "{TAB}");
        }

        // SendKeys má speciální znaky + ^ % ~ ( ) { } [ ]
        private static string Escape(string s)
        {
            var sb = new StringBuilder();
            foreach (char c in s)
                if ("+^%~(){}[]".IndexOf(c) >= 0) sb.Append('{').Append(c).Append('}');
                else sb.Append(c);
            return sb.ToString();
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            try { _focusTimer?.Stop(); _focusTimer?.Dispose(); } catch { }
            _running = false;
            try { _tcp?.Close(); } catch { }
            base.OnFormClosed(e);
        }
    }
}
