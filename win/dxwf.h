/* dxwf.h — the spectrum's rows to DXLog.net's "IonoTTY waterfall" window
 * (DXlog/Waterfall) over a UDP port of its own, the SDR's VFO B to a second
 * one (52069) while both VFOs are received. Send only, one datagram
 * per FFT frame; a lost one is a missing row. Little endian:
 *    0  "IWF1"
 *    4  u16 header length (72; readers skip to it, so it can grow)
 *    6  u16 flags, DXWF_*
 *    8  u32 sequence number
 *   12  f32 audio frequency of value 0, Hz       16  f32 Hz per value
 *   20  f32 shown range: lower edge, Hz          24  f32 its width, Hz
 *   28  f32 mark, Hz    32  f32 space, Hz        36  f32 baud
 *   40  f32 dB of a value 0                      44  f32 dB per step
 *   48  f32 noise floor, dB
 *   52  f32 spectrum scale: dB per division      56  f32 dB at its bottom
 *   60  u16 number of values (<= DXWF_MAX)       62  u16 0
 *   64  f64 VFO, Hz; 0 = not known
 *   72  u8  values, audio frequency rising
 * GPL-3.0-or-later. */
#ifndef DXWF_H
#define DXWF_H

#define DXWF_MAX   1200        /* fits one Ethernet frame with the header */
#define DXWF_HDR   72
#define DXWF_TX    1           /* the row is what we transmit             */
#define DXWF_MIRR  2           /* shown with high audio on the left       */
#define DXWF_LSB   4           /* RF = VFO - audio (else VFO + audio)     */
#define DXWF_VFOA  8           /* of the SDR's VFO A                      */
#define DXWF_VFOB  16          /* of its VFO B                            */

typedef struct Dxwf Dxwf;
typedef struct {
  unsigned flags;
  double f0, df;               /* of v[0], and the step, Hz               */
  double view_f0, view_bw, mark, space, baud;
  double floor_db, div_db, lo_db, vfo;
  double units_per_db;         /* of v                                    */
} DxwfRow;

/* host: IPv4/IPv6 address or name; port 1025..65535. NULL on failure. */
Dxwf *dxwf_start(const char *host, int port);
void  dxwf_stop(Dxwf *d);
void  dxwf_row(Dxwf *d, const DxwfRow *r, const float *v, int n);

#endif
