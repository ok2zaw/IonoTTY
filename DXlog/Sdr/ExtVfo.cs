// ExtVfo.cs – okno "IonoTTY other VFO" pro DXLog.net: text z druhého VFO SDR
// (toho, které IonoTTY zrovna nedekóduje hlavními dekodéry; UDP port 52068).
// Vychází z IonoTTY/ExtDecoder.cs. Navíc ví, ze kterého VFO text je (VFO|…, řádek
// [VFO B] v textu): klik na značku nejdřív přepne DXLog na rádio toho VFO.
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
    public partial class ExtVfo : KForm
    {
        // --- identifikace pro DXlog (unikátní jméno a ID v rámci DLL) ---
        public static string CusWinName { get { return "IonoTTY other VFO"; } }
        public static int CusFormID { get { return 1107; } }

        // --- nastavení ---
        // Port: výchozí 52068 (mimo 12060 = N1MM/DXlog UDP broadcast).
        // Lze změnit souborem %appdata%\DXLog.net\ExtVfo.ini s řádkem  port=NNNNN
        private int UdpPort = 52068;
        // lan=1: příjem i ze sítě (IonoTTY na Macu / jiném PC), jinak jen z tohoto PC
        private bool Lan = false;
        private string WipeKey = "%w";          // Alt+W; v ini lze změnit: wipekey=...
        private Color BackCol = Color.Black;
        private Color ForeCol = Color.LightGreen;
        private Color TxCustom = Color.Empty;   // vlastní vysílaný text (ini txcolor=); prázdné = automaticky podle pozadí
        private string FontName = "Consolas";
        private float FontSize = 10f;
        // zvýraznění značek
        private bool Highlight = true;
        private bool QtcRight = false;
        private static bool QtcLogOn = false; // ini qtclog=1: log přenosu QTC (ladění)      // WAE: pravé tlačítko jen pro QTC, menu jen tlačítkem ≡ (ini qtcright=1)
#if CLICKLOG
        private const bool ClickLog = true;     // testovací sestavení: log vždy
#else
        private const bool ClickLog = false;
#endif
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
            "DXLog.net", "ExtVfo.ini");
        private const int MaxChars = 20000;     // délka historie v okně

        private ContestData _cdata;
        private FrmMain _main;
        private RichTextBox _rtb;
        private UdpClient _udp;
        private Thread _rxThread;
        private volatile bool _running;

        // jednoduchý regex na značky (K1ABC, OK2ZAW, 9A5K, OK2ZAW/P …)
        private static readonly Regex CallRx = new Regex(
            @"\b(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?\b",
            RegexOptions.Compiled);

        public ExtVfo() { BuildUi(); }

        public ExtVfo(ContestData cdata)
        {
            _cdata = cdata;
            BuildUi();
            FormLayoutChangeEvent += InitializeLayout;
        }

        private void BuildUi()
        {
            Text = CusWinName;
            FormID = CusFormID;
            Name = "ExtVfoIonoTTY";            // DXlog rozlišuje okna podle Name a FormID – musí být unikátní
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
                _curBand = IonoWorkedBands.CurrentBand(_cdata, _radio);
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
            try { _udp = new UdpClient(new IPEndPoint(Lan ? IPAddress.Any : IPAddress.Loopback, UdpPort)); }
            catch (SocketException)
            {
                if (!Text.Contains("busy")) Text += " – port " + UdpPort + " is busy";   // port už používá jiný program/okno
                return;
            }
            _running = true;
            _rxThread = new Thread(RxLoop) { IsBackground = true, Name = "ExtVfoRx" };
            _rxThread.Start();
        }

        // příjem znovu (po přepnutí "z this PC" / "ze sítě")
        private void RestartUdp()
        {
            _running = false;
            try { _udp?.Close(); } catch { }
            try { _rxThread?.Join(500); } catch { }
            _udp = null;
            StartUdp();
        }

        private void LoadConfig()
        {
            try
            {
                if (!System.IO.File.Exists(IniPath)) return;
                foreach (var line in System.IO.File.ReadAllLines(IniPath))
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
                        case "lan": Lan = val == "1"; break;
                        case "wipekey": if (val.Length > 0) WipeKey = val; break;
                        case "backcolor": BackCol = ParseColor(val, BackCol); break;
                        case "forecolor": ForeCol = ParseColor(val, ForeCol); break;
                        case "txcolor": TxCustom = val.Length == 0 ? Color.Empty : ParseColor(val, TxCustom); break;
                        case "fontname": if (val.Length > 0) FontName = val; break;
                        case "highlight": Highlight = val == "1"; break;
                        case "qtcright": QtcRight = val == "1"; break;
                        case "qtclog": QtcLogOn = val == "1"; break;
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
                    "port=" + UdpPort,
                    "lan=" + (Lan ? "1" : "0"),
                    "wipekey=" + WipeKey,
                    "backcolor=" + ColorTranslator.ToHtml(BackCol),
                    "forecolor=" + ColorTranslator.ToHtml(ForeCol),
                    "txcolor=" + (TxCustom.IsEmpty ? "" : ColorTranslator.ToHtml(TxCustom)),
                    "fontname=" + FontName,
                    "fontsize=" + FontSize.ToString(inv),
                    "highlight=" + (Highlight ? "1" : "0"),
                    "qtcright=" + (QtcRight ? "1" : "0"),
                    "qtclog=" + (QtcLogOn ? "1" : "0"),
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
            RecolorTx();
            _rtb.Select(ss, sl);
        }

        private void BuildMenu()
        {
            var m = new ContextMenuStrip();
            m.Opening += Menu_Opening;   // pravý klik na QTC = přenos do okna QTC místo menu
            var pp = new ToolStripMenuItem("Pause (Space)", null, (o, e) => TogglePause());
            m.Items.Add(pp);
            m.Opening += (o, e) => pp.Text = _paused ? "Play: show held text (Space)" : "Pause (Space)";
            m.Items.Add(new ToolStripSeparator());
            m.Items.Add("Background color…", null, (o, e) => PickColor(true));
            m.Items.Add("Text color…", null, (o, e) => PickColor(false));
            m.Items.Add("My TX text color…", null, (o, e) => PickTxColor());
            var ta = new ToolStripMenuItem("My TX text color – automatic", null, (o, e) => { TxCustom = Color.Empty; ApplyLook(); SaveConfig(); });
            m.Items.Add(ta);
            m.Opening += (o, e) => ta.Checked = TxCustom.IsEmpty;
            m.Items.Add("Font and size…", null, (o, e) => PickFont());
            m.Items.Add("Larger font (Ctrl+wheel up)", null, (o, e) => ChangeSize(+1));
            m.Items.Add("Smaller font (Ctrl+wheel down)", null, (o, e) => ChangeSize(-1));
            m.Items.Add(new ToolStripSeparator());
            var ln = new ToolStripMenuItem("Receive from the network (IonoTTY on a Mac / another PC)") { Checked = Lan, CheckOnClick = true };
            ln.CheckedChanged += (o, e) => { Lan = ln.Checked; SaveConfig(); RestartUdp(); };
            m.Items.Add(ln);
            var qr = new ToolStripMenuItem("QTC – mouse right button (menu only with the ≡ button)") { Checked = QtcRight, CheckOnClick = true };
            qr.CheckedChanged += (o, e) => { QtcRight = qr.Checked; SaveConfig(); };
            m.Items.Add(qr);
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
                if (!_rtb.ClientRectangle.Contains(pt)) return;   // menu z tlačítka ≡: bez návrhů
                if (IsTxAt(_rtb.GetCharIndexFromPosition(pt))) return;   // vlastní vysílání: bez návrhů
                string w = WordAt(_rtb.Text, _rtb.GetCharIndexFromPosition(pt));
                if (w.Length == 0 || !CallRx.IsMatch(w) || _scp.Count == 0 || _scp.Contains(w)) return;
                var sug = Suggest(w, 8);
                // značka z QTC jde jen do okna QTC, nikdy do pole Call vstupního řádku
                bool inQ = InQtc(_rtb.Text, _rtb.GetCharIndexFromPosition(pt));
                int pos = 0;
                foreach (var c in sug)
                {
                    string call = c;
                    var it = new ToolStripMenuItem("→ " + call) { Tag = "sug", Font = new Font(m.Font, FontStyle.Bold) };
                    it.Click += (o2, e2) =>
                    {
                        if (inQ && QtcTarget() == null) System.Media.SystemSounds.Beep.Play();
                        else PutCallToEntry(call);
                    };
                    m.Items.Insert(pos++, it);
                }
                if (pos > 0) m.Items.Insert(pos, new ToolStripSeparator { Tag = "sug" });
            };
            m.Items.Add("Callsign color…", null, (o, e) => PickHl(0));
            m.Items.Add("Callsign color – already in log…", null, (o, e) => PickHl(1));
            m.Items.Add("Callsign color – not in SCP…", null, (o, e) => PickHl(2));
            m.Items.Add(new ToolStripSeparator());
            var cn = new ToolStripMenuItem("Contest:") { Enabled = false };
            m.Items.Add(cn);
            m.Opening += (o, e) => cn.Text = "Contest: " + (IonoContest.Current(_cdata)?.Name ?? "not recognised");
            m.Items.Add("Clear window", null, (o, e) => ClearWindow());
            _rtb.ContextMenuStrip = m;
            _menu = m;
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

        private void PickTxColor()
        {
            using (var d = new ColorDialog { Color = TxCol, FullOpen = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                TxCustom = d.Color;
            }
            ApplyLook(); SaveConfig();
        }

        private void PickHl(int which)
        {
            Color c = which == 0 ? CallBack : which == 1 ? DupeBack : UnknownBack;
            using (var d = new ColorDialog { Color = c, FullOpen = true })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                if (which == 0) CallBack = d.Color; else if (which == 1) DupeBack = d.Color; else UnknownBack = d.Color;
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
            string w = IsTxAt(idx) ? "" : WordAt(_rtb.Text, idx);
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
                        if (IsTxAt(mt.Index)) continue;   // vlastní vysílání se nebarví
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

        private void RxLoop()
        {
            var remote = new IPEndPoint(IPAddress.Any, 0);
            while (_running)
            {
                try
                {
                    byte[] data = _udp.Receive(ref remote);
                    string all = Encoding.UTF8.GetString(data);
                    // jeden datagram může nést víc zpráv oddělených \n
                    foreach (var msg in all.Split('\n'))
                    {
                        string m = msg.TrimEnd('\r');
                        if (m.Length == 0) continue;
                        BeginInvoke((Action)(() => HandleMessage(m)));
                    }
                }
                catch (SocketException) { if (!_running) break; }
                catch (ObjectDisposedException) { break; }
            }
        }

        // Protokol (řádkový, UTF-8):
        // Jedna zpráva = jeden řádek zakončený \n.
        //   TXT|<text>        dekódovaný text k připsání do okna (\n v textu se kóduje jako \\n)
        //   CALL|<značka>     program sám poslal značku -> rovnou do logu
        //   TX|<text>         text, který IonoTTY vysílá (jiná barva, neklikací)
        //   CLR|              smazat okno
        //   VFO|B 14092.50 LSB  ze kterého VFO další text je
        private void HandleMessage(string msg)
        {
            int p = msg.IndexOf('|');
            string cmd = p < 0 ? "TXT" : msg.Substring(0, p);
            string arg = p < 0 ? msg : msg.Substring(p + 1);

            switch (cmd)
            {
                case "TXT": AppendText(arg.Replace("\\n", "\n")); break;
                case "TX": AppendText(arg.Replace("\\n", "\n"), true); break;   // vlastní vysílaný text
                case "VFO": SetVfo(arg); break;
                case "CALL": PutCallFromDecoder(arg.Trim().ToUpperInvariant()); break;
                case "CLR": ClearWindow(); break;
            }
        }

        // ================= VFO a jeho rádio =================
        private int _radio;                     // 1 = VFO A / rádio 1, 2 = VFO B / rádio 2, 0 = ještě nevíme

        private void SetVfo(string s)
        {
            int n = s.StartsWith("A") ? 1 : s.StartsWith("B") ? 2 : 0;
            if (n == 0) return;
            string t = CusWinName + " – VFO " + s;
            if (Text != t) Text = t;
            if (_badge != null) _badge.Set(n);
            PositionPauseButton();
            if (n == _radio) return;
            bool first = _radio == 0;
            _radio = n;
            if (first && _rtb.TextLength > Tail.Length)     // okno otevřené uprostřed textu: i ten je z tohoto VFO
            {
                _rtb.Select(0, 0);
                _rtb.SelectedText = "[VFO " + s[0] + "]\n";
                Rehighlight(0);
                _rtb.Select(_rtb.TextLength, 0);
                return;
            }
            AppendText((_rtb.TextLength > Tail.Length ? "\n" : "") + "[VFO " + s[0] + "]\n");
        }

        // čí je text na místě i: poslední řádek [VFO x] nad ním
        private int RadioAt(string text, int i)
        {
            int p = i < 0 || text.Length == 0 ? -1 : text.LastIndexOf("[VFO ", Math.Min(i, text.Length - 1), StringComparison.Ordinal);
            return p < 0 || p + 5 >= text.Length ? _radio : text[p + 5] == 'B' ? 2 : 1;
        }

        // Přepne DXLog na rádio radio (SO2V: VFO), když na něm není. false = nepovedlo
        // se: pak se nic nepíše, značka by skončila u druhého rádia.
        private bool ToRadio(int radio)
        {
            int now = IonoWorkedBands.Focused(_cdata);
            if (radio == 0 || now == 0 || now == radio) return true;
            try
            {
                System.Reflection.MethodInfo cmd = null;
                foreach (var m in _main.GetType().GetMethods(System.Reflection.BindingFlags.Instance
                         | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic))
                {
                    var a = m.GetParameters();
                    if (m.Name == "handleKeyCommand" && a.Length == 3 && a[0].ParameterType == typeof(string)
                        && a[2].ParameterType == typeof(string)) { cmd = m; break; }
                }
                _main.Activate();
                if (cmd != null) cmd.Invoke(_main, new object[] { "CHANGE_ACTIVE_RADIO", null, string.Empty });
                else SendKeys.SendWait("{MULTIPLY}");      // totéž klávesou: * na numerické klávesnici
                for (int i = 0; i < 40 && IonoWorkedBands.Focused(_cdata) != radio; i++)
                {
                    Application.DoEvents();
                    Thread.Sleep(10);
                }
            }
            catch (Exception) { }
            if (IonoWorkedBands.Focused(_cdata) == radio) return true;
            System.Media.SystemSounds.Beep.Play();
            return false;
        }

        // Text v okně vždy končí jedním prázdným řádkem navíc (Tail), aby byl
        // poslední přijatý text vidět nad spodním okrajem okna.
        private const string Tail = "\n";

        private void ClearWindow()
        {
            _held.Clear(); _heldN = 0;
            _tx.Clear();
            UpdatePauseButton();
            _rtb.Clear();
            _rtb.AppendText(Tail);
        }

        private void AppendText(string s) { AppendText(s, false); }

        private void AppendText(string s, bool tx)
        {
            if (string.IsNullOrEmpty(s)) return;
            if (_paused) { Hold(s, tx); return; }   // pauza: text jen do bufferu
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
                // vložený text přebírá barvu znaku před sebou: barvu vždy nastavit
                int len = _rtb.TextLength - Tail.Length - insertAt;
                _rtb.Select(insertAt, len);
                _rtb.SelectionColor = tx ? TxCol : ForeCol;
                if (tx) AddTx(insertAt, insertAt + len);

                if (_rtb.TextLength > MaxChars)
                {
                    // ořezat celé řádky ze začátku
                    int cut = _rtb.TextLength - MaxChars;
                    int nl = _rtb.Text.IndexOf('\n', cut);
                    if (nl > 0 && nl < _rtb.TextLength - Tail.Length) cut = nl + 1;
                    _rtb.Select(0, cut);
                    _rtb.SelectedText = "";
                    from = Math.Max(0, from - cut);
                    ShiftTx(cut);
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
            PositionPauseButton();   // mohl se objevit posuvník
        }

        // ================= Pause / Play =================
        // Pauza zastaví výpis do okna, aby šlo v klidu číst a vybírat text.
        // Nově přijatý text se mezitím drží v bufferu a po Play se doplní.
        // Ovládání: tlačítko v pravém horním rohu, mezerník nebo klávesa Pause
        // v okně, položka v pravém menu.
        private PauseButton _pauseBtn;
        private PauseButton _menuBtn;     // ≡ vedle pauzy: menu s nastavením (pravý klik je pro QTC)
        private ContextMenuStrip _menu;
        private VfoBadge _badge;          // čí text to je, vlevo od ≡
        private bool _paused;
        private readonly ToolTip _pauseTip = new ToolTip { InitialDelay = 300 };

        private void BuildPauseButton()
        {
            _pauseBtn = new PauseButton();
            _pauseBtn.Click += (o, e) => TogglePause();
            Controls.Add(_pauseBtn);
            _pauseBtn.BringToFront();
            _menuBtn = new PauseButton { IsMenu = true };
            _menuBtn.Click += (o, e) => { _rclickIdx = -1; _menu?.Show(_menuBtn, new Point(0, _menuBtn.Height)); };
            Controls.Add(_menuBtn);
            _menuBtn.BringToFront();
            _badge = new VfoBadge();
            Controls.Add(_badge);
            _badge.BringToFront();
            _pauseTip.SetToolTip(_badge, "The VFO this text is from. A click on a call goes to its radio.");
            _pauseTip.SetToolTip(_menuBtn, "Settings: colours, font, SCP, clear window");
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
            if (_menuBtn != null)
                _menuBtn.Location = new Point(Math.Max(_rtb.Left, _pauseBtn.Left - _menuBtn.Width - 3), _pauseBtn.Top);
            if (_badge != null) _badge.Location = new Point(Math.Max(_rtb.Left, _menuBtn.Left - _badge.Width - 3), _pauseBtn.Top);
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

        // Štítek VFO A (modrý) / VFO B (zelený), stejné barvy má i okno s vodopádem.
        private sealed class VfoBadge : Control
        {
            private int _n;

            public VfoBadge()
            {
                SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer, true);
                SetStyle(ControlStyles.Selectable, false);
                TabStop = false;
                Visible = false;
                Font = new Font("Segoe UI", 9f, FontStyle.Bold);
                Size = new Size(TextRenderer.MeasureText("VFO B", Font).Width + 8, 20);
            }

            public void Set(int n)
            {
                if (n == _n) return;
                _n = n;
                Visible = true;
                BringToFront();
                Invalidate();
            }

            protected override void OnPaint(PaintEventArgs e)
            {
                e.Graphics.Clear(_n == 2 ? Color.FromArgb(24, 135, 70) : Color.FromArgb(35, 105, 205));
                TextRenderer.DrawText(e.Graphics, _n == 2 ? "VFO B" : "VFO A", Font, ClientRectangle, Color.White,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
            }
        }

        // Owner-drawn tlačítko: v běhu dvě svislé čárky, v pauze oranžové
        // se šipkou Play a počtem čekajících znaků.
        private sealed class PauseButton : Control
        {
            public bool Paused;
            public int Held;
            public bool IsMenu;        // tlačítko ≡ (menu), ne pauza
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

            private string Label => !IsMenu && Paused && Held > 0 ? "+" + Held : "";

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
                if (IsMenu)
                {
                    // tři vodorovné čárky = menu
                    for (int k = -1; k <= 1; k++) g.FillRectangle(Brushes.White, 7, cy - 1 + 4 * k, 11, 2);
                }
                else if (Paused)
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

        // text přijatý během pauzy, po úsecích; Value = vysílaný text (TX|)
        private readonly System.Collections.Generic.List<System.Collections.Generic.KeyValuePair<string, bool>> _held =
            new System.Collections.Generic.List<System.Collections.Generic.KeyValuePair<string, bool>>();
        private int _heldN;
        private int HeldCount() { return _heldN; }

        private void Hold(string s, bool tx)
        {
            int last = _held.Count - 1;
            if (last >= 0 && _held[last].Value == tx)
                _held[last] = new System.Collections.Generic.KeyValuePair<string, bool>(_held[last].Key + s, tx);
            else
                _held.Add(new System.Collections.Generic.KeyValuePair<string, bool>(s, tx));
            _heldN += s.Length;
            while (_heldN > MaxChars && _held.Count > 0)
            {
                int over = _heldN - MaxChars, n = _held[0].Key.Length;
                if (n <= over) { _held.RemoveAt(0); _heldN -= n; }
                else { _held[0] = new System.Collections.Generic.KeyValuePair<string, bool>(_held[0].Key.Substring(over), _held[0].Value); _heldN -= over; }
            }
            UpdatePauseButton();
        }

        // ================= Vysílaný text (TX|) =================
        // Text, který IonoTTY vysílá, je v okně jinou barvou a jen na čtení:
        // značky v něm se nebarví, klik ani návrhy na něm nic nedělají.
        private readonly System.Collections.Generic.List<int[]> _tx = new System.Collections.Generic.List<int[]>();   // [od, do)

        private Color TxCol
        {
            get
            {
                if (!TxCustom.IsEmpty) return TxCustom;
                return BackCol.GetBrightness() < 0.5f ? Color.FromArgb(255, 150, 60) : Color.FromArgb(170, 70, 0);
            }
        }

        private void AddTx(int from, int to)
        {
            if (to <= from) return;
            int last = _tx.Count - 1;
            if (last >= 0 && _tx[last][1] == from) _tx[last][1] = to;   // navazuje na předchozí dávku
            else _tx.Add(new[] { from, to });
        }

        private void ShiftTx(int cut)
        {
            for (int i = _tx.Count - 1; i >= 0; i--)
            {
                _tx[i][0] -= cut; _tx[i][1] -= cut;
                if (_tx[i][1] <= 0) _tx.RemoveAt(i);
                else if (_tx[i][0] < 0) _tx[i][0] = 0;
            }
        }

        private bool IsTxAt(int i)
        {
            foreach (var r in _tx) if (i >= r[0] && i < r[1]) return true;
            return false;
        }

        private void RecolorTx()
        {
            foreach (var r in _tx)
            {
                if (r[1] > _rtb.TextLength) continue;
                _rtb.Select(r[0], r[1] - r[0]);
                _rtb.SelectionColor = TxCol;
            }
        }

        private void TogglePause()
        {
            _paused = !_paused;
            if (_paused) { UpdatePauseButton(); return; }
            var h = _held.ToArray();
            _held.Clear(); _heldN = 0;
            UpdatePauseButton();
            foreach (var seg in h) AppendText(seg.Key, seg.Value);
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
        //   Shift+klik na QTC (1300 DL1ABC 015, 1300-DL1ABC-015, 1300/DL1ABC/015, i víc
        //                     QTC na jednom řádku nebo zkrácený čas 05 DL1ABC 015)
        //                     -> vyplní Time, Call a Serial v okně QTC (Tab mezi poli)
        //   Shift+klik na hlavičku série (QTC 3/10) -> pole Gr/Num okna QTC ("3/10")
        //   pravý klik na QTC nebo hlavičku = totéž co Shift+klik, je-li zapnutá volba
        //   „QTC – mouse right button“ (jinak pravý klik = menu jako dřív)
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
        // QTC: čas, značka, číslo; oddělovače mezera - / . : = (ne konec řádku).
        // Hledá se kdekoli v řádku: víc QTC na jednom řádku, smetí před nimi nebo za nimi.
        // Čas může být zkrácený na minuty (19 DL1ABC 015 -> hodina z QTC nad ním).
        private const string QtcCall = @"(?:[A-Z0-9]{1,3}/)?[A-Z0-9]{1,2}[0-9][A-Z0-9]{0,3}[A-Z](?:/[A-Z0-9]{1,4})?";
        private const string QtcSep = @"[ \t\-/.:=]+";
        private static readonly Regex QtcRx = new Regex(
            @"(?<![A-Z0-9/])([0-9QWERTYUIOP]{3,4}|[0-9]{2})" + QtcSep + "(" + QtcCall + ")" + QtcSep +
            @"([0-9QWERTYUIOP]{1,4})(?![A-Z0-9])", RegexOptions.Compiled);
        private static readonly Regex QtcFullTimeRx = new Regex(
            @"(?<![A-Z0-9/])([0-9QWERTYUIOP]{4})" + QtcSep + QtcCall + QtcSep + @"[0-9QWERTYUIOP]{1,4}(?![A-Z0-9])",
            RegexOptions.Compiled);
        // hlavička série QTC: QTC 3/10 -> Gr/Num "3/10"
        private static readonly Regex QtcHdrRx = new Regex(
            @"(?<![A-Z0-9])QTC[ \t]*([0-9QWERTYUIOP]{1,3})[ \t]*/[ \t]*([0-9QWERTYUIOP]{1,2})(?![A-Z0-9])",
            RegexOptions.Compiled);
        // návrh značky od IonoTTY " (DL1ABC)" uprostřed řádku QTC nevadí
        private static readonly Regex SuggRx = new Regex(@"\([A-Z0-9/]+\)", RegexOptions.Compiled);
        private const string TrimChars = ",.:;'\"?!=-_*()";

        private void Rtb_MouseDown(object sender, MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Right) { _rclickIdx = _rtb.GetCharIndexFromPosition(e.Location); _target = RadioAt(_rtb.Text, _rclickIdx); return; }
            _downLeft = e.Button == MouseButtons.Left;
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
            if (IsTxAt(idx)) return;   // vlastní vysílaný text: klik nic nepřenáší
            string text = _rtb.Text;
            _target = RadioAt(text, idx);

            // Klik do QTC, když okno QTC není aktivní: do hlavního okna nic nejde
            // (značka, čas ani číslo z QTC nesmí skončit v poli Call vstupního řádku)
            if (QtcTarget() == null && (InQtc(text, idx) || QtcHdrAt(text, idx, true) != null))
            { System.Media.SystemSounds.Beep.Play(); return; }

            if ((mod & Keys.Control) == Keys.Control)
            {
                string tok = TokenAt(text, idx);
                if (tok.Length > 0) PutToCurrentField(tok);
                return;
            }
            if ((mod & Keys.Shift) == Keys.Shift)
            {
                if (QtcAt(text, idx) != null || QtcHdrAt(text, idx, false) != null)
                {
                    if (QtcTarget() == null) System.Media.SystemSounds.Beep.Play();   // okno QTC není aktivní: do logu nic
                    else TransferQtc(text, idx);
                }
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

        // Pravé tlačítko s volbou „QTC – mouse right button“ (ini qtcright=1): na řádku QTC
        // nebo hlavičce QTC 3/10 přenese QTC jako Shift+klik (bez aktivního okna QTC jen
        // pípne), na neznámé značce ukáže jen návrhy z MASTER.SCP, jinde nic; menu
        // s nastavením jen tlačítkem ≡. Bez volby pravé tlačítko otevírá menu jako dřív.
        private int _rclickIdx = -1;

        private void Menu_Opening(object sender, System.ComponentModel.CancelEventArgs e)
        {
            int idx = _rclickIdx;
            _rclickIdx = -1;                                  // tlačítko ≡ nebo klávesa Menu: vždy menu
            if (idx < 0 || !QtcRight) return;                 // volba vypnutá: pravé tlačítko jako dřív
            e.Cancel = true;                                  // volba zapnutá: menu s nastavením jen tlačítkem ≡
            if (IsTxAt(idx)) return;                          // vlastní vysílaný text
            string text = _rtb.Text;
            string w = WordAt(text, idx);
            if (HasSuggestions(w)) { ShowSuggestions(w, InQtc(text, idx)); return; }   // návrhy zůstávají
            if (QtcAt(text, idx) == null && QtcHdrAt(text, idx, false) == null) return;
            if (QtcTarget() == null) System.Media.SystemSounds.Beep.Play();   // okno QTC není aktivní
            else TransferQtc(text, idx);
        }

        // jen návrhy z MASTER.SCP (pravé tlačítko s volbou QTC – mouse right button)
        private void ShowSuggestions(string w, bool inQ)
        {
            var sm = new ContextMenuStrip();
            foreach (var c in Suggest(w, 8))
            {
                string call = c;
                var it = new ToolStripMenuItem("→ " + call) { Font = new Font(sm.Font, FontStyle.Bold) };
                it.Click += (o, e) =>
                {
                    if (inQ && QtcTarget() == null) System.Media.SystemSounds.Beep.Play();
                    else PutCallToEntry(call);
                };
                sm.Items.Add(it);
            }
            sm.Closed += (o, e) => BeginInvoke((Action)(() => sm.Dispose()));
            sm.Show(Cursor.Position);
        }

        // má značka návrhy z MASTER.SCP (pak pravý klik otevře menu s nimi)?
        private bool HasSuggestions(string w)
        {
            return w.Length > 0 && CallRx.IsMatch(w) && _scp.Count > 0 && !_scp.Contains(w) && Suggest(w, 8).Count > 0;
        }

        // QTC nebo hlavička série pod kurzorem do okna QTC; false = nic tu není
        private bool TransferQtc(string text, int idx)
        {
            string[] q = QtcAt(text, idx);
            if (q != null) { PutQtcLine(q[0], q[1], q[2]); return true; }
            string hdr = QtcHdrAt(text, idx, false);
            if (hdr != null) { PutQtcHeader(hdr); return true; }
            return false;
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

        private static string BlankSugg(string s)
        {
            return SuggRx.Replace(s, m => new string(' ', m.Length));
        }

        // QTC pod kurzorem (nebo nejbližší v témže řádku): {čas HHMM, značka, číslo}, jinak null
        private static string[] QtcAt(string text, int i)
        {
            if (i < 0 || i >= text.Length) return null;
            int a = i == 0 ? 0 : text.LastIndexOf('\n', i - 1) + 1;
            int b = text.IndexOf('\n', i);
            if (b < 0) b = text.Length;
            if (b <= a) return null;
            string line = BlankSugg(text.Substring(a, b - a));
            int col = i - a;
            Match best = null;
            int bestD = int.MaxValue;
            for (Match m = QtcRx.Match(line); m.Success; m = m.NextMatch())
            {
                int d = col < m.Index ? m.Index - col : col >= m.Index + m.Length ? col - (m.Index + m.Length) + 1 : 0;
                if (d < bestD) { best = m; bestD = d; }
            }
            if (best == null) return null;
            string time = ToFigures(best.Groups[1].Value);
            if (time.Length == 2)
            {
                string h = HourAbove(text, a + best.Index);
                if (h == null) return null;
                time = h + time;
            }
            else if (time.Length == 3) time = "0" + time;
            return new[] { time, best.Groups[2].Value, ToFigures(best.Groups[3].Value) };
        }

        // hlavička QTC 3/10 v řádku pod kurzorem -> "3/10"; inside: jen když na ní kurzor přímo leží
        private static string QtcHdrAt(string text, int i, bool inside)
        {
            if (i < 0 || i >= text.Length || text[i] == '\n') return null;
            int a = i == 0 ? 0 : text.LastIndexOf('\n', i - 1) + 1;
            int b = text.IndexOf('\n', i);
            if (b < 0) b = text.Length;
            string line = text.Substring(a, b - a);
            int col = i - a;
            Match best = null;
            int bestD = int.MaxValue;
            for (Match m = QtcHdrRx.Match(line); m.Success; m = m.NextMatch())
            {
                int d = col < m.Index ? m.Index - col : col >= m.Index + m.Length ? col - (m.Index + m.Length) + 1 : 0;
                if (d < bestD) { best = m; bestD = d; }
            }
            if (best == null || (inside && bestD > 0)) return null;
            string g = ToFigures(best.Groups[1].Value).TrimStart('0'), n = ToFigures(best.Groups[2].Value).TrimStart('0');
            if (g.Length == 0 || n.Length == 0) return null;
            return g + "/" + n;
        }

        // leží znak i uvnitř QTC (čas značka číslo)?
        private static bool InQtc(string text, int i)
        {
            if (i < 0 || i >= text.Length || text[i] == '\n') return false;
            int a = i == 0 ? 0 : text.LastIndexOf('\n', i - 1) + 1;
            int b = text.IndexOf('\n', i);
            if (b < 0) b = text.Length;
            string line = BlankSugg(text.Substring(a, b - a));
            int col = i - a;
            for (Match m = QtcRx.Match(line); m.Success; m = m.NextMatch())
                if (col >= m.Index && col < m.Index + m.Length) return true;
            return false;
        }

        // značka poslaná z IonoTTY (dvojklik v panelu): naposledy v okně stojí v QTC?
        private static bool LastSeenInQtc(string text, string call)
        {
            int from = Math.Max(0, text.Length - 4000);
            Match m = Regex.Match(text.Substring(from), @"(?<![A-Z0-9/])" + Regex.Escape(call) + @"(?![A-Z0-9/])",
                                  RegexOptions.RightToLeft);
            return m.Success && InQtc(text, from + m.Index);
        }

        // hodina z nejbližšího úplného času QTC (HHMM) před pozicí pos
        private static string HourAbove(string text, int pos)
        {
            int from = Math.Max(0, pos - 4000);
            string s = BlankSugg(text.Substring(from, pos - from));
            string h = null;
            foreach (Match m in QtcFullTimeRx.Matches(s)) h = ToFigures(m.Groups[1].Value).Substring(0, 2);
            return h;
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
                int band = IonoWorkedBands.CurrentBand(_cdata, _radio);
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
        private int _target;                    // rádio, kterému patří text pod myší

        private void PutCallToEntry(string call)
        {
            if (_main == null || string.IsNullOrEmpty(call)) return;
            if (QtcTarget() != null) { PutToCurrentField(call); return; }   // okno QTC: jen aktuální pole
            if (!ToRadio(_target)) return;
            _main.Activate();
            SendKeys.SendWait(WipeKey);        // Alt+W: vymaže vstupní řádek, kurzor skočí do Callsign
            // Kdyby Alt+W nezabral, stará značka v poli zůstane: označíme celé pole přímo
            // (SelectAll), takže ji nová značka přepíše. Shift+End se na to nedá použít,
            // DXlog modifikátory od SendKeys občas nezachytí (1.5.1: nová značka skončila
            // před starou). Po vymazání nevadí.
            SelectCurrentField("{END}{BS 24}");
            QtcLog("call " + call + ": focus " + Describe(FocusedControl()));
            SendKeys.SendWait(Escape(call));
            _entry.CallWritten(call);
        }

        // Značka z IonoTTY (CALL|…). Když ji okno má naposledy v řádku QTC a okno QTC
        // není aktivní, do vstupního řádku nejde (QTC není spojení).
        private void PutCallFromDecoder(string call)
        {
            if (string.IsNullOrEmpty(call)) return;
            if (QtcTarget() == null && LastSeenInQtc(_rtb.Text, call)) return;
            string text = _rtb.Text;
            _target = RadioAt(text, text.LastIndexOf(call, StringComparison.OrdinalIgnoreCase));
            PutCallToEntry(call);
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

        // číslo patří ke značce, ta rádio přepne první
        private bool OtherRadio()
        {
            int now = IonoWorkedBands.Focused(_cdata);
            return now != 0 && _target != 0 && now != _target;
        }

        // Předaný údaj (číslo, zóna, stát...) do pole, kam podle závodu patří.
        // V okně QTC vždy aktuální pole.
        private void PutData(string data)
        {
            if (_main == null || string.IsNullOrEmpty(data)) return;
            if (QtcTarget() == null)
            {
                if (OtherRadio()) { System.Media.SystemSounds.Beep.Play(); return; }
                _main.Activate();
                var res = _entry.GoTo(data, _cdata, _main, QtcLog);
                if (res == IonoEntryField.Result.Failed || (res == IonoEntryField.Result.Ignored && IonoContest.AllDigits(data)))
                    System.Media.SystemSounds.Beep.Play();
                if (res != IonoEntryField.Result.Ready) return;
                // bez další aktivace okna: kurzor už stojí v poli
                SelectCurrentField("{HOME}+{END}");
                SendKeys.SendWait(Escape(data));
                QtcLog("  written: " + IonoEntryField.FocusText());
                return;
            }
            PutToCurrentField(data);
        }

        // Přepíše obsah pole, ve kterém v DXlogu právě stojí kurzor.
        private void PutToCurrentField(string text)
        {
            if (_main == null || string.IsNullOrEmpty(text)) return;
            if (OtherRadio()) { System.Media.SystemSounds.Beep.Play(); return; }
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
            Control f = FocusedControl();
            QtcLog("line " + time + " " + call + " " + serial + ": focus " + Describe(f));
            DumpQtcForm(f);
            // Okno Receive QTC (FrmQTCReceive) má v každém řádku pole txtGRNum<n> před
            // txtQTCTime<n>; Tab za číslem skončí v txtGRNum dalšího řádku. Řádek QTC
            // musí začít v Time téhož řádku.
            Control t = TimeFieldFor(f);
            if (t != null)
            {
                t.Focus();
                QtcLog("  to " + Describe(FocusedControl()));
            }
            else if (f != null && f == _qtcGrNum && Usable(_qtcNext) && _qtcNext != f)
            {
                _qtcNext.Focus();
                QtcLog("  back from Gr/Num to " + Describe(FocusedControl()));
            }
            SendKeys.SendWait("{HOME}+{END}" + Escape(time) + "{TAB}");
            SendKeys.SendWait("{HOME}+{END}" + Escape(call) + "{TAB}");
            SendKeys.SendWait("{HOME}+{END}" + Escape(serial) + "{TAB}");
            _qtcNext = FocusedControl();
            QtcLog("  next " + Describe(_qtcNext));
        }

        // pole Gr/Num (kam šla hlavička) a pole, kam poslal kurzor náš poslední Tab
        private Control _qtcGrNum, _qtcNext;

        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern IntPtr GetFocus();

        private static Control FocusedControl()
        {
            IntPtr h = GetFocus();
            return h == IntPtr.Zero ? null : Control.FromChildHandle(h);
        }

        // kurzor v txtGRNum<n>: pole txtQTCTime<n> téhož řádku, jinak null
        private static Control TimeFieldFor(Control f)
        {
            if (f == null || f.Name == null || !f.Name.StartsWith("txtGRNum", StringComparison.OrdinalIgnoreCase)) return null;
            Form form = f.FindForm();
            if (form == null) return null;
            Control[] c = form.Controls.Find("txtQTCTime" + f.Name.Substring("txtGRNum".Length), true);
            return c.Length > 0 && Usable(c[0]) ? c[0] : null;
        }

        // jednou za okno QTC: seznam polí do logu (jméno, pořadí Tab)
        private Form _qtcDumped;
        private void DumpQtcForm(Control f)
        {
            Form form = f?.FindForm();
            if (form == null || form == _qtcDumped) return;
            _qtcDumped = form;
            var sb = new StringBuilder("form " + form.GetType().Name + ":");
            AppendControls(form, sb);
            QtcLog(sb.ToString());
        }
        private static void AppendControls(Control p, StringBuilder sb)
        {
            foreach (Control c in p.Controls)
            {
                if (c is TextBoxBase || c is ComboBox || c is DataGridView)
                    sb.Append(' ').Append(c.Name).Append('#').Append(c.TabIndex);
                AppendControls(c, sb);
            }
        }

        private static bool Usable(Control c)
        {
            return c != null && !c.IsDisposed && c.CanFocus;
        }

        private static string Describe(Control c)
        {
            if (c == null) return "(none)";
            Form f = c.FindForm();
            return c.GetType().Name + " '" + c.Name + "' in " + (f == null ? "?" : f.GetType().Name + " '" + f.Text + "'");
        }

        // diagnostika přenosu QTC (ini qtclog=1): %APPDATA%\DXLog.net\ExtDecoder_qtc.log
        private static void QtcLog(string s)
        {
            if (!QtcLogOn && !ClickLog) return;
            try
            {
                string p = System.IO.Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                                                  "DXLog.net", "ExtDecoder_qtc.log");
                var fi = new System.IO.FileInfo(p);
                if (fi.Exists && fi.Length > 200000) fi.Delete();
                System.IO.File.AppendAllText(p, DateTime.Now.ToString("HH:mm:ss.fff") + " " + s + Environment.NewLine);
            }
            catch { }
        }

        // Hlavička série do pole Gr/Num okna QTC (kurzor musí stát v Gr/Num), Tab na další pole.
        private void PutQtcHeader(string grnum)
        {
            if (_main == null) return;
            ActivateTarget();
            _qtcGrNum = FocusedControl();
            QtcLog("header " + grnum + ": focus " + Describe(_qtcGrNum));
            SendKeys.SendWait("{HOME}+{END}" + Escape(grnum) + "{TAB}");
            _qtcNext = FocusedControl();
            QtcLog("  next " + Describe(_qtcNext));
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
            try { _udp?.Close(); } catch { }
            base.OnFormClosed(e);
        }
    }
}
