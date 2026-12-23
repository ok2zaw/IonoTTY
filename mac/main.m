/* main.m — IonoTTY for macOS: the Cocoa window around mac/engine.c.
 *
 * Sound card (Core Audio through miniaudio) or TCI → decoders A, B and C
 * (DeepRTTY) → three panes, a spectrum with waterfall and the XY scope.
 * The decoded text can go to DXLog's "Ext RTTY decoder" window over UDP
 * (DXLog on a Windows PC or VM). MMTTY's remote interface is Windows-only,
 * so there is none here.
 *
 * GPL-3.0-or-later. */
#import <Cocoa/Cocoa.h>
#include "engine.h"
#include "scope.h"
#include "../core/words.h"
#include "../core/cty.h"
#include "../core/deeplex.h"
#include "../win/tci.h"
#include "../win/dxlog.h"

#define APP_VERSION "1.2.3"
#define NPANE 3


/* ---- settings (NSUserDefaults) ------------------------------------------------ */

typedef struct {
  int    rx_in;                 /* 0 sound card, 1 TCI */
  char   device[256];
  int    source;                /* 0 mono, 1 left, 2 right, 3 STEREO RX */
  char   tci_host[128];
  int    tci_port;
  double mark;
  int    shift_i, baud_i;       /* indexes into g_shifts / g_bauds */
  int    afc, rev, uos;
  int    mark_preset;           /* HAM: 915, 1275, 1615, 2125 */
  int    wf, span, agc, theme, wf_pal, spec_dir, rf_scale, click_tune;
  int    show_ctl, show_spec;
  int    dec_on[NPANE];
  int    fsize[NPANE];
  int    conf_col;
  int    deep_mode, deep_lex;
  int    low_cut;               /* the input cut below this many Hz; 0 off */
  int    scp_on;
  int    to_app;                /* which pane goes to DXLog: 0 A, 1 B, 2 C */
  int    dxl_on, dxl_port;
  char   dxl_host[64];
  int    dxp_on[NPANE], dxp_port[NPANE];
  int    db_lotw, db_lotw_days;
  int    topmost;
} MacSettings;

static const double g_shifts[] = { 170, 200, 425, 850 };
static const double g_bauds[] = { 45.45, 50, 75, 100 };
static const int    g_spans[] = { 0, 1000, 600, 400, 250 };

static MacSettings S;

static int dget_i(NSString *k, int def) {
  id v = [[NSUserDefaults standardUserDefaults] objectForKey:k];
  return v ? (int)[v integerValue] : def;
}
static double dget_d(NSString *k, double def) {
  id v = [[NSUserDefaults standardUserDefaults] objectForKey:k];
  return v ? [v doubleValue] : def;
}
static void dget_s(NSString *k, const char *def, char *out, size_t cap) {
  NSString *v = [[NSUserDefaults standardUserDefaults] stringForKey:k];
  snprintf(out, cap, "%s", v ? v.UTF8String : def);
}
static void dset_i(NSString *k, int v) { [[NSUserDefaults standardUserDefaults] setInteger:v forKey:k]; }
static void dset_d(NSString *k, double v) { [[NSUserDefaults standardUserDefaults] setDouble:v forKey:k]; }
static void dset_s(NSString *k, const char *v) { [[NSUserDefaults standardUserDefaults] setObject:@(v) forKey:k]; }

static void settings_load(void) {
  S.rx_in = dget_i(@"rx_in", 0);
  dget_s(@"device", "", S.device, sizeof S.device);
  S.source = dget_i(@"source", 0);
  dget_s(@"tci_host", "localhost", S.tci_host, sizeof S.tci_host);
  S.tci_port = dget_i(@"tci_port", 40001);
  S.mark = dget_d(@"mark", 2125);
  S.shift_i = dget_i(@"shift_i", 0);
  S.baud_i = dget_i(@"baud_i", 0);
  S.afc = dget_i(@"afc", 1);
  S.rev = dget_i(@"rev", 0);
  S.uos = dget_i(@"uos", 1);
  S.mark_preset = dget_i(@"mark_preset", 2125);
  S.wf = dget_i(@"waterfall", 1);
  S.span = dget_i(@"span", 0);
  S.agc = dget_i(@"spectrum_agc", 1);
  S.theme = dget_i(@"ui_theme", 1);
  S.wf_pal = dget_i(@"wf_palette", 0);
  S.spec_dir = dget_i(@"spectrum_dir", 0);
  S.rf_scale = dget_i(@"rf_scale", 1);
  S.click_tune = dget_i(@"click_tune", 1);
  S.show_ctl = dget_i(@"show_controls", 1);
  S.show_spec = dget_i(@"show_spectrum", 1);
  S.dec_on[0] = dget_i(@"pane_a", 1);
  S.dec_on[1] = dget_i(@"pane_b", 1);
  S.dec_on[2] = dget_i(@"pane_c", 1);
  S.fsize[0] = dget_i(@"font_a", 13);
  S.fsize[1] = dget_i(@"font_b", 13);
  S.fsize[2] = dget_i(@"font_c", 13);
  S.conf_col = dget_i(@"confidence_colours", 1);
  S.deep_mode = dget_i(@"decoder_c_mode", 0);
  S.deep_lex = dget_i(@"decoder_c_lex", 1);
  S.low_cut = dget_i(@"low_cut", 300);
  if (S.low_cut < 0 || S.low_cut > 1000) S.low_cut = 300;
  S.scp_on = dget_i(@"scp", 1);
  S.to_app = dget_i(@"logger_decoder", 2);
  S.dxl_on = dget_i(@"dxlog_udp", 0);
  S.dxl_port = dget_i(@"dxlog_udp_port", 52060);
  dget_s(@"dxlog_udp_host", "127.0.0.1", S.dxl_host, sizeof S.dxl_host);
  static const int def[3] = { 52062, 52063, 52061 };
  NSString *on[3] = { @"udp_a", @"udp_b", @"udp_c" }, *po[3] = { @"udp_a_port", @"udp_b_port", @"udp_c_port" };
  for (int k = 0; k < 3; k++) { S.dxp_on[k] = dget_i(on[k], 0); S.dxp_port[k] = dget_i(po[k], def[k]); }
  S.db_lotw = dget_i(@"db_lotw", 0);
  S.db_lotw_days = dget_i(@"db_lotw_days", 730);
  S.topmost = dget_i(@"always_on_top", 0);
  if (S.shift_i < 0 || S.shift_i > 3) S.shift_i = 0;
  if (S.baud_i < 0 || S.baud_i > 3) S.baud_i = 0;
  if (S.source < 0 || S.source > 3) S.source = 0;
  if (S.to_app < 0 || S.to_app > 2) S.to_app = 2;
  for (int k = 0; k < 3; k++) if (S.fsize[k] < 8 || S.fsize[k] > 40) S.fsize[k] = 13;
}

static void settings_save(void) {
  dset_i(@"rx_in", S.rx_in); dset_s(@"device", S.device); dset_i(@"source", S.source);
  dset_s(@"tci_host", S.tci_host); dset_i(@"tci_port", S.tci_port);
  dset_d(@"mark", S.mark); dset_i(@"shift_i", S.shift_i); dset_i(@"baud_i", S.baud_i);
  dset_i(@"afc", S.afc); dset_i(@"rev", S.rev); dset_i(@"uos", S.uos);
  dset_i(@"mark_preset", S.mark_preset);
  dset_i(@"waterfall", S.wf); dset_i(@"span", S.span); dset_i(@"spectrum_agc", S.agc);
  dset_i(@"ui_theme", S.theme); dset_i(@"wf_palette", S.wf_pal); dset_i(@"spectrum_dir", S.spec_dir);
  dset_i(@"rf_scale", S.rf_scale); dset_i(@"click_tune", S.click_tune);
  dset_i(@"show_controls", S.show_ctl); dset_i(@"show_spectrum", S.show_spec);
  dset_i(@"pane_a", S.dec_on[0]); dset_i(@"pane_b", S.dec_on[1]); dset_i(@"pane_c", S.dec_on[2]);
  dset_i(@"font_a", S.fsize[0]); dset_i(@"font_b", S.fsize[1]); dset_i(@"font_c", S.fsize[2]);
  dset_i(@"confidence_colours", S.conf_col);
  dset_i(@"decoder_c_mode", S.deep_mode); dset_i(@"decoder_c_lex", S.deep_lex);
  dset_i(@"low_cut", S.low_cut);
  dset_i(@"scp", S.scp_on); dset_i(@"logger_decoder", S.to_app);
  dset_i(@"dxlog_udp", S.dxl_on); dset_i(@"dxlog_udp_port", S.dxl_port); dset_s(@"dxlog_udp_host", S.dxl_host);
  NSString *on[3] = { @"udp_a", @"udp_b", @"udp_c" }, *po[3] = { @"udp_a_port", @"udp_b_port", @"udp_c_port" };
  for (int k = 0; k < 3; k++) { dset_i(on[k], S.dxp_on[k]); dset_i(po[k], S.dxp_port[k]); }
  dset_i(@"db_lotw", S.db_lotw); dset_i(@"db_lotw_days", S.db_lotw_days);
  dset_i(@"always_on_top", S.topmost);
}

static double cur_shift(void) { return g_shifts[S.shift_i]; }
static double cur_baud(void) { return g_bauds[S.baud_i]; }

/* ---- shared state ------------------------------------------------------------------ */

static EngPoll   *g_poll;
static ScopeCfg   g_sc;
static Scp       *g_scp;
static Cty       *g_cty;
static DeepLex   *g_lex;
static Words     *g_words[NPANE];
static Dxl       *g_dxl, *g_dxp[NPANE];
static int        g_level;
static RttyStatus g_st;
static int        g_deep_state = -1;
static NSString  *g_db_msg = @"";
static NSString  *g_wav;          /* --wav: play this file */
static NSString  *g_snapshot;     /* --snapshot out.png: a picture of the window, then quit */
static double     g_snapshot_after = 15;

static NSString *support_dir(void) {
  NSArray *a = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
  NSString *d = [a.firstObject stringByAppendingPathComponent:@"IonoTTY"];
  [[NSFileManager defaultManager] createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
  return d;
}

static void apply_params(void) {
  EngParams p;
  eng_get_params(&p);
  p.mark = S.mark;
  p.space = S.mark + cur_shift();
  p.baud = cur_baud();
  p.afc = S.afc; p.rev = S.rev; p.uos = S.uos;
  p.source = S.source;
  p.deep_on = S.dec_on[2];
  p.deep_mode = S.deep_mode;
  p.deep_lex = S.deep_lex;
  p.low_cut = S.low_cut;
  p.span = S.span;
  eng_set_params(&p);
}

static void scope_cfg(void) {
  g_sc.mark = S.mark;
  g_sc.space = S.mark + cur_shift();
  g_sc.baud = cur_baud();
  g_sc.span = S.span;
  g_sc.agc = S.agc;
  g_sc.mirrored = S.spec_dir == 2 || (S.spec_dir == 0 && eng_tci_lsb());
  g_sc.wf = S.wf;
  g_sc.theme = S.theme;
  g_sc.wf_pal = S.wf_pal;
  g_sc.rf_row = S.rf_scale && eng_tci_vfo() > 0;
  g_sc.null_on = 0;
}

/* plat.h: TCI events come here from the network thread */
@class AppDelegate;
static AppDelegate *g_app;
int plat_post(HWND h, UINT msg, WPARAM w, LPARAM l) {
  (void)h; (void)msg;
  dispatch_async(dispatch_get_main_queue(), ^{ eng_tci_event((unsigned)w, (long)l); });
  return 1;
}

static NSColor *rgb(uint32_t c) {
  return [NSColor colorWithSRGBRed:((c >> 16) & 255) / 255.0 green:((c >> 8) & 255) / 255.0 blue:(c & 255) / 255.0 alpha:1];
}

/* ---- pixel views ------------------------------------------------------------------ */

static CGImageRef image_from(uint32_t *px, int w, int h) {
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef ctx = CGBitmapContextCreate(px, (size_t)w, (size_t)h, 8, (size_t)w * 4, cs,
                                           kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
  CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
  if (ctx) CGContextRelease(ctx);
  CGColorSpaceRelease(cs);
  return img;
}

@interface SpecView : NSView {
  uint32_t *_px;
  int _pw, _ph;
}
@property (copy) void (^onTune)(double hz);
@end

@implementation SpecView
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)dealloc { free(_px); }
- (void)drawRect:(NSRect)dirty {
  const NSRect b = self.bounds;
  const double s = self.window ? self.window.backingScaleFactor : 2.0;
  const int w = (int)(b.size.width * s), h = (int)(b.size.height * s);
  if (w <= 0 || h <= 0) return;
  if (w != _pw || h != _ph) { free(_px); _px = malloc((size_t)w * h * 4); _pw = w; _ph = h; }
  if (!_px) return;
  scope_render_spec(&g_sc, _px, w, h, s);
  CGImageRef img = image_from(_px, w, h);
  if (img) {
    CGContextRef cg = [NSGraphicsContext currentContext].CGContext;
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, 0, b.size.height);
    CGContextScaleCTM(cg, 1, -1);
    CGContextDrawImage(cg, CGRectMake(0, 0, b.size.width, b.size.height), img);
    CGContextRestoreGState(cg);
    CGImageRelease(img);
  }
  /* labels */
  const double W = b.size.width;
  const double sh = S.wf ? SCOPE_SPEC_TOP : b.size.height;
  NSFont *f = [NSFont monospacedDigitSystemFontOfSize:10 weight:NSFontWeightRegular];
  NSDictionary *al = @{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(scope_col_flab(&g_sc)) };
  NSDictionary *ar = @{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(scope_col_frf(&g_sc)) };
  NSDictionary *ad = @{ NSFontAttributeName: f, NSForegroundColorAttributeName: rgb(scope_col_dbl(&g_sc)) };
  NSDictionary *am = @{ NSFontAttributeName: [NSFont boldSystemFontOfSize:10], NSForegroundColorAttributeName: rgb(scope_col_mark(&g_sc)) };
  const int step = scope_grid_step(&g_sc);
  const double f0 = scope_view_f0(&g_sc), bw = scope_view_bw(&g_sc);
  const int rfrow = g_sc.rf_row;
  for (int fq = ((int)f0 / step + 1) * step; fq < f0 + bw; fq += step) {
    const double x = scope_hz2x(&g_sc, fq, W);
    [[NSString stringWithFormat:@"%d", fq] drawAtPoint:NSMakePoint(x + 2, sh - (rfrow ? 29 : 15)) withAttributes:al];
    if (rfrow) {
      const double rf = (double)eng_tci_vfo() + (eng_tci_lsb() ? -fq : fq);
      [[NSString stringWithFormat:@"%.3f", rf / 1000.0] drawAtPoint:NSMakePoint(x + 2, sh - 15) withAttributes:ar];
    }
  }
  double dbd; int nd;
  scope_scale(&dbd, &nd);
  const double top = 4, bot = scope_plot_bottom(&g_sc, sh);
  for (int k = 1; k < nd; k++) {
    if (S.wf && k % 2) continue;
    const double y = bot - k / (double)nd * (bot - top);
    [[NSString stringWithFormat:@"%g dB", k * dbd] drawAtPoint:NSMakePoint(2, y - 13) withAttributes:ad];
  }
  NSString *corner = [NSString stringWithFormat:@"%@%@%g dB/div", g_sc.mirrored ? @"LSB mirrored · " : @"",
                      S.agc ? @"AGC " : @"", dbd];
  const NSSize cs = [corner sizeWithAttributes:ad];
  [corner drawAtPoint:NSMakePoint(W - cs.width - 4, 1) withAttributes:ad];
  [@"M" drawAtPoint:NSMakePoint(scope_hz2x(&g_sc, g_sc.mark, W) + 3, 0) withAttributes:am];
  [@"S" drawAtPoint:NSMakePoint(scope_hz2x(&g_sc, g_sc.space, W) + 3, 0) withAttributes:am];
}
- (void)mouseDown:(NSEvent *)e {
  if (!S.click_tune || !self.onTune) return;
  const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
  self.onTune(scope_x2hz(&g_sc, p.x, self.bounds.size.width));
}
@end

@interface XYView : NSView {
  uint32_t *_px;
  int _pw, _ph;
}
@end
@implementation XYView
- (BOOL)isFlipped { return YES; }
- (void)dealloc { free(_px); }
- (void)drawRect:(NSRect)dirty {
  const NSRect b = self.bounds;
  /* the phosphor at 1 px per point: its look does not depend on the screen */
  const int w = (int)b.size.width, h = (int)b.size.height;
  if (w <= 0 || h <= 0) return;
  if (w != _pw || h != _ph) { free(_px); _px = malloc((size_t)w * h * 4); _pw = w; _ph = h; }
  if (!_px) return;
  scope_render_xy(_px, w, h);
  CGImageRef img = image_from(_px, w, h);
  if (img) {
    CGContextRef cg = [NSGraphicsContext currentContext].CGContext;
    CGContextSaveGState(cg);
    CGContextSetInterpolationQuality(cg, kCGInterpolationHigh);
    CGContextTranslateCTM(cg, 0, b.size.height);
    CGContextScaleCTM(cg, 1, -1);
    CGContextDrawImage(cg, CGRectMake(0, 0, w, h), img);
    CGContextRestoreGState(cg);
    CGImageRelease(img);
  }
  NSDictionary *a = @{ NSFontAttributeName: [NSFont systemFontOfSize:10],
                       NSForegroundColorAttributeName: [NSColor colorWithSRGBRed:90 / 255.0 green:140 / 255.0 blue:110 / 255.0 alpha:1] };
  [@"XY" drawAtPoint:NSMakePoint(3, 1) withAttributes:a];
  [@"M" drawAtPoint:NSMakePoint(w - 12, h / 2.0 - 15) withAttributes:a];
  [@"S" drawAtPoint:NSMakePoint(w / 2.0 + 3, 1) withAttributes:a];
}
@end

@interface LevelView : NSView
@end
@implementation LevelView
- (void)drawRect:(NSRect)dirty {
  const NSRect b = self.bounds;
  [[NSColor colorWithWhite:0.5 alpha:0.25] setFill];
  NSRectFill(b);
  NSRect r = b;
  r.size.width = b.size.width * g_level / 1024.0;
  [(g_st.sq_open ? [NSColor colorWithSRGBRed:80 / 255.0 green:200 / 255.0 blue:120 / 255.0 alpha:1]
                 : [NSColor colorWithSRGBRed:200 / 255.0 green:160 / 255.0 blue:60 / 255.0 alpha:1]) setFill];
  NSRectFill(r);
}
@end

/* ---- a decoder pane ------------------------------------------------------------------ */

@interface PaneText : NSTextView
@property (copy) void (^onPick)(NSString *word);
@end
@implementation PaneText
- (void)mouseDown:(NSEvent *)e {
  [super mouseDown:e];
  if (e.clickCount == 2 && self.onPick) {
    NSRange r = self.selectedRange;
    if (r.length) self.onPick([self.string substringWithRange:r]);
  }
}
@end

@interface Pane : NSObject
@property (strong) NSView *box;
@property (strong) NSTextField *label;
@property (strong) NSScrollView *scroll;
@property (strong) PaneText *text;
@property (strong) NSButton *pause;
@property int k;
@property BOOL paused;
@property (strong) NSMutableAttributedString *held;
@property BOOL lastCR;
@end
@implementation Pane
@end

static NSColor *conf_color(int conf) {
  if (!S.conf_col || conf >= 150) return [NSColor textColor];
  if (conf >= 70) return [NSColor colorWithSRGBRed:0.80 green:0.52 blue:0.0 alpha:1];
  if (conf >= 25) return [NSColor colorWithSRGBRed:0.86 green:0.20 blue:0.15 alpha:1];
  return [NSColor colorWithWhite:0.55 alpha:1];
}

/* ---- the application -------------------------------------------------------------- */

@interface MainView : NSView
@property (copy) void (^onLayout)(void);
@end
@implementation MainView
- (BOOL)isFlipped { return YES; }
- (void)resizeSubviewsWithOldSize:(NSSize)old { if (self.onLayout) self.onLayout(); }
@end

@interface AppDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTextFieldDelegate>
@property (strong) NSWindow *win;
@property (strong) MainView *main;
@property (strong) NSView *ctl;
@property (strong) SpecView *spec;
@property (strong) XYView *xy;
@property (strong) LevelView *level;
@property (strong) NSSplitView *split;
@property (strong) NSTextField *status;
@property (strong) NSMutableArray<Pane *> *panes;
@property (strong) NSTextField *markField;
@property (strong) NSPopUpButton *shiftPop, *baudPop, *spanPop;
@property (strong) NSButton *revBtn, *afcBtn, *uosBtn, *wfBtn, *hamBtn;
@property (strong) NSTimer *timer;
@property (strong) NSWindow *setWin;
@property (strong) NSMutableDictionary *setCtl;
@property (strong) NSWindow *logWin;
@property (strong) NSTextView *logText;
@property unsigned logSerial;
@property (strong) NSString *inputMsg;
@end

@implementation AppDelegate

- (NSButton *)check:(NSString *)t action:(SEL)a {
  NSButton *b = [NSButton checkboxWithTitle:t target:self action:a];
  b.controlSize = NSControlSizeSmall;
  b.font = [NSFont systemFontOfSize:11];
  [b sizeToFit];
  return b;
}
- (NSTextField *)label:(NSString *)t {
  NSTextField *l = [NSTextField labelWithString:t];
  l.font = [NSFont systemFontOfSize:11];
  l.textColor = [NSColor secondaryLabelColor];
  [l sizeToFit];
  return l;
}
- (NSPopUpButton *)popup:(NSArray<NSString *> *)items action:(SEL)a {
  NSPopUpButton *p = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
  p.controlSize = NSControlSizeSmall;
  p.font = [NSFont systemFontOfSize:11];
  [p addItemsWithTitles:items];
  p.target = self;
  p.action = a;
  [p sizeToFit];
  return p;
}

/* the controls bar: HAM, Mark, Shift, Baud, Rev, AFC, UOS, Span, Waterfall, Clear */
- (void)buildControls {
  self.ctl = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 1000, 30)];
  NSMutableArray *v = [NSMutableArray array];
  self.hamBtn = [NSButton buttonWithTitle:@"HAM" target:self action:@selector(doHam:)];
  self.hamBtn.controlSize = NSControlSizeSmall;
  self.hamBtn.font = [NSFont boldSystemFontOfSize:11];
  self.hamBtn.toolTip = @"Mark on the preset, 170 Hz shift, 45.45 Bd";
  [self.hamBtn sizeToFit];
  [v addObject:self.hamBtn];
  [v addObject:[self label:@"Mark"]];
  self.markField = [NSTextField textFieldWithString:@"2125"];
  self.markField.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
  self.markField.controlSize = NSControlSizeSmall;
  self.markField.frame = NSMakeRect(0, 0, 54, 20);
  self.markField.delegate = self;
  self.markField.target = self;
  self.markField.action = @selector(markEntered:);
  [v addObject:self.markField];
  [v addObject:[self label:@"Shift"]];
  self.shiftPop = [self popup:@[ @"170", @"200", @"425", @"850" ] action:@selector(shiftChanged:)];
  [v addObject:self.shiftPop];
  [v addObject:[self label:@"Baud"]];
  self.baudPop = [self popup:@[ @"45.45", @"50", @"75", @"100" ] action:@selector(baudChanged:)];
  [v addObject:self.baudPop];
  self.revBtn = [self check:@"Rev" action:@selector(toggleRev:)];
  self.afcBtn = [self check:@"AFC" action:@selector(toggleAfc:)];
  self.uosBtn = [self check:@"UOS" action:@selector(toggleUos:)];
  [v addObjectsFromArray:@[ self.revBtn, self.afcBtn, self.uosBtn ]];
  [v addObject:[self label:@"Span"]];
  self.spanPop = [self popup:@[ @"0–3 kHz", @"1000 Hz", @"600 Hz", @"400 Hz", @"250 Hz" ] action:@selector(spanChanged:)];
  [v addObject:self.spanPop];
  self.wfBtn = [self check:@"Waterfall" action:@selector(toggleWf:)];
  [v addObject:self.wfBtn];
  NSButton *clr = [NSButton buttonWithTitle:@"Clear" target:self action:@selector(clearAll:)];
  clr.controlSize = NSControlSizeSmall;
  clr.font = [NSFont systemFontOfSize:11];
  [clr sizeToFit];
  [v addObject:clr];
  CGFloat x = 8;
  for (NSView *c in v) {
    NSRect f = c.frame;
    if (f.size.height < 18) f.size.height = 18;
    f.origin.x = x;
    f.origin.y = (30 - f.size.height) / 2;
    c.frame = f;
    [self.ctl addSubview:c];
    x += f.size.width + ([c isKindOfClass:[NSTextField class]] && !((NSTextField *)c).editable ? 3 : 10);
  }
}

- (Pane *)makePane:(int)k {
  Pane *p = [Pane new];
  p.k = k;
  p.held = [NSMutableAttributedString new];
  p.box = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 600, 120)];
  p.label = [NSTextField labelWithString:@""];
  p.label.font = [NSFont boldSystemFontOfSize:11];
  p.label.textColor = [NSColor secondaryLabelColor];
  p.scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 18, 600, 100)];
  p.scroll.hasVerticalScroller = YES;
  p.scroll.borderType = NSBezelBorder;
  p.scroll.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  p.text = [[PaneText alloc] initWithFrame:p.scroll.contentView.bounds];
  p.text.editable = NO;
  p.text.selectable = YES;
  p.text.richText = YES;
  p.text.autoresizingMask = NSViewWidthSizable;
  p.text.textContainerInset = NSMakeSize(4, 4);
  p.text.font = [NSFont monospacedSystemFontOfSize:S.fsize[k] weight:NSFontWeightRegular];
  __weak AppDelegate *ws = self;
  p.text.onPick = ^(NSString *w) { [ws pickCall:w]; };
  p.scroll.documentView = p.text;
  p.pause = [NSButton buttonWithTitle:@"Pause" target:self action:@selector(togglePause:)];
  p.pause.controlSize = NSControlSizeMini;
  p.pause.font = [NSFont systemFontOfSize:10];
  p.pause.tag = k;
  [p.pause sizeToFit];
  [p.box addSubview:p.label];
  [p.box addSubview:p.pause];
  [p.box addSubview:p.scroll];
  return p;
}

- (void)layoutPane:(Pane *)p {
  const NSRect b = p.box.bounds;
  p.label.frame = NSMakeRect(4, b.size.height - 17, b.size.width - 80, 16);
  NSRect pf = p.pause.frame;
  pf.origin = NSMakePoint(b.size.width - pf.size.width - 2, b.size.height - pf.size.height);
  p.pause.frame = pf;
  p.scroll.frame = NSMakeRect(0, 0, b.size.width, b.size.height - 19);
}

- (void)tile {
  const NSRect b = self.main.bounds;
  CGFloat y = 0;
  const CGFloat W = b.size.width;
  self.ctl.hidden = !S.show_ctl;
  if (S.show_ctl) { self.ctl.frame = NSMakeRect(0, 0, W, 30); y = 30; }
  const CGFloat statusH = 22;
  self.spec.hidden = self.xy.hidden = !S.show_spec;
  if (S.show_spec) {
    const CGFloat sh = S.wf ? 240 : 110, xw = sh > 150 ? 150 : sh;
    self.spec.frame = NSMakeRect(4, y + 2, W - xw - 12, sh);
    self.xy.frame = NSMakeRect(W - xw - 4, y + 2 + (S.wf ? (sh - xw) / 2 : 0), xw, S.wf ? xw : sh);
    y += sh + 4;
  }
  self.level.frame = NSMakeRect(4, y, W - 8, 5);
  y += 8;
  self.split.frame = NSMakeRect(4, y, W - 8, b.size.height - y - statusH);
  self.status.frame = NSMakeRect(6, b.size.height - statusH + 3, W - 12, 16);
  for (Pane *p in self.panes) [self layoutPane:p];
}

- (void)rebuildSplit {
  for (NSView *v in [self.split.subviews copy]) [v removeFromSuperview];
  for (Pane *p in self.panes)
    if (S.dec_on[p.k]) [self.split addSubview:p.box];
  [self.split adjustSubviews];
  for (Pane *p in self.panes) [self layoutPane:p];
}

- (void)syncControls {
  self.markField.stringValue = [NSString stringWithFormat:@"%.0f", S.mark];
  [self.shiftPop selectItemAtIndex:S.shift_i];
  [self.baudPop selectItemAtIndex:S.baud_i];
  int si = 0;
  for (int i = 0; i < 5; i++) if (g_spans[i] == S.span) si = i;
  [self.spanPop selectItemAtIndex:si];
  self.revBtn.state = S.rev ? NSControlStateValueOn : NSControlStateValueOff;
  self.afcBtn.state = S.afc ? NSControlStateValueOn : NSControlStateValueOff;
  self.uosBtn.state = S.uos ? NSControlStateValueOn : NSControlStateValueOff;
  self.wfBtn.state = S.wf ? NSControlStateValueOn : NSControlStateValueOff;
  self.win.level = S.topmost ? NSFloatingWindowLevel : NSNormalWindowLevel;
  self.win.appearance = nil;
}

- (void)paramsChanged {
  settings_save();
  apply_params();
  [self syncControls];
  [self updateLabels];
}

- (void)updateLabels {
  static NSString *names[3] = { @"A: likelihood slicer (strong in noise)", @"B: ATC slicer (flutter, multipath)", @"" };
  for (Pane *p in self.panes) {
    NSString *t = names[p.k];
    if (p.k == 2)
      t = g_deep_state == 2 ? @"C: DeepRTTY reads 45.45 Bd / 170 Hz only"
        : g_deep_state == 3 ? @"C: DeepRTTY not available"
        : S.deep_mode ? @"C: DeepRTTY (neural, ~4 s late)" : @"C: DeepRTTY (neural, ~1 s late)";
    if (S.dxl_on && p.k == S.to_app) t = [t stringByAppendingString:@"   → DXLog"];
    p.label.stringValue = t;
  }
}

/* ---- actions ---- */
- (void)markEntered:(id)sender {
  const double m = self.markField.doubleValue;
  if (m >= 300 && m <= 3500) { S.mark = m; [self paramsChanged]; }
  else [self syncControls];
}
- (void)controlTextDidEndEditing:(NSNotification *)n { [self markEntered:nil]; }
- (void)shiftChanged:(id)s { S.shift_i = (int)self.shiftPop.indexOfSelectedItem; [self paramsChanged]; }
- (void)baudChanged:(id)s { S.baud_i = (int)self.baudPop.indexOfSelectedItem; [self paramsChanged]; }
- (void)spanChanged:(id)s { S.span = g_spans[self.spanPop.indexOfSelectedItem]; [self paramsChanged]; }
- (void)toggleRev:(id)s { S.rev = !S.rev; [self paramsChanged]; }
- (void)toggleAfc:(id)s { S.afc = !S.afc; [self paramsChanged]; }
- (void)toggleUos:(id)s { S.uos = !S.uos; [self paramsChanged]; }
- (void)toggleWf:(id)s { S.wf = !S.wf; scope_wf_clear(); settings_save(); [self syncControls]; [self tile]; }
- (void)doHam:(id)s { S.mark = S.mark_preset; S.shift_i = 0; S.baud_i = 0; [self paramsChanged]; }
- (void)tuneTo:(double)hz {
  /* the click puts the pair's centre there */
  double m = round(hz - cur_shift() / 2);
  if (m < 300) m = 300;
  if (m > 3500) m = 3500;
  S.mark = m;
  [self paramsChanged];
}
- (void)clearAll:(id)s {
  for (Pane *p in self.panes) { [p.text.textStorage setAttributedString:[NSAttributedString new]]; [p.held setAttributedString:[NSAttributedString new]]; }
  if (g_dxl) dxl_cmd(g_dxl, "CLR", "");
}
- (void)togglePause:(NSButton *)b {
  Pane *p = self.panes[b.tag];
  p.paused = !p.paused;
  b.title = p.paused ? @"Play" : @"Pause";
  if (!p.paused && p.held.length) {
    [self appendTo:p text:p.held];
    [p.held setAttributedString:[NSAttributedString new]];
  }
}
- (void)pickCall:(NSString *)w {
  NSString *c = [[w stringByTrimmingCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" ()\r\n"]] uppercaseString];
  if (c.length < 3 || c.length > 12) return;
  [[NSPasteboard generalPasteboard] clearContents];
  [[NSPasteboard generalPasteboard] setString:c forType:NSPasteboardTypeString];
  if (g_dxl) dxl_cmd(g_dxl, "CALL", c.UTF8String);
  self.status.stringValue = [NSString stringWithFormat:@"%@ copied%@", c, g_dxl ? @" and sent to DXLog" : @""];
}

/* ---- text ---- */
- (void)appendTo:(Pane *)p text:(NSAttributedString *)t {
  NSTextStorage *ts = p.text.textStorage;
  NSScrollView *sv = p.scroll;
  const BOOL atEnd = NSMaxY(sv.contentView.documentVisibleRect) >= NSMaxY(p.text.bounds) - 20;
  [ts beginEditing];
  [ts appendAttributedString:t];
  if (ts.length > 60000) [ts deleteCharactersInRange:NSMakeRange(0, ts.length - 40000)];
  [ts endEditing];
  if (atEnd) [p.text scrollRangeToVisible:NSMakeRange(ts.length, 0)];
}

- (void)put:(Pane *)p chars:(NSString *)s color:(NSColor *)col into:(NSMutableAttributedString *)out {
  NSFont *f = [NSFont monospacedSystemFontOfSize:S.fsize[p.k] weight:NSFontWeightRegular];
  [out appendAttributedString:[[NSAttributedString alloc] initWithString:s
                                                              attributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: col }]];
}

- (void)loggerChar:(int)c { if (g_dxl) dxl_char(g_dxl, c); }

- (void)tick:(NSTimer *)t {
  eng_poll(g_poll);
  g_st = g_poll->st;
  g_level = eng_level(&g_st);
  scope_cfg();
  scope_feed(&g_sc, g_poll);
  if (g_deep_state != g_poll->deep_state) { g_deep_state = g_poll->deep_state; [self updateLabels]; }
  for (Pane *p in self.panes) {
    const int k = p.k, n = g_poll->n[k];
    if (!n) continue;
    NSMutableAttributedString *out = [NSMutableAttributedString new];
    for (int i = 0; i < n; i++) {
      const RttyChar *rc = &g_poll->text[k][i];
      const unsigned char c = (unsigned char)rc->c;
      char sg[32], why;
      if (g_words[k] && words_feed(g_words[k], rc, sg, sizeof sg, &why) && S.scp_on)
        [self put:p chars:[NSString stringWithFormat:@" (%s)", sg] color:[NSColor systemBlueColor] into:out];
      if (g_dxp[k]) dxl_char(g_dxp[k], c);
      if (k == S.to_app) [self loggerChar:c];
      if (c == '\r') { [self put:p chars:@"\n" color:[NSColor textColor] into:out]; p.lastCR = YES; continue; }
      if (c == '\n') { if (!p.lastCR) [self put:p chars:@"\n" color:[NSColor textColor] into:out]; p.lastCR = NO; continue; }
      p.lastCR = NO;
      if (c >= 32 && c < 127) [self put:p chars:[NSString stringWithFormat:@"%c", c] color:conf_color(rc->conf) into:out];
    }
    if (!out.length) continue;
    if (p.paused) [p.held appendAttributedString:out];
    else [self appendTo:p text:out];
  }
  if (!self.spec.hidden) [self.spec setNeedsDisplay:YES];
  if (!self.xy.hidden) [self.xy setNeedsDisplay:YES];
  [self.level setNeedsDisplay:YES];
  [self updateStatus];
  [self logRefresh];
}

- (void)updateStatus {
  NSString *in;
  if (g_wav) in = [NSString stringWithFormat:@"WAV %@%@", g_wav.lastPathComponent, eng_wav_done() ? @" (end)" : @""];
  else if (S.rx_in == 1) {
    const char *srv = eng_tci_server();
    in = eng_tci_up() ? [NSString stringWithFormat:@"TCI %s:%d%@%s", S.tci_host, S.tci_port, srv && *srv ? @" · " : @"", srv ? srv : ""]
                      : [NSString stringWithFormat:@"TCI %s:%d connecting…", S.tci_host, S.tci_port];
    if (eng_tci_vfo() > 0) in = [in stringByAppendingFormat:@" · VFO %.3f kHz%@", eng_tci_vfo() / 1000.0, eng_tci_lsb() ? @" LSB" : @""];
  } else in = [NSString stringWithFormat:@"Sound card: %s", S.device[0] ? S.device : "default input"];
  const char *err = eng_error();
  NSString *s = [NSString stringWithFormat:@"%@   ·   %@   ·   %@%@%@",
                 in, g_st.acquired ? [NSString stringWithFormat:@"SNR %.0f dB, AFC %+.0f Hz", g_st.snr_db, g_st.centre_hz] : @"no signal",
                 g_db_msg, err && *err && !g_wav ? @"   ·   " : @"", err && *err && !g_wav ? @(err) : @""];
  if (g_dxl) s = [s stringByAppendingFormat:@"   ·   DXLog %s:%d (%u sent)", S.dxl_host, S.dxl_port, dxl_sent(g_dxl)];
  self.status.stringValue = s;
}

/* ---- inputs and outputs ---- */
- (void)startInput {
  if (g_wav) { eng_start_wav(g_wav.fileSystemRepresentation, 1); return; }
  if (S.rx_in == 1) eng_start_tci(S.tci_host, S.tci_port, NULL, 0);
  else eng_start_device(S.device);
}

- (void)openOutputs {
  if (g_dxl) { dxl_stop(g_dxl); g_dxl = NULL; }
  for (int k = 0; k < 3; k++) if (g_dxp[k]) { dxl_stop(g_dxp[k]); g_dxp[k] = NULL; }
  if (S.dxl_on) g_dxl = dxl_start(S.dxl_host, S.dxl_port, "IonoTTY " APP_VERSION " (macOS)");
  static const char *nm[3] = { "A", "B", "C" };
  for (int k = 0; k < 3; k++)
    if (S.dxp_on[k]) {
      char hello[64];
      snprintf(hello, sizeof hello, "IonoTTY %s decoder %s", APP_VERSION, nm[k]);
      g_dxp[k] = dxl_start(S.dxl_host, S.dxp_port[k], hello);
    }
  [self updateLabels];
}

/* ---- callsign databases ---- */
- (void)dbReload {
  for (int i = 0; i < 2; i++) if (g_words[i]) { words_free(g_words[i]); g_words[i] = NULL; }
  if (g_scp) scp_free(g_scp);
  if (g_cty) cty_free(g_cty);
  g_scp = NULL; g_cty = NULL;
  NSString *d = support_dir();
  ScpBuild *b = scpb_new();
  int n_scp = scpb_add_scp(b, [d stringByAppendingPathComponent:@"MASTER.SCP"].fileSystemRepresentation), n_lotw = 0;
  if (S.db_lotw) {
    char since[16] = "";
    if (S.db_lotw_days > 0) {
      const time_t t = time(NULL) - (time_t)S.db_lotw_days * 86400;
      const struct tm *g = gmtime(&t);
      if (g) strftime(since, sizeof since, "%Y-%m-%d", g);
    }
    n_lotw = scpb_add_lotw(b, [d stringByAppendingPathComponent:@"lotw-user-activity.csv"].fileSystemRepresentation, since);
  }
  g_scp = scpb_finish(b);
  DeepLex *nl = deeplex_new(g_scp);
  eng_set_lexicon(nl);
  if (g_lex) deeplex_free(g_lex);
  g_lex = nl;
  g_cty = cty_load([d stringByAppendingPathComponent:@"cty.dat"].fileSystemRepresentation);
  WordsParams p = { 8.0, 6.0, 1, 0, 1, 4, 6.0, 2.0, 2.0 };
  g_words[0] = words_new(&p, g_scp);
  WordsParams pb = { 4.0, 3.0, 1, 0, 1, 4, 3.0, 1.0, 1.0 };
  g_words[1] = words_new(&pb, g_scp);
  for (int i = 0; i < 2; i++) words_set_cty(g_words[i], g_cty);
  (void)n_scp; (void)n_lotw;
  g_db_msg = g_scp ? [NSString stringWithFormat:@"%d calls%@", scp_count(g_scp), g_cty ? @" + cty.dat" : @""]
                   : @"no callsign list (Databases → Download)";
}

- (void)dbDownload:(id)sender {
  NSMutableArray *urls = [NSMutableArray arrayWithArray:@[ @"https://www.supercheckpartial.com/MASTER.SCP",
                                                           @"https://www.country-files.com/cty/cty.dat" ]];
  NSMutableArray *files = [NSMutableArray arrayWithArray:@[ @"MASTER.SCP", @"cty.dat" ]];
  if (S.db_lotw) { [urls addObject:@"https://lotw.arrl.org/lotw-user-activity.csv"]; [files addObject:@"lotw-user-activity.csv"]; }
  __block int left = (int)urls.count, ok = 0;
  g_db_msg = @"downloading callsign databases…";
  NSString *dir = support_dir();
  for (NSUInteger i = 0; i < urls.count; i++) {
    NSURL *u = [NSURL URLWithString:urls[i]];
    NSString *dest = [dir stringByAppendingPathComponent:files[i]];
    [[[NSURLSession sharedSession] downloadTaskWithURL:u completionHandler:^(NSURL *loc, NSURLResponse *r, NSError *e) {
      BOOL good = NO;
      if (!e && loc && [(NSHTTPURLResponse *)r statusCode] == 200) {
        NSString *tmp = [dest stringByAppendingString:@".part"];
        [[NSFileManager defaultManager] removeItemAtPath:tmp error:nil];
        if ([[NSFileManager defaultManager] moveItemAtURL:loc toURL:[NSURL fileURLWithPath:tmp] error:nil]) {
          [[NSFileManager defaultManager] removeItemAtPath:dest error:nil];
          good = [[NSFileManager defaultManager] moveItemAtPath:tmp toPath:dest error:nil];
        }
      }
      dispatch_async(dispatch_get_main_queue(), ^{
        if (good) ok++;
        if (--left == 0) {
          [self dbReload];
          if (ok < (int)urls.count) g_db_msg = [g_db_msg stringByAppendingFormat:@" (%d of %d downloads failed)", (int)urls.count - ok, (int)urls.count];
        }
      });
    }] resume];
  }
}

- (void)dbOfferIfOld {
  NSString *p = [support_dir() stringByAppendingPathComponent:@"MASTER.SCP"];
  NSDictionary *a = [[NSFileManager defaultManager] attributesOfItemAtPath:p error:nil];
  if (!a) { [self dbDownload:nil]; return; }       /* first start: fetch them */
  if (-[a.fileModificationDate timeIntervalSinceNow] > 30 * 86400) [self dbDownload:nil];
}

/* ---- menus ---- */
- (NSMenuItem *)item:(NSMenu *)m title:(NSString *)t action:(SEL)a key:(NSString *)k tag:(NSInteger)tag {
  NSMenuItem *i = [m addItemWithTitle:t action:a keyEquivalent:k ?: @""];
  i.target = self;
  i.tag = tag;
  return i;
}

- (void)buildMenus {
  NSMenu *bar = [NSMenu new];
  NSMenuItem *appItem = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *am = [[NSMenu alloc] initWithTitle:@"IonoTTY"];
  [self item:am title:@"About IonoTTY" action:@selector(about:) key:nil tag:0];
  [am addItem:[NSMenuItem separatorItem]];
  [self item:am title:@"Settings…" action:@selector(showSettings:) key:@"," tag:0];
  [am addItem:[NSMenuItem separatorItem]];
  [am addItemWithTitle:@"Hide IonoTTY" action:@selector(hide:) keyEquivalent:@"h"];
  [am addItemWithTitle:@"Quit IonoTTY" action:@selector(terminate:) keyEquivalent:@"q"];
  appItem.submenu = am;

  NSMenuItem *fi = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *fm = [[NSMenu alloc] initWithTitle:@"File"];
  [self item:fm title:@"Play WAV File…" action:@selector(openWav:) key:@"o" tag:0];
  [self item:fm title:@"Back to Live Input" action:@selector(liveInput:) key:@"l" tag:0];
  [fm addItem:[NSMenuItem separatorItem]];
  [fm addItemWithTitle:@"Close Window" action:@selector(performClose:) keyEquivalent:@"w"];
  fi.submenu = fm;

  NSMenuItem *ei = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *em = [[NSMenu alloc] initWithTitle:@"Edit"];
  [em addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
  [em addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
  [em addItem:[NSMenuItem separatorItem]];
  [self item:em title:@"Clear All Panes" action:@selector(clearAll:) key:@"k" tag:0];
  ei.submenu = em;

  NSMenuItem *vi = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *vm = [[NSMenu alloc] initWithTitle:@"View"];
  [self item:vm title:@"Controls Bar" action:@selector(viewToggle:) key:nil tag:1];
  [self item:vm title:@"Spectrum" action:@selector(viewToggle:) key:nil tag:2];
  [self item:vm title:@"Waterfall" action:@selector(viewToggle:) key:nil tag:3];
  [self item:vm title:@"Spectrum Auto Scale (AGC)" action:@selector(viewToggle:) key:nil tag:4];
  [self item:vm title:@"Click in Spectrum Tunes" action:@selector(viewToggle:) key:nil tag:5];
  [self item:vm title:@"RF Frequencies (TCI)" action:@selector(viewToggle:) key:nil tag:6];
  [self item:vm title:@"Colour Letters by Confidence" action:@selector(viewToggle:) key:nil tag:7];
  [self item:vm title:@"Gold Theme" action:@selector(viewToggle:) key:nil tag:8];
  [self item:vm title:@"Always on Top" action:@selector(viewToggle:) key:nil tag:9];
  [vm addItem:[NSMenuItem separatorItem]];
  NSMenuItem *dirI = [vm addItemWithTitle:@"Spectrum Direction" action:nil keyEquivalent:@""];
  NSMenu *dm = [[NSMenu alloc] initWithTitle:@""];
  [self item:dm title:@"Auto (LSB from TCI)" action:@selector(setDir:) key:nil tag:0];
  [self item:dm title:@"Normal" action:@selector(setDir:) key:nil tag:1];
  [self item:dm title:@"Mirrored (LSB)" action:@selector(setDir:) key:nil tag:2];
  dirI.submenu = dm;
  NSMenuItem *palI = [vm addItemWithTitle:@"Waterfall Colours" action:nil keyEquivalent:@""];
  NSMenu *pm = [[NSMenu alloc] initWithTitle:@""];
  for (int i = 0; i < 8; i++) [self item:pm title:@(scope_wf_pal_name(i)) action:@selector(setPal:) key:nil tag:i];
  palI.submenu = pm;
  [vm addItem:[NSMenuItem separatorItem]];
  [self item:vm title:@"Bigger Text" action:@selector(fontStep:) key:@"+" tag:1];
  [self item:vm title:@"Smaller Text" action:@selector(fontStep:) key:@"-" tag:-1];
  vi.submenu = vm;

  NSMenuItem *di = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *dcm = [[NSMenu alloc] initWithTitle:@"Decode"];
  [self item:dcm title:@"Pane A" action:@selector(paneToggle:) key:nil tag:0];
  [self item:dcm title:@"Pane B" action:@selector(paneToggle:) key:nil tag:1];
  [self item:dcm title:@"Pane C (DeepRTTY)" action:@selector(paneToggle:) key:nil tag:2];
  [dcm addItem:[NSMenuItem separatorItem]];
  [self item:dcm title:@"C: Low CPU (~4 s late)" action:@selector(deepMode:) key:nil tag:0];
  [self item:dcm title:@"C: Reads Calls with the Callsign List" action:@selector(deepLex:) key:nil tag:0];
  [self item:dcm title:@"Cut the Input below 300 Hz" action:@selector(lowCut:) key:nil tag:0];
  [self item:dcm title:@"Suggest Calls (callsign list)" action:@selector(scpToggle:) key:nil tag:0];
  [dcm addItem:[NSMenuItem separatorItem]];
  [self item:dcm title:@"HAM (preset, 170 Hz, 45.45 Bd)" action:@selector(doHam:) key:@"0" tag:0];
  di.submenu = dcm;

  NSMenuItem *dbi = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *dbm = [[NSMenu alloc] initWithTitle:@"Databases"];
  [self item:dbm title:@"Download Callsign Databases Now" action:@selector(dbDownload:) key:nil tag:0];
  [self item:dbm title:@"Include LoTW Users" action:@selector(lotwToggle:) key:nil tag:0];
  [self item:dbm title:@"Show Database Folder" action:@selector(dbFolder:) key:nil tag:0];
  dbi.submenu = dbm;

  NSMenuItem *wi = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
  NSMenu *wm = [[NSMenu alloc] initWithTitle:@"Window"];
  [wm addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
  [self item:wm title:@"TCI / Network Log" action:@selector(showLog:) key:nil tag:0];
  wi.submenu = wm;
  [NSApp setWindowsMenu:wm];
  [NSApp setMainMenu:bar];
}

- (BOOL)validateMenuItem:(NSMenuItem *)m {
  NSControlStateValue on = NSControlStateValueOn, off = NSControlStateValueOff;
  if (m.action == @selector(viewToggle:)) {
    const int v[] = { 0, S.show_ctl, S.show_spec, S.wf, S.agc, S.click_tune, S.rf_scale, S.conf_col, S.theme, S.topmost };
    m.state = v[m.tag] ? on : off;
  } else if (m.action == @selector(setDir:)) m.state = S.spec_dir == m.tag ? on : off;
  else if (m.action == @selector(setPal:)) m.state = S.wf_pal == m.tag ? on : off;
  else if (m.action == @selector(paneToggle:)) m.state = S.dec_on[m.tag] ? on : off;
  else if (m.action == @selector(deepMode:)) m.state = S.deep_mode ? on : off;
  else if (m.action == @selector(deepLex:)) m.state = S.deep_lex ? on : off;
  else if (m.action == @selector(lowCut:)) m.state = S.low_cut ? on : off;
  else if (m.action == @selector(scpToggle:)) m.state = S.scp_on ? on : off;
  else if (m.action == @selector(lotwToggle:)) m.state = S.db_lotw ? on : off;
  else if (m.action == @selector(liveInput:)) return g_wav != nil;
  return YES;
}

- (void)viewToggle:(NSMenuItem *)m {
  int *v[] = { NULL, &S.show_ctl, &S.show_spec, &S.wf, &S.agc, &S.click_tune, &S.rf_scale, &S.conf_col, &S.theme, &S.topmost };
  *v[m.tag] = !*v[m.tag];
  if (m.tag == 3 || m.tag == 8) scope_wf_clear();
  settings_save();
  [self syncControls];
  [self tile];
}
- (void)setDir:(NSMenuItem *)m { S.spec_dir = (int)m.tag; scope_wf_clear(); settings_save(); }
- (void)setPal:(NSMenuItem *)m { S.wf_pal = (int)m.tag; scope_wf_clear(); settings_save(); }
- (void)fontStep:(NSMenuItem *)m {
  NSResponder *r = self.win.firstResponder;
  for (Pane *p in self.panes) {
    if (r != p.text && [r isKindOfClass:[PaneText class]]) continue;   /* the pane with focus, else all */
    int v = S.fsize[p.k] + (int)m.tag;
    S.fsize[p.k] = v < 8 ? 8 : v > 40 ? 40 : v;
    NSFont *f = [NSFont monospacedSystemFontOfSize:S.fsize[p.k] weight:NSFontWeightRegular];
    [p.text.textStorage addAttribute:NSFontAttributeName value:f range:NSMakeRange(0, p.text.textStorage.length)];
  }
  settings_save();
}
- (void)paneToggle:(NSMenuItem *)m {
  S.dec_on[m.tag] = !S.dec_on[m.tag];
  if (!S.dec_on[0] && !S.dec_on[1] && !S.dec_on[2]) S.dec_on[m.tag] = 1;
  [self rebuildSplit];
  [self paramsChanged];
}
- (void)deepMode:(id)s { S.deep_mode = !S.deep_mode; [self paramsChanged]; }
- (void)deepLex:(id)s { S.deep_lex = !S.deep_lex; [self paramsChanged]; }
- (void)lowCut:(id)s { S.low_cut = S.low_cut ? 0 : 300; [self paramsChanged]; }
- (void)scpToggle:(id)s { S.scp_on = !S.scp_on; settings_save(); }
- (void)lotwToggle:(id)s { S.db_lotw = !S.db_lotw; settings_save(); if (S.db_lotw) [self dbDownload:nil]; else [self dbReload]; }
- (void)dbFolder:(id)s { [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:support_dir()]]; }

- (void)openWav:(id)s {
  NSOpenPanel *op = [NSOpenPanel openPanel];
  op.allowedFileTypes = @[ @"wav", @"WAV" ];
  if ([op runModal] != NSModalResponseOK) return;
  g_wav = op.URL.path;
  [self startInput];
}
- (void)liveInput:(id)s { g_wav = nil; [self startInput]; }

- (void)about:(id)s {
  NSAlert *a = [NSAlert new];
  a.messageText = @"IonoTTY " APP_VERSION " for macOS";
  a.informativeText = @"RTTY receiver by OK2ZAW: decoders A and B, and C (e04's DeepRTTY network as IonoSpotter runs it).\n\n"
                       "Input: sound card or TCI (ExpertSDR, SunSDR). Output: decoded text to DXLog's Ext RTTY decoder window over UDP.\n\n"
                       "GPL-3.0-or-later. DeepRTTY weights: MIT (see deeprtty.NOTICE).";
  [a runModal];
}

/* ---- the TCI / network log ---- */
- (void)showLog:(id)s {
  if (!self.logWin) {
    self.logWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 700, 400)
                                              styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable
                                                backing:NSBackingStoreBuffered defer:NO];
    self.logWin.title = @"TCI / Network Log";
    self.logWin.releasedWhenClosed = NO;
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:self.logWin.contentView.bounds];
    sv.hasVerticalScroller = YES;
    sv.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.logText = [[NSTextView alloc] initWithFrame:sv.contentView.bounds];
    self.logText.editable = NO;
    self.logText.font = [NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    self.logText.autoresizingMask = NSViewWidthSizable;
    sv.documentView = self.logText;
    [self.logWin.contentView addSubview:sv];
    [self.logWin center];
  }
  self.logSerial = 0;
  [self logRefresh];
  [self.logWin makeKeyAndOrderFront:nil];
}
- (void)logRefresh {
  if (!self.logWin.visible) return;
  const unsigned s = tci_log_serial();
  if (s == self.logSerial) return;
  self.logSerial = s;
  char *t = tci_log_text();
  if (!t) return;
  self.logText.string = [@(t) stringByReplacingOccurrencesOfString:@"\r\n" withString:@"\n"];
  free(t);
  [self.logText scrollRangeToVisible:NSMakeRange(self.logText.string.length, 0)];
}

/* ---- Settings window ---- */
- (NSTextField *)setField:(NSString *)key value:(NSString *)v at:(NSRect)r view:(NSView *)cv {
  NSTextField *f = [NSTextField textFieldWithString:v];
  f.frame = r;
  [cv addSubview:f];
  self.setCtl[key] = f;
  return f;
}
- (void)setLabel:(NSString *)t at:(NSPoint)p view:(NSView *)cv {
  NSTextField *l = [NSTextField labelWithString:t];
  [l sizeToFit];
  l.frame = NSMakeRect(p.x, p.y, l.frame.size.width, l.frame.size.height);
  [cv addSubview:l];
}

- (void)showSettings:(id)sender {
  if (self.setWin) { [self.setWin makeKeyAndOrderFront:nil]; return; }
  self.setCtl = [NSMutableDictionary dictionary];
  NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 520, 470)
                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                              backing:NSBackingStoreBuffered defer:NO];
  w.title = @"IonoTTY Settings";
  w.releasedWhenClosed = NO;
  NSView *cv = w.contentView;
  CGFloat y = 430;
  NSTextField *h1 = [NSTextField labelWithString:@"Receive"];
  h1.font = [NSFont boldSystemFontOfSize:13];
  h1.frame = NSMakeRect(20, y, 200, 18);
  [cv addSubview:h1];
  y -= 30;
  [self setLabel:@"From:" at:NSMakePoint(20, y + 3) view:cv];
  NSPopUpButton *rx = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(130, y, 200, 26) pullsDown:NO];
  [rx addItemsWithTitles:@[ @"Sound card", @"TCI (ExpertSDR, SunSDR)" ]];
  [rx selectItemAtIndex:S.rx_in];
  [cv addSubview:rx];
  self.setCtl[@"rx_in"] = rx;
  y -= 32;
  [self setLabel:@"Sound card:" at:NSMakePoint(20, y + 3) view:cv];
  NSPopUpButton *dev = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(130, y, 360, 26) pullsDown:NO];
  [dev addItemWithTitle:@"Default input"];
  char (*names)[256] = calloc(64, 256);
  const int nd = eng_devices(names, 64);
  for (int i = 0; i < nd; i++) {
    [dev addItemWithTitle:@(names[i])];
    if (!strcmp(names[i], S.device)) [dev selectItemAtIndex:i + 1];
  }
  free(names);
  [cv addSubview:dev];
  self.setCtl[@"device"] = dev;
  y -= 32;
  [self setLabel:@"Channel:" at:NSMakePoint(20, y + 3) view:cv];
  NSPopUpButton *src = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(130, y, 200, 26) pullsDown:NO];
  [src addItemsWithTitles:@[ @"Mono (L+R)", @"Left", @"Right", @"STEREO RX (two antennas)" ]];
  [src selectItemAtIndex:S.source];
  [cv addSubview:src];
  self.setCtl[@"source"] = src;
  y -= 32;
  [self setLabel:@"TCI host:" at:NSMakePoint(20, y + 3) view:cv];
  [self setField:@"tci_host" value:@(S.tci_host) at:NSMakeRect(130, y, 200, 22) view:cv];
  [self setLabel:@"port" at:NSMakePoint(345, y + 3) view:cv];
  [self setField:@"tci_port" value:[NSString stringWithFormat:@"%d", S.tci_port] at:NSMakeRect(380, y, 70, 22) view:cv];
  y -= 32;
  [self setLabel:@"HAM mark:" at:NSMakePoint(20, y + 3) view:cv];
  NSPopUpButton *mp = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(130, y, 120, 26) pullsDown:NO];
  [mp addItemsWithTitles:@[ @"915 Hz", @"1275 Hz", @"1615 Hz", @"2125 Hz" ]];   /* 915: Elecraft K3 */
  [mp selectItemAtIndex:S.mark_preset == 915 ? 0 : S.mark_preset == 1275 ? 1 : S.mark_preset == 1615 ? 2 : 3];
  [cv addSubview:mp];
  self.setCtl[@"mark_preset"] = mp;

  y -= 44;
  NSTextField *h2 = [NSTextField labelWithString:@"DXLog (Ext RTTY decoder window, UDP)"];
  h2.font = [NSFont boldSystemFontOfSize:13];
  h2.frame = NSMakeRect(20, y, 400, 18);
  [cv addSubview:h2];
  y -= 30;
  NSButton *don = [NSButton checkboxWithTitle:@"Send text to DXLog" target:nil action:nil];
  don.state = S.dxl_on ? NSControlStateValueOn : NSControlStateValueOff;
  don.frame = NSMakeRect(18, y, 200, 22);
  [cv addSubview:don];
  self.setCtl[@"dxl_on"] = don;
  [self setLabel:@"from pane" at:NSMakePoint(230, y + 3) view:cv];
  NSPopUpButton *ta = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(300, y - 2, 80, 26) pullsDown:NO];
  [ta addItemsWithTitles:@[ @"A", @"B", @"C" ]];
  [ta selectItemAtIndex:S.to_app];
  [cv addSubview:ta];
  self.setCtl[@"to_app"] = ta;
  y -= 32;
  [self setLabel:@"DXLog PC:" at:NSMakePoint(20, y + 3) view:cv];
  [self setField:@"dxl_host" value:@(S.dxl_host) at:NSMakeRect(130, y, 200, 22) view:cv];
  [self setLabel:@"port" at:NSMakePoint(345, y + 3) view:cv];
  [self setField:@"dxl_port" value:[NSString stringWithFormat:@"%d", S.dxl_port] at:NSMakeRect(380, y, 70, 22) view:cv];
  y -= 32;
  [self setLabel:@"Each decoder on its own port:" at:NSMakePoint(20, y + 3) view:cv];
  y -= 28;
  static NSString *nm[3] = { @"A", @"B", @"C" };
  for (int k = 0; k < 3; k++) {
    NSButton *b = [NSButton checkboxWithTitle:nm[k] target:nil action:nil];
    b.state = S.dxp_on[k] ? NSControlStateValueOn : NSControlStateValueOff;
    b.frame = NSMakeRect(20 + k * 160, y, 40, 22);
    [cv addSubview:b];
    self.setCtl[[NSString stringWithFormat:@"dxp_on%d", k]] = b;
    [self setField:[NSString stringWithFormat:@"dxp_port%d", k] value:[NSString stringWithFormat:@"%d", S.dxp_port[k]]
                at:NSMakeRect(62 + k * 160, y, 70, 22) view:cv];
  }
  y -= 40;
  NSTextField *note = [NSTextField wrappingLabelWithString:
    @"DXLog runs on Windows: enter that PC's IP address (or the Windows VM's). The IonoTTY DXLog extension "
     "(DXLogExtDecoder.dll) shows the text there. Double-click a call in a pane to copy it and send it to DXLog."];
  note.font = [NSFont systemFontOfSize:11];
  note.textColor = [NSColor secondaryLabelColor];
  note.frame = NSMakeRect(20, y - 16, 480, 48);
  [cv addSubview:note];

  NSButton *ok = [NSButton buttonWithTitle:@"Apply" target:self action:@selector(settingsApply:)];
  ok.keyEquivalent = @"\r";
  ok.frame = NSMakeRect(400, 14, 100, 30);
  [cv addSubview:ok];
  NSButton *lg = [NSButton buttonWithTitle:@"TCI / Network Log…" target:self action:@selector(showLog:)];
  lg.frame = NSMakeRect(16, 14, 170, 30);
  [cv addSubview:lg];
  self.setWin = w;
  [w center];
  [w makeKeyAndOrderFront:nil];
}

- (void)settingsApply:(id)sender {
  NSDictionary *c = self.setCtl;
  S.rx_in = (int)[c[@"rx_in"] indexOfSelectedItem];
  NSPopUpButton *dev = c[@"device"];
  snprintf(S.device, sizeof S.device, "%s", dev.indexOfSelectedItem == 0 ? "" : dev.titleOfSelectedItem.UTF8String);
  S.source = (int)[c[@"source"] indexOfSelectedItem];
  snprintf(S.tci_host, sizeof S.tci_host, "%s", [[c[@"tci_host"] stringValue] UTF8String]);
  const int tp = [c[@"tci_port"] intValue];
  if (tp > 0 && tp < 65536) S.tci_port = tp;
  static const int mps[4] = { 915, 1275, 1615, 2125 };
  S.mark_preset = mps[[c[@"mark_preset"] indexOfSelectedItem]];
  S.dxl_on = [c[@"dxl_on"] state] == NSControlStateValueOn;
  S.to_app = (int)[c[@"to_app"] indexOfSelectedItem];
  snprintf(S.dxl_host, sizeof S.dxl_host, "%s", [[c[@"dxl_host"] stringValue] UTF8String]);
  const int dp = [c[@"dxl_port"] intValue];
  if (dp >= 1025 && dp <= 65535) S.dxl_port = dp;
  for (int k = 0; k < 3; k++) {
    S.dxp_on[k] = [c[[NSString stringWithFormat:@"dxp_on%d", k]] state] == NSControlStateValueOn;
    const int p = [c[[NSString stringWithFormat:@"dxp_port%d", k]] intValue];
    if (p >= 1025 && p <= 65535) S.dxp_port[k] = p;
  }
  [self paramsChanged];
  if (!g_wav) [self startInput];
  [self openOutputs];
  [self.setWin close];
}

/* ---- start ---- */
- (void)applicationDidFinishLaunching:(NSNotification *)n {
  settings_load();
  eng_init();
  g_poll = calloc(1, sizeof *g_poll);
  apply_params();
  scope_cfg();
  [self buildMenus];

  const NSRect fr = NSMakeRect(0, 0, 1040, 680);
  self.win = [[NSWindow alloc] initWithContentRect:fr
                                         styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                   NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                           backing:NSBackingStoreBuffered defer:NO];
  self.win.title = @"IonoTTY by OK2ZAW — RTTY " APP_VERSION;
  self.win.minSize = NSMakeSize(640, 400);
  self.win.delegate = self;
  self.main = [[MainView alloc] initWithFrame:fr];
  __weak AppDelegate *ws = self;
  self.main.onLayout = ^{ [ws tile]; };
  self.win.contentView = self.main;

  [self buildControls];
  [self.main addSubview:self.ctl];
  self.spec = [[SpecView alloc] initWithFrame:NSMakeRect(0, 0, 800, 240)];
  self.spec.onTune = ^(double hz) { [ws tuneTo:hz]; };
  self.spec.toolTip = @"Click to put the mark/space pair there";
  [self.main addSubview:self.spec];
  self.xy = [[XYView alloc] initWithFrame:NSMakeRect(0, 0, 150, 150)];
  self.xy.toolTip = @"XY scope: a '+' cross when in tune";
  [self.main addSubview:self.xy];
  self.level = [[LevelView alloc] initWithFrame:NSZeroRect];
  [self.main addSubview:self.level];
  self.split = [[NSSplitView alloc] initWithFrame:NSMakeRect(0, 0, 800, 300)];
  self.split.dividerStyle = NSSplitViewDividerStyleThin;
  self.split.vertical = NO;
  self.split.autosaveName = @"panes";
  [self.main addSubview:self.split];
  self.status = [NSTextField labelWithString:@""];
  self.status.font = [NSFont systemFontOfSize:11];
  self.status.textColor = [NSColor secondaryLabelColor];
  self.status.lineBreakMode = NSLineBreakByTruncatingTail;
  [self.main addSubview:self.status];
  self.panes = [NSMutableArray array];
  for (int k = 0; k < NPANE; k++) [self.panes addObject:[self makePane:k]];
  [self rebuildSplit];
  [self syncControls];
  [self updateLabels];
  [self tile];
  self.win.frameAutosaveName = @"main";
  if (![self.win setFrameUsingName:@"main"]) [self.win center];
  [self.win makeKeyAndOrderFront:nil];
  [NSApp activateIgnoringOtherApps:YES];

  [self dbReload];
  if (!g_snapshot) [self dbOfferIfOld];
  [self startInput];
  [self openOutputs];
  self.timer = [NSTimer scheduledTimerWithTimeInterval:0.1 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
  [[NSRunLoop currentRunLoop] addTimer:self.timer forMode:NSEventTrackingRunLoopMode];
  if (g_snapshot)
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(g_snapshot_after * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
      [ws snapshot];
      [NSApp terminate:nil];
    });
}

/* --snapshot: the window's content as a PNG (tests, docs) */
- (void)snapshot {
  NSView *v = self.win.contentView;
  NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
  [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
  NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
  [png writeToFile:g_snapshot atomically:YES];
  /* and the decoded text, for checking */
  NSMutableString *t = [NSMutableString string];
  for (Pane *p in self.panes) [t appendFormat:@"--- %c\n%@\n", 'A' + p.k, p.text.string];
  [t writeToFile:[[g_snapshot stringByDeletingPathExtension] stringByAppendingPathExtension:@"txt"]
      atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { return YES; }
- (void)applicationWillTerminate:(NSNotification *)n {
  settings_save();
  if (g_dxl) dxl_stop(g_dxl);
  for (int k = 0; k < 3; k++) if (g_dxp[k]) dxl_stop(g_dxp[k]);
  eng_shutdown();
}
- (BOOL)applicationSupportsSecureRestorableState:(NSApplication *)a { return YES; }
@end

int main(int argc, const char **argv) {
  @autoreleasepool {
    for (int i = 1; i < argc; i++) {
      if (!strcmp(argv[i], "--wav") && i + 1 < argc) g_wav = @(argv[++i]);
      else if (!strcmp(argv[i], "--snapshot") && i + 1 < argc) g_snapshot = @(argv[++i]);
      else if (!strcmp(argv[i], "--snapshot-after") && i + 1 < argc) g_snapshot_after = atof(argv[++i]);
    }
    NSApplication *app = [NSApplication sharedApplication];
    app.activationPolicy = NSApplicationActivationPolicyRegular;
    g_app = [AppDelegate new];
    app.delegate = g_app;
    [app run];
  }
  return 0;
}
