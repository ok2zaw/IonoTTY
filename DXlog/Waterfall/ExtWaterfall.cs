// ExtWaterfall.cs – Custom Form pro DXLog.net: vodopád a spektrum z IonoTTY.
// IonoTTY posílá jeden UDP datagram na řádek spektra (popis: win/dxwf.h a
// DXlog/docs/PROTOCOL.md), okno si ho samo obarví. Samostatná DLL, okna
// s textem dekodérů (DXLogExtDecoder.dll) na ní nezávisí.
//
// Build: .NET Framework 4.8, x86, reference na DXLog.net.exe (build.bat).
// Instalace: DLL do %appdata%\DXLog.net\CustomForms, v DXLogu menu Custom.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

namespace DXLog.net
{
    /// <summary>One spectrum frame from IonoTTY (win/dxwf.h).</summary>
    internal sealed class WfRow
    {
        public bool Tx, Mirrored, Lsb;
        public string Of = "";               // "VFO A" / "VFO B" of the SDR, else empty
        public float F0, Df, ViewF0, ViewBw, Mark, Space, Baud, Floor, DivDb, LoDb;
        public double Vfo;
        public float[] Db;

        private static bool Ok(float v) { return !float.IsNaN(v) && !float.IsInfinity(v); }

        /// <summary>null when it is not a valid frame.</summary>
        public static WfRow Parse(byte[] b)
        {
            if (b == null || b.Length < 72 || b[0] != 'I' || b[1] != 'W' || b[2] != 'F' || b[3] != '1') return null;
            int hdr = BitConverter.ToUInt16(b, 4), flags = BitConverter.ToUInt16(b, 6), n = BitConverter.ToUInt16(b, 60);
            if (hdr < 72 || n < 2 || hdr + n > b.Length) return null;
            var r = new WfRow
            {
                Tx = (flags & 1) != 0, Mirrored = (flags & 2) != 0, Lsb = (flags & 4) != 0,
                Of = (flags & 8) != 0 ? "VFO A" : (flags & 16) != 0 ? "VFO B" : "",
                F0 = BitConverter.ToSingle(b, 12), Df = BitConverter.ToSingle(b, 16),
                ViewF0 = BitConverter.ToSingle(b, 20), ViewBw = BitConverter.ToSingle(b, 24),
                Mark = BitConverter.ToSingle(b, 28), Space = BitConverter.ToSingle(b, 32),
                Baud = BitConverter.ToSingle(b, 36), Floor = BitConverter.ToSingle(b, 48),
                DivDb = BitConverter.ToSingle(b, 52), LoDb = BitConverter.ToSingle(b, 56),
                Vfo = BitConverter.ToDouble(b, 64),
                Db = new float[n]
            };
            float z = BitConverter.ToSingle(b, 40), step = BitConverter.ToSingle(b, 44);
            if (!Ok(r.F0) || !Ok(r.Df) || !Ok(r.ViewF0) || !Ok(r.ViewBw) || !Ok(r.Mark) || !Ok(r.Space) || !Ok(r.Baud)
                || !Ok(r.Floor) || !Ok(r.DivDb) || !Ok(r.LoDb) || !Ok(z) || !Ok(step)) return null;
            if (r.Df < 0.01f || r.ViewBw < 10 || r.ViewBw > 48000 || Math.Abs(r.ViewF0) > 48000 || r.DivDb < 0.1f) return null;
            if (!(r.Vfo >= 0 && r.Vfo < 1e12)) r.Vfo = 0;
            for (int i = 0; i < n; i++) r.Db[i] = z + step * b[hdr + i];
            return r;
        }

        public bool SameShape(WfRow o)
        {
            return Tx == o.Tx && Mirrored == o.Mirrored && F0 == o.F0 && Df == o.Df && Db.Length == o.Db.Length
                && ViewF0 == o.ViewF0 && ViewBw == o.ViewBw;
        }

        /// <summary>The level at pixel x of w: between two values, or the strongest of those the pixel covers.</summary>
        public float At(int x, int w, float vf0, float vbw, bool mirrored)
        {
            double u0 = (double)x / w, u1 = (x + 1.0) / w;
            if (mirrored) { double t = 1 - u1; u1 = 1 - u0; u0 = t; }
            double a = (vf0 + u0 * vbw - F0) / Df, b = (vf0 + u1 * vbw - F0) / Df;
            if (b - a <= 1)
            {
                double c = 0.5 * (a + b);
                int i = (int)Math.Floor(c);
                if (i < 0 || i >= Db.Length - 1) return float.NaN;
                float fr = (float)(c - i);
                return Db[i] * (1 - fr) + Db[i + 1] * fr;
            }
            int i0 = (int)Math.Ceiling(a), i1 = (int)Math.Floor(b);
            float m = float.NaN;
            for (int i = Math.Max(i0, 0); i <= i1 && i < Db.Length; i++) if (!(Db[i] <= m)) m = Db[i];
            return m;
        }
    }

    /// <summary>The waterfall of what IonoTTY's main decoders hear (with both VFOs of the SDR: of VFO A).</summary>
    public partial class ExtWaterfall : KForm
    {
        // --- identifikace pro DXLog (unikátní; 1101–1104 mají okna s textem) ---
        public static string CusWinName { get { return "IonoTTY waterfall"; } }
        public static int CusFormID { get { return 1105; } }
        private WfView _view;

        public ExtWaterfall() { BuildUi(); }
        public ExtWaterfall(ContestData cdata)
        {
            BuildUi();
            FormLayoutChangeEvent += InitializeLayout;
        }

        private void BuildUi()
        {
            Text = CusWinName;
            FormID = CusFormID;
            Name = "ExtWaterfallIonoTTY";    // DXLog rozlišuje okna podle Name a FormID
            ClientSize = new Size(520, 240);
            _view = new WfView(this, "ExtWaterfall.ini", 52064, "In IonoTTY: Settings > DXLog waterfall > Send spectrum.");
        }

        public override void InitializeLayout()
        {
            // celá velikost písma a try: viz ExtDecoder.cs (pád KForm v novém logu)
            try { base.InitializeLayout(new Font("Segoe UI", 9f)); }
            catch (Exception) { }
            _view.Start((ParentForm ?? Owner) as FrmMain);
        }

        protected override void OnFormClosed(FormClosedEventArgs e) { _view.Close(); base.OnFormClosed(e); }
        protected override void Dispose(bool disposing)
        {
            if (disposing) _view.StopUdp();
            base.Dispose(disposing);
            if (disposing) _view.FreeBitmap();   // až po panelu, ten z ní kreslí
        }
    }

    /// <summary>The same of the SDR's VFO B, while IonoTTY receives both (A + B).</summary>
    public partial class ExtWaterfallB : KForm
    {
        public static string CusWinName { get { return "IonoTTY waterfall VFO B"; } }
        public static int CusFormID { get { return 1108; } }
        private WfView _view;

        public ExtWaterfallB() { BuildUi(); }
        public ExtWaterfallB(ContestData cdata)
        {
            BuildUi();
            FormLayoutChangeEvent += InitializeLayout;
        }

        private void BuildUi()
        {
            Text = CusWinName;
            FormID = CusFormID;
            Name = "ExtWaterfallIonoTTY_B";
            ClientSize = new Size(520, 240);
            _view = new WfView(this, "ExtWaterfallB.ini", 52069, "In IonoTTY: receive from the SDR and turn on A + B.");
        }

        public override void InitializeLayout()
        {
            try { base.InitializeLayout(new Font("Segoe UI", 9f)); }
            catch (Exception) { }
            _view.Start((ParentForm ?? Owner) as FrmMain);
        }

        protected override void OnFormClosed(FormClosedEventArgs e) { _view.Close(); base.OnFormClosed(e); }
        protected override void Dispose(bool disposing)
        {
            if (disposing) _view.StopUdp();
            base.Dispose(disposing);
            if (disposing) _view.FreeBitmap();
        }
    }

    /// <summary>All of a waterfall window but the form itself, which DXLog wants as a class of its own.</summary>
    internal sealed class WfView
    {
        private readonly Form _form;
        private readonly string _ini, _hint;

        // --- nastavení (%appdata%\DXLog.net\ExtWaterfall.ini, ExtWaterfallB.ini) ---
        private readonly int DefaultPort;
        private int UdpPort;
        private bool Lan = false;            // příjem i ze sítě, jinak jen z tohoto PC
        private int Mode = 0;                // 0 obojí, 1 jen vodopád, 2 jen spektrum
        private int Palette = 0;             // index do Pals
        private int Bright = 0;              // dB, + = světlejší
        private int Contrast = 0;            // -10 .. +10, + = ostřejší
        private int Interval = 0;            // ms mezi řádky, 0 = každý řádek z IonoTTY
        private float Split = 0.35f;         // podíl výšky pro spektrum
        private bool ShowRf = true;          // stupnice v kHz, když IonoTTY zná VFO

        private string IniPath
        {
            get
            {
                return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "DXLog.net", _ini);
            }
        }

        private const int MaxRows = 1500;    // historie vodopádu (řádky)
        private FrmMain _main;
        private WfPanel _pan;
        private UdpClient _udp;
        private Thread _rxThread;
        private volatile bool _running;
        private bool _busy;                  // port drží jiný program
        private readonly ConcurrentQueue<WfRow> _q = new ConcurrentQueue<WfRow>();
        private int _posted;                 // 1 = Drain už čeká ve frontě GUI
        private System.Windows.Forms.Timer _timer;
        private ContextMenuStrip _menu;

        private readonly List<WfRow> _rows = new List<WfRow>();   // kruhově, _head = nejnovější
        private int _head = -1;
        private WfRow _last;                 // naposledy zobrazený řádek
        private WfRow _acc;                  // průměr řádků při pomalém překreslování
        private int _accN, _accT0;
        private int _lastT;                  // kdy přišel poslední řádek
        private bool _live;

        private int[] _px;
        private GCHandle _pin;
        private Bitmap _bmp;
        private int _bw, _bh;
        private bool _splitDrag;

        public WfView(Form form, string ini, int port, string hint)
        {
            _form = form; _ini = ini; _hint = hint;
            DefaultPort = UdpPort = port;
            LoadConfig();
            _pan = new WfPanel { Dock = DockStyle.Fill, BackColor = Color.Black };
            _pan.Paint += Pan_Paint;
            _pan.Resize += (s, e) => { Rebuild(); _pan.Invalidate(); };
            _pan.MouseDown += Pan_MouseDown;
            _pan.MouseMove += Pan_MouseMove;
            _pan.MouseUp += Pan_MouseUp;
            _pan.MouseDoubleClick += (s, e) =>
            {
                if (e.Button == MouseButtons.Left && OnSplitter(e.Y)) { Split = 0.35f; Relayout(); SaveConfig(); }
            };
            _pan.MouseWheel += Pan_MouseWheel;
            _form.Controls.Add(_pan);
            BuildMenu();
            _timer = new System.Windows.Forms.Timer { Interval = 1000 };
            _timer.Tick += (s, e) =>
            {
                if (_busy) StartUdp();       // port se mezitím mohl uvolnit
                bool live = _last != null && unchecked(Environment.TickCount - _lastT) < 3000;
                if (live != _live) { _live = live; _pan.Invalidate(); }
            };
        }

        public void Start(FrmMain main)
        {
            if (_main == null) _main = main;
            _timer.Start();
            StartUdp();
        }

        // ================= příjem =================
        private void StartUdp()
        {
            if (_running) return;
            UdpClient u;
            try { u = new UdpClient(new IPEndPoint(Lan ? IPAddress.Any : IPAddress.Loopback, UdpPort)); }
            catch (SocketException) { _busy = true; _pan.Invalidate(); return; }
            _busy = false;
            _udp = u;
            _running = true;
            _rxThread = new Thread(() => RxLoop(u)) { IsBackground = true, Name = "ExtWaterfallRx" };
            _rxThread.Start();
            _pan.Invalidate();
        }

        public void StopUdp()
        {
            _running = false;
            try { if (_udp != null) _udp.Close(); } catch (Exception) { }
            try { if (_rxThread != null) _rxThread.Join(500); } catch (Exception) { }
            _udp = null;
            _rxThread = null;
        }

        private void RxLoop(UdpClient u)
        {
            var remote = new IPEndPoint(IPAddress.Any, 0);
            while (_running)
            {
                try
                {
                    WfRow r = WfRow.Parse(u.Receive(ref remote));
                    if (r == null) continue;
                    _q.Enqueue(r);
                    WfRow old;
                    while (_q.Count > 100) _q.TryDequeue(out old);      // GUI stojí: zahodit staré
                    if (Interlocked.Exchange(ref _posted, 1) == 0)
                    {
                        try { _form.BeginInvoke((Action)Drain); }
                        catch (InvalidOperationException) { _posted = 0; }   // okno ještě/už nemá handle
                    }
                }
                catch (SocketException) { if (!_running) break; }
                catch (ObjectDisposedException) { break; }
            }
        }

        // GUI vlákno: řádky z fronty do vodopádu, překreslit jednou za všechny
        private void Drain()
        {
            Interlocked.Exchange(ref _posted, 0);
            if (_form.IsDisposed) return;
            bool drawn = false;
            WfRow r;
            while (_q.TryDequeue(out r))
            {
                _lastT = Environment.TickCount;
                if (!_live) { _live = true; drawn = true; }
                drawn |= Accumulate(r);
            }
            if (drawn) _pan.Invalidate();
        }

        // Pomalejší překreslování (vzdálená plocha): řádky se průměrují, takže
        // se žádný signál neztratí, jen vodopád běží pomaleji.
        private bool Accumulate(WfRow r)
        {
            if (Interval <= 0) { _acc = null; Push(r); return true; }
            int now = Environment.TickCount;
            bool drawn = false;
            if (_acc != null && !_acc.SameShape(r)) { Flush(); drawn = true; }
            if (_acc == null) _accN = 1;
            else
            {
                for (int i = 0; i < r.Db.Length; i++) r.Db[i] += _acc.Db[i];
                _accN++;
            }
            _acc = r;                        // hlavička z novějšího řádku
            int over = unchecked(now - _accT0) - Interval;   // od minulého zobrazení
            if (over >= 0)
            {
                Flush();
                _accT0 = over > Interval ? now : now - over;
                drawn = true;
            }
            return drawn;
        }

        private void Flush()
        {
            for (int i = 0; i < _acc.Db.Length; i++) _acc.Db[i] /= _accN;
            Push(_acc);
            _acc = null;
        }

        private void Push(WfRow r)
        {
            bool view = _last == null || _last.ViewF0 != r.ViewF0 || _last.ViewBw != r.ViewBw || _last.Mirrored != r.Mirrored;
            bool rf = (_last != null && RfRow(_last)) != RfRow(r);
            if (_rows.Count < MaxRows) { _rows.Add(r); _head = _rows.Count - 1; }
            else { _head = (_head + 1) % MaxRows; _rows[_head] = r; }
            _last = r;
            if (view || rf || _px == null) { Rebuild(); return; }
            if (_bh > 1) Array.Copy(_px, 0, _px, _bw, _bw * (_bh - 1));
            DrawRow(r, 0);
        }

        // ================= vodopád =================
        private int AxisH { get { return _last != null && RfRow(_last) ? 30 : 17; } }
        private bool RfRow(WfRow r) { return ShowRf && r.Vfo > 0; }
        private int SpecH
        {
            get
            {
                int free = Math.Max(0, _pan.ClientSize.Height - AxisH);
                if (Mode == 1) return 0;
                if (Mode == 2) return free;
                return Math.Min(Math.Max((int)(free * Split), Math.Min(30, free)), Math.Max(0, free - 20));
            }
        }
        private int WfTop { get { return SpecH + AxisH; } }

        public void FreeBitmap()
        {
            if (_bmp != null) { _bmp.Dispose(); _bmp = null; }
            if (_pin.IsAllocated) _pin.Free();
            _px = null;
            _bw = _bh = 0;
        }

        // celý vodopád znovu z historie: jiná velikost, barvy, rozsah nebo směr
        private void Rebuild()
        {
            int w = _pan.ClientSize.Width, h = Mode == 2 ? 0 : _pan.ClientSize.Height - WfTop;
            if (w < 2 || h < 1) { FreeBitmap(); return; }
            if (_px == null || w != _bw || h != _bh)
            {
                FreeBitmap();
                _px = new int[w * h];
                _pin = GCHandle.Alloc(_px, GCHandleType.Pinned);
                _bmp = new Bitmap(w, h, w * 4, PixelFormat.Format32bppRgb, _pin.AddrOfPinnedObject());
                _bw = w; _bh = h;
            }
            Array.Clear(_px, 0, _px.Length);
            for (int y = 0; y < h && y < _rows.Count; y++)
                DrawRow(_rows[(_head - y + _rows.Count) % _rows.Count], y);
        }

        private void DrawRow(WfRow r, int y)
        {
            // jako v IonoTTY: šum tmavý, rozsah podle stupnice spektra, aspoň 12 dB
            double range = Math.Max(12, r.DivDb * 6 * 0.8) * Math.Pow(2, -Contrast / 5.0);
            double lo = r.Floor - 3 - Bright;
            int[] lut = Lut(Palette);
            int o = y * _bw;
            double k = 255 / range;
            for (int x = 0; x < _bw; x++)
            {
                float v = r.At(x, _bw, _last.ViewF0, _last.ViewBw, _last.Mirrored);
                if (float.IsNaN(v)) { _px[o + x] = 0; continue; }
                double t = (v - lo) * k;
                _px[o + x] = lut[t <= 0 ? 0 : t >= 255 ? 255 : (int)t];
            }
        }

        // stejné palety jako IonoTTY (win/main.c, g_wf_pals)
        private static readonly string[] PalNames = { "Classic (blue)", "Gold", "Grey", "Inferno", "Viridis", "Green phosphor", "Ocean" };
        private static readonly int[][] Pals =
        {
            new[] {   0,   0,  10,   10,  20, 120,    0, 150, 220,  240, 230,  40,  250,  70,  20,  255, 255, 255 },
            new[] {  10,  10,  10,   62,  46,  18,  140, 100,  22,  219, 164,  28,  245, 214, 120,  255, 255, 255 },
            new[] {   0,   0,   0,   40,  40,  40,   95,  95,  95,  155, 155, 155,  210, 210, 210,  255, 255, 255 },
            new[] {   0,   0,   4,   50,  10,  94,  136,  34, 106,  218,  72,  52,  251, 155,   6,  252, 255, 164 },
            new[] {  14,   6,  30,   59,  50, 120,   33, 145, 140,   94, 201,  98,  190, 223,  38,  253, 231,  37 },
            new[] {   0,   6,   2,    6,  48,  20,   20, 110,  50,   60, 190,  90,  150, 240, 160,  240, 255, 240 },
            new[] {   0,   2,  12,    6,  24,  70,   20,  70, 150,   60, 140, 220,  150, 210, 250,  255, 255, 255 },
        };
        private static readonly int[][] _luts = new int[7][];
        private static int[] Lut(int p)
        {
            if (_luts[p] != null) return _luts[p];
            var l = new int[256];
            for (int i = 0; i < 256; i++)
            {
                double t = i / 255.0 * 5;
                int k = Math.Min(4, (int)t);
                double f = t - k;
                int c = 0;
                for (int j = 0; j < 3; j++)
                    c = c << 8 | (int)(Pals[p][k * 3 + j] + f * (Pals[p][k * 3 + 3 + j] - Pals[p][k * 3 + j]));
                l[i] = c;
            }
            return _luts[p] = l;
        }

        // ================= kreslení =================
        private struct Colors { public Color Bg, Band, Grid, Text, Fill, Trace, Mark, Rf; }
        private Colors Cols()
        {
            // barvy spektra podle motivů IonoTTY: zlatý k zlaté paletě, jinak modrý
            if (Palette == 1)
                return new Colors
                {
                    Bg = Color.FromArgb(18, 18, 18), Band = Color.FromArgb(59, 46, 16), Grid = Color.FromArgb(42, 42, 42),
                    Text = Color.FromArgb(154, 154, 154), Fill = Color.FromArgb(58, 54, 44), Trace = Color.FromArgb(232, 228, 218),
                    Mark = Color.FromArgb(219, 164, 28), Rf = Color.FromArgb(240, 195, 78)
                };
            return new Colors
            {
                Bg = Color.FromArgb(14, 18, 26), Band = Color.FromArgb(42, 40, 26), Grid = Color.FromArgb(40, 48, 62),
                Text = Color.FromArgb(150, 160, 180), Fill = Color.FromArgb(26, 72, 112), Trace = Color.FromArgb(130, 215, 255),
                Mark = Color.FromArgb(240, 190, 60), Rf = Color.FromArgb(120, 200, 150)
            };
        }

        private static int HzX(double hz, int w, WfRow r)
        {
            double u = (hz - r.ViewF0) / r.ViewBw;
            return (int)((r.Mirrored ? 1 - u : u) * w);
        }

        private void Pan_Paint(object sender, PaintEventArgs e)
        {
            try { DrawAll(e.Graphics, _pan.ClientSize.Width, _pan.ClientSize.Height); }
            catch (Exception) { }            // chyba kreslení nesmí shodit DXLog
        }

        private void DrawAll(Graphics g, int w, int h)
        {
            Colors c = Cols();
            using (var bg = new SolidBrush(c.Bg)) g.FillRectangle(bg, 0, 0, w, h);
            if (w < 20 || h < 20) return;
            using (var font = new Font("Segoe UI", 8f))
            {
                WfRow r = _last;
                if (r != null)
                {
                    int sh = SpecH, ah = AxisH, wt = sh + ah;
                    if (sh > 0) DrawSpec(g, r, c, font, w, sh);
                    if (_bmp != null)
                    {
                        g.CompositingMode = CompositingMode.SourceCopy;
                        g.DrawImageUnscaled(_bmp, 0, wt);
                        g.CompositingMode = CompositingMode.SourceOver;
                    }
                    DrawAxis(g, r, c, font, w, sh, ah);
                    if (sh == 0 && r.Of != "") VfoBadge(g, r.Of, wt);
                    if (r.Tx) Badge(g, "TX signal", font, c, w, sh > 0 ? 2 : wt + 2);
                }
                if (_busy) Message(g, "UDP port " + UdpPort + " is used by another program or window.\nRight-click: UDP port…", font, w, h);
                else if (!_live)
                    Message(g, "No spectrum from IonoTTY on UDP port " + UdpPort
                        + ".\n" + _hint, font, w, h);
            }
        }

        // stejné barvy jako štítek v okně s textem (Sdr/ExtVfo.cs)
        private static int VfoBadge(Graphics g, string s, int y)
        {
            using (var f = new Font("Segoe UI", 9f, FontStyle.Bold))
            {
                Size z = TextRenderer.MeasureText(g, s, f);
                using (var b = new SolidBrush(s.EndsWith("B") ? Color.FromArgb(24, 135, 70) : Color.FromArgb(35, 105, 205)))
                    g.FillRectangle(b, 0, y, z.Width + 2, z.Height + 2);
                TextRenderer.DrawText(g, s, f, new Point(1, y + 1), Color.White);
                return z.Width + 2;
            }
        }

        private static void Badge(Graphics g, string s, Font f, Colors c, int w, int y)
        {
            Size z = TextRenderer.MeasureText(g, s, f);
            using (var b = new SolidBrush(Color.FromArgb(170, 40, 30))) g.FillRectangle(b, w - z.Width - 4, y, z.Width + 2, z.Height + 1);
            TextRenderer.DrawText(g, s, f, new Point(w - z.Width - 3, y), Color.White);
        }

        private static void Message(Graphics g, string s, Font f, int w, int h)
        {
            const TextFormatFlags tf = TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.WordBreak;
            Size z = TextRenderer.MeasureText(g, s, f, new Size(Math.Max(40, w - 20), h), tf);
            var rc = new Rectangle((w - z.Width) / 2 - 6, (h - z.Height) / 2 - 4, z.Width + 12, z.Height + 8);
            using (var b = new SolidBrush(Color.FromArgb(30, 30, 30))) g.FillRectangle(b, rc);
            TextRenderer.DrawText(g, s, f, rc, Color.Gainsboro, tf);
        }

        private static int GridStep(WfRow r, int w, int minPx)
        {
            int[] st = { 20, 50, 100, 200, 500, 1000, 2000, 5000 };
            foreach (int s in st) if (s / r.ViewBw * w >= minPx) return s;
            return 10000;
        }

        private void DrawSpec(Graphics g, WfRow r, Colors c, Font font, int w, int h)
        {
            int xm = HzX(r.Mark, w, r), xs = HzX(r.Space, w, r), half = (int)(r.Baud * 0.8 / r.ViewBw * w) + 1;
            using (var b = new SolidBrush(c.Band))
            {
                g.FillRectangle(b, xm - half, 0, 2 * half + 1, h);
                g.FillRectangle(b, xs - half, 0, 2 * half + 1, h);
            }
            const int top = 3;
            int bot = h - 1;
            double span = r.DivDb * 6;
            using (var p = new Pen(c.Grid))
            {
                int st = GridStep(r, w, 58);
                for (int f = ((int)r.ViewF0 / st + 1) * st; f < r.ViewF0 + r.ViewBw; f += st) g.DrawLine(p, HzX(f, w, r), 0, HzX(f, w, r), bot);
                for (int k = 1; k < 6; k++)
                {
                    int y = bot - (int)(k * (bot - top) / 6.0);
                    g.DrawLine(p, 0, y, w, y);
                }
            }
            var pts = new Point[w + 2];
            pts[0] = new Point(0, bot);
            for (int x = 0; x < w; x++)
            {
                float v = r.At(x, w, r.ViewF0, r.ViewBw, r.Mirrored);
                int y = float.IsNaN(v) ? bot : bot - (int)((v - r.LoDb) / span * (bot - top));
                pts[x + 1] = new Point(x, Math.Max(top, Math.Min(bot, y)));
            }
            pts[w + 1] = new Point(w - 1, bot);
            using (var b = new SolidBrush(c.Fill)) g.FillPolygon(b, pts);
            var line = new Point[w];
            Array.Copy(pts, 1, line, 0, w);
            using (var p = new Pen(c.Trace)) g.DrawLines(p, line);
            using (var p = new Pen(c.Mark))
            {
                g.DrawLine(p, xm, 0, xm, bot);
                p.DashStyle = DashStyle.Dot;
                g.DrawLine(p, xs, 0, xs, bot);
            }
            TextRenderer.DrawText(g, "M", font, new Point(xm + 1, 0), c.Mark);
            TextRenderer.DrawText(g, "S", font, new Point(xs + 1, 0), c.Mark);
            int x0 = 0;
            if (r.Of != "")
            {
                x0 = VfoBadge(g, r.Of, 0) + 2;
            }
            if (h >= 60) TextRenderer.DrawText(g, r.DivDb.ToString("0.#", CultureInfo.InvariantCulture) + " dB/div", font, new Point(x0, 0), c.Text);
        }

        // Stupnice mezi spektrem a vodopádem: tón v Hz, pod ním kmitočet v kHz.
        // Je zároveň dělicí lištou (tažení myší).
        private void DrawAxis(Graphics g, WfRow r, Colors c, Font font, int w, int y, int ah)
        {
            using (var b = new SolidBrush(c.Bg)) g.FillRectangle(b, 0, y, w, ah);
            bool rf = RfRow(r);
            int st = GridStep(r, w, rf ? 64 : 44);
            using (var p = new Pen(c.Text))
                for (int f = ((int)r.ViewF0 / st + 1) * st; f < r.ViewF0 + r.ViewBw; f += st)
                {
                    int x = HzX(f, w, r);
                    g.DrawLine(p, x, y, x, y + 4);
                    if (x > w - 24) continue;          // popisek by byl useknutý
                    TextRenderer.DrawText(g, f.ToString(), font, new Point(x, y + 1), c.Text);
                    if (rf)
                        TextRenderer.DrawText(g, ((r.Vfo + (r.Lsb ? -f : f)) / 1000).ToString("0.00", CultureInfo.InvariantCulture),
                            font, new Point(x, y + 14), c.Rf);
                }
            // značky mark (plná) a space (dutá) nad vodopádem
            int xm = HzX(r.Mark, w, r), xs = HzX(r.Space, w, r), yb = y + ah;
            int len = Mode == 2 ? 0 : 6;
            using (var b = new SolidBrush(c.Mark))
            {
                g.FillRectangle(b, xm - 1, yb - 4, 3, 4 + len);
                g.FillRectangle(b, xs - 1, yb - 4, 3, 4 + len);
            }
            using (var b = new SolidBrush(c.Bg)) g.FillRectangle(b, xs, yb - 3, 1, 2 + len);
        }

        // ================= myš =================
        private bool OnSplitter(int y)
        {
            return Mode == 0 && _last != null && y >= SpecH - 2 && y < WfTop;
        }

        private void Relayout() { Rebuild(); _pan.Invalidate(); }

        private void Pan_MouseDown(object sender, MouseEventArgs e)
        {
            if (e.Button == MouseButtons.Left && OnSplitter(e.Y)) _splitDrag = true;
        }

        private void Pan_MouseMove(object sender, MouseEventArgs e)
        {
            if (_splitDrag)
            {
                int free = Math.Max(1, _pan.ClientSize.Height - AxisH);
                Split = Math.Max(0.08f, Math.Min(0.92f, (e.Y - AxisH / 2f) / free));
                Relayout();
            }
            Cursor want = _splitDrag || OnSplitter(e.Y) ? Cursors.HSplit : Cursors.Default;
            if (_pan.Cursor != want) _pan.Cursor = want;
        }

        private void Pan_MouseUp(object sender, MouseEventArgs e)
        {
            if (_splitDrag) { _splitDrag = false; SaveConfig(); }
            if (e.Button == MouseButtons.Left) BackToLog();
        }

        // kolečko: jas, Ctrl + kolečko: kontrast
        private void Pan_MouseWheel(object sender, MouseEventArgs e)
        {
            int d = Math.Sign(e.Delta);
            if ((Control.ModifierKeys & Keys.Control) != 0) Contrast = Clamp(Contrast + d, -10, 10);
            else Bright = Clamp(Bright + d, -30, 30);
            Relayout();
            SaveConfig();
        }

        // klávesnice patří vstupnímu řádku DXLogu
        private void BackToLog()
        {
            try { if (_main != null) _main.Activate(); } catch (Exception) { }
        }

        private static int Clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

        // ================= menu =================
        private void BuildMenu()
        {
            _menu = new ContextMenuStrip();
            _menu.Opening += (s, e) => { FillMenu(); e.Cancel = false; };
            _menu.Closed += (s, e) =>
            {
                SaveConfig();
                if (e.CloseReason != ToolStripDropDownCloseReason.ItemClicked) BackToLog();
            };
            FillMenu();
            _pan.ContextMenuStrip = _menu;
        }

        private ToolStripMenuItem Item(string text, bool on, Action a)
        {
            return new ToolStripMenuItem(text, null, (s, e) => { a(); Relayout(); SaveConfig(); BackToLog(); }) { Checked = on };
        }

        private ToolStripMenuItem Slider(string text, int min, int max, int val, Action<int> set)
        {
            var it = new ToolStripMenuItem(text + ": " + val.ToString("+0;-0;0"));
            var tb = new TrackBar { Minimum = min, Maximum = max, Value = val, TickFrequency = 5, AutoSize = false, Size = new Size(220, 32) };
            tb.ValueChanged += (s, e) => { set(tb.Value); it.Text = text + ": " + tb.Value.ToString("+0;-0;0"); Relayout(); };
            it.DropDownItems.Add(new ToolStripControlHost(tb) { AutoSize = false, Size = new Size(224, 34) });
            it.DropDownItems.Add(new ToolStripMenuItem("Reset", null, (s, e) => { set(0); Relayout(); SaveConfig(); BackToLog(); }));
            return it;
        }

        private void FillMenu()
        {
            // staré položky (i posuvníky) uvolnit až po naplnění
            var old = new ToolStripItem[_menu.Items.Count];
            _menu.Items.CopyTo(old, 0);
            _menu.Items.Clear();
            foreach (var o in old) o.Dispose();

            _menu.Items.Add(Item("Spectrum and waterfall", Mode == 0, () => Mode = 0));
            _menu.Items.Add(Item("Waterfall only", Mode == 1, () => Mode = 1));
            _menu.Items.Add(Item("Spectrum only", Mode == 2, () => Mode = 2));
            _menu.Items.Add(new ToolStripSeparator());
            var pal = new ToolStripMenuItem("Colours");
            for (int i = 0; i < PalNames.Length; i++) { int k = i; pal.DropDownItems.Add(Item(PalNames[k], Palette == k, () => Palette = k)); }
            _menu.Items.Add(pal);
            _menu.Items.Add(Slider("Brightness (wheel)", -30, 30, Bright, v => Bright = v));
            _menu.Items.Add(Slider("Contrast (Ctrl+wheel)", -10, 10, Contrast, v => Contrast = v));
            var sp = new ToolStripMenuItem("Refresh");
            string[] sn = { "Every row (fastest)", "3 per second", "2 per second", "1 per second", "Every 2 seconds" };
            int[] sv = { 0, 330, 500, 1000, 2000 };
            for (int i = 0; i < sn.Length; i++) { int k = i; sp.DropDownItems.Add(Item(sn[k], Interval == sv[k], () => { Interval = sv[k]; _acc = null; })); }
            sp.DropDownItems.Add(new ToolStripSeparator());
            sp.DropDownItems.Add(new ToolStripMenuItem("Slower = less data over remote desktop") { Enabled = false });
            _menu.Items.Add(sp);
            _menu.Items.Add(Item("Radio frequency scale (kHz)", ShowRf, () => ShowRf = !ShowRf));
            _menu.Items.Add(Item("Clear", false, () => { _rows.Clear(); _head = -1; _acc = null; }));
            _menu.Items.Add(new ToolStripSeparator());
            _menu.Items.Add(new ToolStripMenuItem("UDP port (" + UdpPort + ")…", null, (s, e) => AskPort()));
            _menu.Items.Add(Item("Receive from the network (IonoTTY on another PC)", Lan, () => { Lan = !Lan; StopUdp(); StartUdp(); }));
        }

        private void AskPort()
        {
            using (var f = new Form
            {
                Text = "UDP port", FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false,
                ShowInTaskbar = false, StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(270, 84)
            })
            {
                var l = new Label { Text = "Same as in IonoTTY (default " + DefaultPort + "):", Left = 10, Top = 14, Width = 180, Height = 20 };
                var n = new NumericUpDown { Minimum = 1025, Maximum = 65535, Value = UdpPort, Left = 194, Top = 12, Width = 66 };
                var ok = new Button { Text = "OK", DialogResult = DialogResult.OK, Left = 104, Top = 48, Width = 74 };
                var no = new Button { Text = "Cancel", DialogResult = DialogResult.Cancel, Left = 186, Top = 48, Width = 74 };
                f.Controls.AddRange(new Control[] { l, n, ok, no });
                f.AcceptButton = ok; f.CancelButton = no;
                if (f.ShowDialog(_form) == DialogResult.OK && ((int)n.Value != UdpPort || _busy))
                {
                    UdpPort = (int)n.Value;
                    SaveConfig();
                    StopUdp();
                    StartUdp();
                }
            }
            BackToLog();
        }

        // ================= ini =================
        private void LoadConfig()
        {
            try
            {
                if (!File.Exists(IniPath)) return;
                foreach (string line in File.ReadAllLines(IniPath))
                {
                    int eq = line.IndexOf('=');
                    if (eq < 0) continue;
                    int v;
                    if (!int.TryParse(line.Substring(eq + 1).Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out v)) continue;
                    switch (line.Substring(0, eq).Trim().ToLowerInvariant())
                    {
                        case "port": if (v > 1024 && v < 65536) UdpPort = v; break;
                        case "lan": Lan = v == 1; break;
                        case "mode": Mode = Clamp(v, 0, 2); break;
                        case "palette": Palette = Clamp(v, 0, Pals.Length - 1); break;
                        case "brightness": Bright = Clamp(v, -30, 30); break;
                        case "contrast": Contrast = Clamp(v, -10, 10); break;
                        case "interval": Interval = Clamp(v, 0, 10000); break;
                        case "split": Split = Clamp(v, 8, 92) / 100f; break;
                        case "rf": ShowRf = v == 1; break;
                    }
                }
            }
            catch (Exception) { }            // zůstanou výchozí hodnoty
        }

        private void SaveConfig()
        {
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(IniPath));
                File.WriteAllLines(IniPath, new[]
                {
                    "port=" + UdpPort, "lan=" + (Lan ? 1 : 0), "mode=" + Mode, "palette=" + Palette,
                    "brightness=" + Bright, "contrast=" + Contrast, "interval=" + Interval,
                    "split=" + (int)Math.Round(Split * 100), "rf=" + (ShowRf ? 1 : 0)
                });
            }
            catch (Exception) { }
        }

        public void Close()
        {
            try { _timer.Stop(); _timer.Dispose(); } catch (Exception) { }
            StopUdp();
        }

        private sealed class WfPanel : Panel
        {
            public WfPanel()
            {
                SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint
                    | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
            }
        }
    }
}
