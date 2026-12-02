// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Vasily Kazantsev
// fmmidi.cs: the FM-1 over Windows' own MIDI (WinMM), compiled by Windows PowerShell (midi.ps1): a port's messages,
// the identity, a whole install as the install page does it (the running firmware stages the update loader, the loader
// writes the firmware), and ZX/FM's debug app (its state, TEST, the report). Nothing to install.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class FmMidi {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  struct MIDIINCAPS { public ushort wMid; public ushort wPid; public uint vDriverVersion;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname; public uint dwSupport; }
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  struct MIDIOUTCAPS { public ushort wMid; public ushort wPid; public uint vDriverVersion;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname;
    public ushort wTechnology; public ushort wVoices; public ushort wNotes; public ushort wChannelMask; public uint dwSupport; }

  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  struct WAVEINCAPS { public ushort wMid; public ushort wPid; public uint vDriverVersion;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname; public uint dwFormats; public ushort wChannels; public ushort wReserved1; }
  [StructLayout(LayoutKind.Sequential)]
  struct WAVEFORMATEX { public ushort wFormatTag; public ushort nChannels; public uint nSamplesPerSec; public uint nAvgBytesPerSec;
    public ushort nBlockAlign; public ushort wBitsPerSample; public ushort cbSize; }
  [DllImport("winmm.dll")] static extern uint waveInGetNumDevs();
  [DllImport("winmm.dll", CharSet = CharSet.Unicode, EntryPoint = "waveInGetDevCapsW")] static extern uint waveInGetDevCaps(UIntPtr id, ref WAVEINCAPS c, uint size);
  [DllImport("winmm.dll")] static extern uint waveInOpen(out IntPtr h, UIntPtr id, ref WAVEFORMATEX f, IntPtr cb, IntPtr inst, uint flags);
  [DllImport("winmm.dll")] static extern uint waveInPrepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint waveInUnprepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint waveInAddBuffer(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint waveInStart(IntPtr h);
  [DllImport("winmm.dll")] static extern uint waveInReset(IntPtr h);
  [DllImport("winmm.dll")] static extern uint waveInClose(IntPtr h);

  delegate void MidiInProc(IntPtr h, uint msg, IntPtr inst, IntPtr p1, IntPtr p2);

  [DllImport("winmm.dll")] static extern uint midiInGetNumDevs();
  [DllImport("winmm.dll")] static extern uint midiOutGetNumDevs();
  [DllImport("winmm.dll", CharSet = CharSet.Unicode, EntryPoint = "midiInGetDevCapsW")] static extern uint midiInGetDevCaps(UIntPtr id, ref MIDIINCAPS c, uint size);
  [DllImport("winmm.dll", CharSet = CharSet.Unicode, EntryPoint = "midiOutGetDevCapsW")] static extern uint midiOutGetDevCaps(UIntPtr id, ref MIDIOUTCAPS c, uint size);
  [DllImport("winmm.dll")] static extern uint midiInOpen(out IntPtr h, UIntPtr id, MidiInProc cb, IntPtr inst, uint flags);
  [DllImport("winmm.dll")] static extern uint midiInStart(IntPtr h);
  [DllImport("winmm.dll")] static extern uint midiInStop(IntPtr h);
  [DllImport("winmm.dll")] static extern uint midiInReset(IntPtr h);
  [DllImport("winmm.dll")] static extern uint midiInClose(IntPtr h);
  [DllImport("winmm.dll")] static extern uint midiInPrepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint midiInUnprepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint midiInAddBuffer(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint midiOutOpen(out IntPtr h, UIntPtr id, IntPtr cb, IntPtr inst, uint flags);
  [DllImport("winmm.dll")] static extern uint midiOutClose(IntPtr h);
  [DllImport("winmm.dll")] static extern uint midiOutShortMsg(IntPtr h, uint msg);
  [DllImport("winmm.dll")] static extern uint midiOutPrepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint midiOutUnprepareHeader(IntPtr h, IntPtr hdr, uint size);
  [DllImport("winmm.dll")] static extern uint midiOutLongMsg(IntPtr h, IntPtr hdr, uint size);

  const int HDR = 120;            // MIDIHDR on x64
  const int NBUF = 16, BUFSZ = 4096;
  static MidiInProc cbRef;
  static volatile bool closing;
  static readonly object lk = new object();
  static readonly List<byte> sx = new List<byte>();
  static readonly System.Diagnostics.Stopwatch sw = System.Diagnostics.Stopwatch.StartNew();
  static int nIn;
  static bool quiet;
  static readonly System.Collections.Concurrent.BlockingCollection<byte[]> rxq = new System.Collections.Concurrent.BlockingCollection<byte[]>();

  static void Emit(string s) { lock (lk) { Console.Out.WriteLine(s); Console.Out.Flush(); } }
  static string Hex(byte[] b, int n) {
    var sb = new StringBuilder();
    for (int i = 0; i < n; i++) { if (i > 0) sb.Append(' '); sb.Append(b[i].ToString("X2")); }
    return sb.ToString();
  }
  static int ShortLen(byte st) {
    if (st >= 0x80 && st < 0xC0) return 3; if (st < 0xE0) return 2; if (st < 0xF0) return 3;
    if (st == 0xF1 || st == 0xF3) return 2; if (st == 0xF2) return 3; return 1;
  }
  public static string[] Ins() {
    uint n = midiInGetNumDevs(); var r = new string[n];
    for (uint i = 0; i < n; i++) { var c = new MIDIINCAPS(); midiInGetDevCaps((UIntPtr)i, ref c, (uint)Marshal.SizeOf(c)); r[i] = c.szPname; }
    return r;
  }
  public static string[] Outs() {
    uint n = midiOutGetNumDevs(); var r = new string[n];
    for (uint i = 0; i < n; i++) { var c = new MIDIOUTCAPS(); midiOutGetDevCaps((UIntPtr)i, ref c, (uint)Marshal.SizeOf(c)); r[i] = c.szPname; }
    return r;
  }
  public static void List() {
    var a = Ins(); for (int i = 0; i < a.Length; i++) Emit("IN  " + i + ": " + a[i]);
    var b = Outs(); for (int i = 0; i < b.Length; i++) Emit("OUT " + i + ": " + b[i]);
  }
  static int Find(string[] names, string want) {
    for (int i = 0; i < names.Length; i++) if (names[i] != null && names[i].IndexOf(want, StringComparison.OrdinalIgnoreCase) >= 0) return i;
    return -1;
  }
  static byte[] ParseHex(string s) {
    var r = new List<byte>();
    foreach (var t in s.Split(new[] { ' ', ',', '\t' }, StringSplitOptions.RemoveEmptyEntries)) r.Add(Convert.ToByte(t, 16));
    return r.ToArray();
  }
  static void Cb(IntPtr h, uint msg, IntPtr inst, IntPtr p1, IntPtr p2) {
    if (msg == 0x3C3) {                       // MIM_DATA
      uint m = (uint)p1.ToInt64(); byte st = (byte)m;
      byte[] b = { (byte)m, (byte)(m >> 8), (byte)(m >> 16) };
      nIn++; Emit(string.Format("{0,8} < {1}", sw.ElapsedMilliseconds, Hex(b, ShortLen(st))));
    } else if (msg == 0x3C4 || msg == 0x3C6) { // MIM_LONGDATA, MIM_LONGERROR
      IntPtr hdr = p1; int n = Marshal.ReadInt32(hdr, 12); IntPtr data = Marshal.ReadIntPtr(hdr, 0);
      if (n > 0) {
        byte[] b = new byte[n]; Marshal.Copy(data, b, 0, n);
        byte[] all = null;
        lock (lk) { sx.AddRange(b); if (b[n - 1] == 0xF7) { all = sx.ToArray(); sx.Clear(); } }
        if (all != null) {
          nIn++; rxq.Add(all);
          if (!quiet) Emit(string.Format("{0,8} < {1}{2}", sw.ElapsedMilliseconds, Hex(all, all.Length), msg == 0x3C6 ? " (LONGERROR)" : ""));
        }
      }
      if (!closing) midiInAddBuffer(h, hdr, HDR);
    } else if (msg == 0x3C5) {
      Emit("  MIM_ERROR " + p1.ToInt64().ToString("X"));
    }
  }
  static void SendLong(IntPtr h, byte[] b) {
    IntPtr hd = Marshal.AllocHGlobal(HDR); for (int k = 0; k < HDR; k += 4) Marshal.WriteInt32(hd, k, 0);
    IntPtr buf = Marshal.AllocHGlobal(b.Length); Marshal.Copy(b, 0, buf, b.Length);
    Marshal.WriteIntPtr(hd, 0, buf); Marshal.WriteInt32(hd, 8, b.Length); Marshal.WriteInt32(hd, 12, b.Length);
    uint r = midiOutPrepareHeader(h, hd, HDR);
    if (r == 0) r = midiOutLongMsg(h, hd, HDR);
    if (r != 0) Emit("  send error " + r);
    long t = sw.ElapsedMilliseconds;
    while ((Marshal.ReadInt32(hd, 24) & 1) == 0 && sw.ElapsedMilliseconds - t < 5000) Thread.Sleep(1);
    midiOutUnprepareHeader(h, hd, HDR); Marshal.FreeHGlobal(buf); Marshal.FreeHGlobal(hd);
  }
  public static int Run(string port, string[] sends, int gap, int listen) {
    int ii = Find(Ins(), port), oi = Find(Outs(), port);
    if (ii < 0 || oi < 0) { Emit("port not found: in " + ii + " out " + oi); return 2; }
    IntPtr hIn; cbRef = Cb;
    uint r = midiInOpen(out hIn, (UIntPtr)(uint)ii, cbRef, IntPtr.Zero, 0x30000);
    if (r != 0) { Emit("midiInOpen error " + r); return 3; }
    var hdrs = new IntPtr[NBUF];
    for (int i = 0; i < NBUF; i++) {
      IntPtr hd = Marshal.AllocHGlobal(HDR); for (int k = 0; k < HDR; k += 4) Marshal.WriteInt32(hd, k, 0);
      Marshal.WriteIntPtr(hd, 0, Marshal.AllocHGlobal(BUFSZ)); Marshal.WriteInt32(hd, 8, BUFSZ);
      midiInPrepareHeader(hIn, hd, HDR); midiInAddBuffer(hIn, hd, HDR); hdrs[i] = hd;
    }
    midiInStart(hIn);
    IntPtr hOut; r = midiOutOpen(out hOut, (UIntPtr)(uint)oi, IntPtr.Zero, IntPtr.Zero, 0);
    if (r != 0) Emit("midiOutOpen error " + r);
    else {
      Emit("open: in " + ii + " out " + oi);
      foreach (string s in sends) {
        byte[] b = ParseHex(s); if (b.Length == 0) continue;
        Emit(string.Format("{0,8} > {1}", sw.ElapsedMilliseconds, Hex(b, b.Length)));
        if (b[0] == 0xF0) SendLong(hOut, b);
        else { uint m = 0; for (int i = 0; i < b.Length && i < 3; i++) m |= (uint)b[i] << (8 * i); midiOutShortMsg(hOut, m); }
        Thread.Sleep(gap);
      }
      Thread.Sleep(listen);
      midiOutClose(hOut);
    }
    closing = true; midiInStop(hIn); midiInReset(hIn);
    foreach (var hd in hdrs) { midiInUnprepareHeader(hIn, hd, HDR); Marshal.FreeHGlobal(Marshal.ReadIntPtr(hd, 0)); Marshal.FreeHGlobal(hd); }
    midiInClose(hIn);
    Emit("received " + nIn + " message(s)");
    return 0;
  }
  // ---- a link kept open: gIn / gOut ----
  static IntPtr gIn = IntPtr.Zero, gOut = IntPtr.Zero; static IntPtr[] gHdrs;
  static bool Open(string port) {
    int ii = Find(Ins(), port), oi = Find(Outs(), port);
    if (ii < 0 || oi < 0) { Emit("port not found: " + port + " (in " + ii + ", out " + oi + ")"); return false; }
    cbRef = Cb; closing = false;
    uint r = midiInOpen(out gIn, (UIntPtr)(uint)ii, cbRef, IntPtr.Zero, 0x30000);
    if (r != 0) { Emit("midiInOpen error " + r); return false; }
    gHdrs = new IntPtr[NBUF];
    for (int i = 0; i < NBUF; i++) {
      IntPtr hd = Marshal.AllocHGlobal(HDR); for (int k = 0; k < HDR; k += 4) Marshal.WriteInt32(hd, k, 0);
      Marshal.WriteIntPtr(hd, 0, Marshal.AllocHGlobal(BUFSZ)); Marshal.WriteInt32(hd, 8, BUFSZ);
      midiInPrepareHeader(gIn, hd, HDR); midiInAddBuffer(gIn, hd, HDR); gHdrs[i] = hd;
    }
    midiInStart(gIn);
    r = midiOutOpen(out gOut, (UIntPtr)(uint)oi, IntPtr.Zero, IntPtr.Zero, 0);
    if (r != 0) { Emit("midiOutOpen error " + r); Close(); return false; }
    Emit("open " + port + ": in " + ii + " out " + oi);
    return true;
  }
  static void Close() {
    if (gOut != IntPtr.Zero) { midiOutClose(gOut); gOut = IntPtr.Zero; }
    if (gIn != IntPtr.Zero) {
      closing = true; midiInStop(gIn); midiInReset(gIn);
      foreach (var hd in gHdrs) { midiInUnprepareHeader(gIn, hd, HDR); Marshal.FreeHGlobal(Marshal.ReadIntPtr(hd, 0)); Marshal.FreeHGlobal(hd); }
      midiInClose(gIn); gIn = IntPtr.Zero;
    }
  }
  static void Send(byte[] b) { if (b[0] == 0xF0) SendLong(gOut, b); else { uint m = 0; for (int i = 0; i < b.Length && i < 3; i++) m |= (uint)b[i] << (8 * i); midiOutShortMsg(gOut, m); } }
  static byte[] Recv(int ms) { byte[] b; return rxq.TryTake(out b, ms) ? b : null; }
  static void Drain() { byte[] b; while (rxq.TryTake(out b)) { } }

  // ---- the update protocol (as the installer's fm1ota.js / fm1pkg.js) ----
  static readonly byte[] HS_QUERY = { 0xF0, 0x00, 0x32, 0x45, 0x00, 0x00, 0x00, 0x40, 0x7F, 0xF7 };
  static readonly byte[] UPGRADE = { 0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7 };
  static List<byte> Pack7(List<byte> d) {
    var o = new List<byte>(); int acc = 0, nb = 0;
    foreach (byte b in d) { acc |= b << nb; nb += 8; while (nb >= 7) { o.Add((byte)(acc & 0x7F)); acc >>= 7; nb -= 7; } }
    if (nb > 0) o.Add((byte)(acc & 0x7F));
    return o;
  }
  static List<byte> Unpack7(byte[] s, int from, int to) {
    var o = new List<byte>(); int acc = 0, nb = 0;
    for (int i = from; i < to; i++) { acc |= (s[i] & 0x7F) << nb; nb += 7; while (nb >= 8) { o.Add((byte)(acc & 0xFF)); acc >>= 8; nb -= 8; } }
    return o;
  }
  static byte[] Response(uint addr, byte[] src, int off, int len, byte fl) {
    var b = new List<byte> { 0x00, 0x59, 0x30, (byte)((len + 8) & 0xFF), (byte)(((len + 8) >> 8) & 0xFF), 0, fl,
      (byte)addr, (byte)(addr >> 8), (byte)(addr >> 16), (byte)(addr >> 24), (byte)(len & 0xFF), (byte)((len >> 8) & 0xFF), 0 };
    for (int i = 0; i < len; i++) b.Add(src[off + i]);
    int s = 0; for (int i = 6; i < b.Count; i++) s += b[i];
    b.Add((byte)(~s & 0xFF));
    var w = new List<byte> { 0xF0 }; w.AddRange(Pack7(b)); w.Add(0xF7);
    return w.ToArray();
  }
  static bool ParseRequest(byte[] p, out uint addr, out int len, out byte fl) {
    addr = 0; len = 0; fl = 0;
    if (p.Length < 2 || p[0] != 0xF0 || p[p.Length - 1] != 0xF7) return false;
    var u = Unpack7(p, 1, p.Length - 1);
    if (u.Count != 15 || u[0] != 0 || u[1] != 0x59 || u[2] != 0x30) return false;
    int s = 0; for (int i = 6; i < 14; i++) s += u[i];
    if ((~s & 0xFF) != u[14]) return false;
    fl = u[6]; addr = (uint)(u[7] | (u[8] << 8) | (u[9] << 16) | (u[10] << 24)); len = u[11] | (u[12] << 8) | (u[13] << 16);
    return true;
  }
  static string ParseIdentity(byte[] p) {
    if (p.Length < 2 || p[0] != 0xF0) return null;
    var d = Unpack7(p, 1, p.Length - 1);
    if (d.Count != 34 || d[0] != 0 || d[1] != 0x59 || d[2] != 0x11) return null;
    var sb = new StringBuilder(); for (int i = 6; i < 33; i++) if (d[i] != 0) sb.Append((char)d[i]);
    return sb.ToString();
  }
  static string Handshake(int tries) {
    Drain();
    for (int t = 0; t < tries; t++) {
      Send(HS_QUERY);
      long end = sw.ElapsedMilliseconds + 1000;
      while (sw.ElapsedMilliseconds < end) {
        var p = Recv((int)Math.Max(1, end - sw.ElapsedMilliseconds)); if (p == null) break;
        var id = ParseIdentity(p); if (id != null) return id;
      }
    }
    return null;
  }
  static byte[] LogicalImage(byte[] f) {
    var o = new byte[f.Length - 20];
    for (int i = 0; i < 20; i++) Array.Copy(f, i * 0x30, o, i * 0x2F, 0x2F);
    Array.Copy(f, 20 * 0x30, o, 20 * 0x2F, f.Length - 20 * 0x30);
    return o;
  }
  public static int Ident(string port) {
    if (!Open(port)) return 2;
    var id = Handshake(3);
    Emit(id == null ? "no identity answer" : "identity: " + id);
    Close(); return id == null ? 1 : 0;
  }
  // step 1 without answers from the device: UPGRADE, then each prepared answer twice, paced
  public static int Blind(string port, string framesPath, int gap) {
    var lines = System.IO.File.ReadAllLines(framesPath);
    if (!Open(port)) return 2;
    Emit(string.Format("{0,8} > UPGRADE", sw.ElapsedMilliseconds));
    Send(UPGRADE);
    Thread.Sleep(2000);
    int k = 0;
    foreach (var line in lines) {
      var t = line.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); if (t.Length < 4) continue;
      int erases = int.Parse(t[0]); uint addr = uint.Parse(t[1]);
      var b = new byte[t.Length - 2]; for (int i = 2; i < t.Length; i++) b[i - 2] = Convert.ToByte(t[i], 16);
      k++;
      if (erases > 0) Thread.Sleep(600);
      bool last = addr == 0xE0000000u;
      if (last) Thread.Sleep(400);
      Emit(string.Format("{0,8} > answer {1,2} for {2:X8} ({3} bytes){4}", sw.ElapsedMilliseconds, k, addr, b.Length, last ? " success" : ""));
      Send(b); Thread.Sleep(gap);
      if (!last) { Send(b); Thread.Sleep(gap); }
    }
    Thread.Sleep(3000);
    Close();
    Emit("received " + nIn + " message(s)");
    return 0;
  }
  // serve read requests until the finish address (fm1ota.js serve()); 0 finished, 6 idle, 7 bad request
  static int ServeLoop(byte[] img, uint finishAddr, int idleMs) {
    int served = 0; long lastT = sw.ElapsedMilliseconds; uint lastA = 0;
    var ok = new byte[] { (byte)'s', (byte)'u', (byte)'c', (byte)'c', (byte)'e', (byte)'s', (byte)'s', 0 };
    quiet = true;
    for (;;) {
      var p = Recv(1000);
      if (p == null) {
        if (sw.ElapsedMilliseconds - lastT > idleMs) { Emit("stopped: no request for " + idleMs / 1000 + " s after " + served + " (last " + lastA.ToString("X") + ")"); return 6; }
        continue;
      }
      uint addr; int len; byte fl;
      if (!ParseRequest(p, out addr, out len, out fl)) { Emit("  other: " + Hex(p, Math.Min(p.Length, 40))); continue; }
      lastT = sw.ElapsedMilliseconds;
      if (addr == 0xE0000000u || addr == 0xF0000000u) {
        Send(Response(addr, ok, 0, 8, 0));
        Emit(string.Format("{0,8} success for {1:X8} after {2} requests", sw.ElapsedMilliseconds, addr, served));
        if (addr == finishAddr) return 0;
        continue;
      }
      if (len > 512 || addr + (uint)len > (uint)img.Length) { Emit("bad request " + addr.ToString("X") + "+" + len); return 7; }
      Thread.Sleep(10);
      Send(Response(addr, img, (int)addr, len, fl));
      served++; lastA = addr;
      if (served % 100 == 0) Emit(string.Format("{0,8} served {1} (last {2:X})", sw.ElapsedMilliseconds, served, addr));
    }
  }
  static string ProductOf(byte[] f) {
    var sb = new StringBuilder();
    for (int i = 0; i < 20; i++) { byte m = f[i * 0x30 + 0x2F]; if (m != 0x7D) sb.Append((char)((m - i - 1) & 0xFF)); }
    return sb.ToString();
  }
  // step 1: the running firmware (not a loader) stages the package's loader (fm1ota.js install(), first half)
  public static int Step1(string port, string fwscPath) {
    var raw = System.IO.File.ReadAllBytes(fwscPath); var img = LogicalImage(raw); var product = ProductOf(raw);
    if (!Open(port)) return 2;
    var id = Handshake(3);
    Emit("identity: " + (id ?? "(none)") + "; package " + product);
    if (id == null || id.StartsWith("ota-", StringComparison.OrdinalIgnoreCase) || id.Split('_')[0] != product.Split('_')[0]) {
      Emit("not a running FM-1 firmware of this model: stopping"); Close(); return 5;
    }
    Send(UPGRADE); Thread.Sleep(2000);
    int rc = ServeLoop(img, 0xE0000000u, 8000);
    Thread.Sleep(300); Close();
    Emit(rc == 0 ? "step 1 done: the loader is staged, the FM-1 restarts into it" : "step 1 failed (" + rc + "): nothing was written");
    return rc;
  }
  // step 2: the update loader asks, we answer (fm1ota.js write() + serve())
  public static int Serve(string port, string fwscPath) {
    var img = LogicalImage(System.IO.File.ReadAllBytes(fwscPath));
    if (!Open(port)) return 2;
    var id = Handshake(3);
    Emit(id == null ? "no identity answer" : "identity: " + id);
    if (id == null || !System.Text.RegularExpressions.Regex.IsMatch(id, "^ota-FM-1_9[0-9][0-9]$", System.Text.RegularExpressions.RegexOptions.IgnoreCase)) {
      Emit("not the update loader these packages carry: stopping"); Close(); return 5;
    }
    Send(UPGRADE); Thread.Sleep(2000);
    int rc = ServeLoop(img, 0xF0000000u, 180000);
    Thread.Sleep(500); Close();
    Emit(rc == 0 ? "step 2 done: the loader wrote the firmware and restarts" : "step 2 stopped (" + rc + "): the FM-1 stays in update mode; serve again to resume");
    return rc;
  }
  // checks the protocol code against ota.c's own frames (a host run): requests parsed, answers equal
  public static int SelfTest(string fwscPath, string framesPath, string reqsPath) {
    var img = LogicalImage(System.IO.File.ReadAllBytes(fwscPath));
    var fr = System.IO.File.ReadAllLines(framesPath); var rq = System.IO.File.ReadAllLines(reqsPath);
    var ok = new byte[] { (byte)'s', (byte)'u', (byte)'c', (byte)'c', (byte)'e', (byte)'s', (byte)'s', 0 };
    int bad = 0;
    for (int i = 0; i < rq.Length; i++) {
      var t = rq[i].Split(' '); var p = new byte[t.Length]; for (int k = 0; k < t.Length; k++) p[k] = Convert.ToByte(t[k], 16);
      uint addr; int len; byte fl;
      if (!ParseRequest(p, out addr, out len, out fl)) { Emit("request " + i + " not parsed"); bad++; continue; }
      var f = fr[i].Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
      if (uint.Parse(f[1]) != addr) { Emit("request " + i + " addr differs"); bad++; }
      var want = new byte[f.Length - 2]; for (int k = 2; k < f.Length; k++) want[k - 2] = Convert.ToByte(f[k], 16);
      var got = (addr == 0xE0000000u) ? Response(addr, ok, 0, 8, 0) : Response(addr, img, (int)addr, len, fl);
      bool same = got.Length == want.Length; for (int k = 0; same && k < got.Length; k++) same = got[k] == want[k];
      if (!same) { Emit("answer " + i + " differs"); bad++; }
    }
    Emit(rq.Length + " requests checked, " + bad + " bad; image " + img.Length + " B");
    return bad;
  }
  // ---- ZX/FM's debug app (F0 7D 50 54 5A cmd ...): its state, TEST, the report ----
  static string Text7(byte[] p, int from, int to) { var sb = new StringBuilder(); for (int i = from; i < to; i++) sb.Append((char)p[i]); return sb.ToString(); }
  static byte[] Ask(byte[] q, byte cmd, int ms) {
    Drain(); Send(q);
    long end = sw.ElapsedMilliseconds + ms;
    while (sw.ElapsedMilliseconds < end) {
      var p = Recv((int)Math.Max(1, end - sw.ElapsedMilliseconds)); if (p == null) break;
      if (p.Length >= 7 && p[1] == 0x7D && p[2] == 0x50 && p[3] == 0x54 && p[4] == 0x5A && p[5] == cmd) return p;
    }
    return null;
  }
  public static int ZxStatus(string port, int cmd) {
    if (!Open(port)) return 2; quiet = true;
    var p = Ask(new byte[] { 0xF0, 0x7D, 0x50, 0x54, 0x5A, (byte)cmd, 0xF7 }, (byte)cmd, 3000);
    if (p == null || p.Length < 10) { Emit("no answer"); Close(); return 1; }
    if (cmd == 1 && p[6] >= 0x20) { Emit(Text7(p, 6, p.Length - 1)); Close(); return 0; }   // (the 48K app: a line of text)
    string[] st = { "READY", "RUNNING", "DONE" };
    Emit("state " + (p[6] < 3 ? st[p[6]] : p[6].ToString()) + ", step " + (p[7] + 1) + " of " + p[8]);
    Emit(Text7(p, 9, p.Length - 1));
    Close(); return 0;
  }
  public static int ZxReport(string port, string outPath) {
    if (!Open(port)) return 2; quiet = true;
    var sb = new StringBuilder(); int n = 0;
    for (int i = 0; i < 200; i++) {
      var p = Ask(new byte[] { 0xF0, 0x7D, 0x50, 0x54, 0x5A, 3, (byte)(i & 0x7F), (byte)(i >> 7), 0xF7 }, 3, 3000);
      if (p == null || p.Length < 10) { Emit("piece " + i + ": no answer"); Close(); return 1; }
      sb.Append(Text7(p, 9, p.Length - 1)); n++;
      if (p[8] == 0) break;
    }
    System.IO.File.WriteAllText(outPath, sb.ToString());
    Emit("report: " + n + " pieces, " + sb.Length + " chars -> " + outPath);
    Close(); return 0;
  }
  // ---- ZX/FM's app: TYPE, a key, RESET, AUTOLOAD, uploads, the frame read back ----
  static byte[] Zx(byte cmd, List<byte> body) {
    var m = new List<byte> { 0xF0, 0x7D, 0x50, 0x54, 0x5A, cmd };
    if (body != null) foreach (var b in body) m.Add((byte)(b & 0x7F));
    m.Add(0xF7);
    return m.ToArray();
  }
  // the FM-1's USB audio (a recording device named like name) for seconds into a WAV (44.1 kHz, 16-bit stereo)
  public static int ZxRecord(string name, string path, int seconds) {
    uint nd = waveInGetNumDevs(); int id = -1;
    for (uint i = 0; i < nd; i++) {
      var c = new WAVEINCAPS();
      if (waveInGetDevCaps((UIntPtr)i, ref c, (uint)Marshal.SizeOf(c)) != 0) continue;
      Emit("wave in " + i + ": " + c.szPname);
      if (id < 0 && c.szPname.IndexOf(name, StringComparison.OrdinalIgnoreCase) >= 0) id = (int)i;
    }
    if (id < 0) { Emit("no recording device named like " + name); return 2; }
    { var c = new WAVEINCAPS(); waveInGetDevCaps((UIntPtr)(uint)id, ref c, (uint)Marshal.SizeOf(c)); Emit("recording from wave in " + id + ": " + c.szPname); }
    var f = new WAVEFORMATEX { wFormatTag = 1, nChannels = 2, nSamplesPerSec = 44100, nAvgBytesPerSec = 176400, nBlockAlign = 4, wBitsPerSample = 16, cbSize = 0 };
    IntPtr h;
    uint r = waveInOpen(out h, (UIntPtr)(uint)id, ref f, IntPtr.Zero, IntPtr.Zero, 0);
    if (r != 0) { Emit("waveInOpen: " + r); return 1; }
    const int WH = 48, NB = 8, BS = 44100;           // (WAVEHDR on x64; 8 buffers of a quarter second)
    var hdrs = new IntPtr[NB]; var bufs = new IntPtr[NB];
    for (int i = 0; i < NB; i++) {
      bufs[i] = Marshal.AllocHGlobal(BS); hdrs[i] = Marshal.AllocHGlobal(WH);
      for (int k = 0; k < WH; k += 8) Marshal.WriteInt64(hdrs[i], k, 0);
      Marshal.WriteInt64(hdrs[i], 0, bufs[i].ToInt64()); Marshal.WriteInt32(hdrs[i], 8, BS);
      waveInPrepareHeader(h, hdrs[i], WH); waveInAddBuffer(h, hdrs[i], WH);
    }
    var data = new System.IO.MemoryStream(); long want = (long)seconds * 176400; int next = 0;
    waveInStart(h);
    long t0 = sw.ElapsedMilliseconds;
    while (data.Length < want && sw.ElapsedMilliseconds - t0 < seconds * 1000L + 5000) {
      if ((Marshal.ReadInt32(hdrs[next], 24) & 1) != 0) {   // (WHDR_DONE)
        int got = Marshal.ReadInt32(hdrs[next], 12); var b = new byte[got];
        Marshal.Copy(bufs[next], b, 0, got); data.Write(b, 0, got);
        waveInUnprepareHeader(h, hdrs[next], WH);
        Marshal.WriteInt32(hdrs[next], 24, 0); Marshal.WriteInt32(hdrs[next], 12, 0);
        waveInPrepareHeader(h, hdrs[next], WH); waveInAddBuffer(h, hdrs[next], WH);
        next = (next + 1) % NB;
      } else Thread.Sleep(10);
    }
    waveInReset(h);
    for (int i = 0; i < NB; i++) { waveInUnprepareHeader(h, hdrs[i], WH); Marshal.FreeHGlobal(hdrs[i]); Marshal.FreeHGlobal(bufs[i]); }
    waveInClose(h);
    var pcm = data.ToArray();
    using (var o = new System.IO.BinaryWriter(System.IO.File.Create(path))) {
      o.Write(Encoding.ASCII.GetBytes("RIFF")); o.Write(36 + pcm.Length); o.Write(Encoding.ASCII.GetBytes("WAVEfmt "));
      o.Write(16); o.Write((short)1); o.Write((short)2); o.Write(44100); o.Write(176400); o.Write((short)4); o.Write((short)16);
      o.Write(Encoding.ASCII.GetBytes("data")); o.Write(pcm.Length); o.Write(pcm);
    }
    Emit("recorded " + pcm.Length / 4 + " frames -> " + path);
    return pcm.Length > 0 ? 0 : 1;
  }
  public static int ZxFiles(string port) {      // the library: each file (the newest first), then the room
    if (!Open(port)) return 2; quiet = true;
    for (int i = 0; i < 200; i++) {
      var p = Ask(Zx(0x23, new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }), 0x23, 3000);
      if (p == null || p.Length < 10) { Emit("no answer"); Close(); return 1; }
      if (p[8] == 0) { Emit("free " + (p[9] | p[10] << 7) + " KB, " + (p[11] | p[12] << 7) + " KB the most for one file"); break; }
      var name = new System.Text.StringBuilder(); for (int k = 12; k < p.Length - 1; k++) name.Append((char)p[k]);
      Emit(i + " " + (p[8] == 1 ? "tape" : p[8] == 2 ? "snapshot" : p[8] == 4 ? "disk" : p[8] == 5 ? "map" : p[8] == 7 ? "rom" : p[8] == 8 ? "printout" : "file") + " " + (p[9] | p[10] << 7 | p[11] << 14) + " B " + name);
    }
    Close(); return 0;
  }
  public static int ZxDelete(string port, int i) {
    if (!Open(port)) return 2; quiet = true;
    var q = Ask(Zx(0x23, new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }), 0x23, 3000);   // (its name: deleted by it)
    if (q == null || q.Length < 10 || q[8] == 0) { Emit(q == null ? "no answer" : "no file " + i); Close(); return 1; }
    var body = new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }; var name = new System.Text.StringBuilder();
    for (int k = 12; k < q.Length - 1; k++) { body.Add(q[k]); name.Append((char)q[k]); }
    var p = Ask(Zx(0x24, body), 0x24, 5000);
    Emit(p == null ? "no answer" : (p[6] == 0 ? "deleted: " : "not deleted: ") + name); Close(); return p != null && p[6] == 0 ? 0 : 1;
  }
  public static int ZxSimple(string port, int cmd, string text) {
    if (!Open(port)) return 2; quiet = true;
    var body = new List<byte>();
    if (cmd == 0x14) {                            // (48, 128, +2, pentagon, +3, 16; or the number)
      string t = (text ?? "").ToLowerInvariant();
      body.Add((byte)(t.StartsWith("16") ? 5 : t.StartsWith("128") ? 1 : t == "+2" || t == "plus2" ? 2 : t.StartsWith("pent") ? 3 : t == "+3" || t == "plus3" || t == "+2a" || t == "plus2a" || t == "+2a/+3" ? 4 :
                      t.Length == 1 && t[0] >= '0' && t[0] <= '5' ? t[0] - '0' : 0));
    }
    else if (text != null) foreach (char c in text.Replace("\\n", "\n")) body.Add((byte)(c & 0x7F));
    var p = Ask(Zx((byte)cmd, body), (byte)cmd, 3000);
    Emit(p == null ? "no answer" : "ok");
    Close(); return p == null ? 1 : 0;
  }
  public static int ZxUpload(string port, string path, int kind) {
    var d = System.IO.File.ReadAllBytes(path);
    if (!Open(port)) return 2; quiet = true;
    var head = new List<byte> { (byte)kind, (byte)(d.Length & 0x7F), (byte)((d.Length >> 7) & 0x7F), (byte)((d.Length >> 14) & 0x7F) };
    foreach (char c in System.IO.Path.GetFileName(path)) { if (head.Count >= 100) break; head.Add((byte)(c >= 32 && c < 127 ? c : '_')); }   // (its name in the library)
    var p = Ask(Zx(0x20, head), 0x20, 30000);       // (the library may be compacted first: seconds)
    if (p == null || p.Length < 8 || p[6] != 0) { Emit("refused (" + (p == null ? "no answer" : p[6] == 2 ? "no room: delete a file" : p[6].ToString()) + ")"); Close(); return 1; }
    int pieces = (d.Length + 447) / 448;
    for (int i = 0; i < pieces; i++) {
      var chunk = new List<byte>(); for (int k = i * 448; k < Math.Min(d.Length, i * 448 + 448); k++) chunk.Add(d[k]);
      var body = new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }; body.AddRange(Pack7(chunk));
      byte[] a = null;
      for (int tries = 0; tries < 4 && a == null; tries++) a = Ask(Zx(0x21, body), 0x21, 1500);
      if (a == null || a.Length < 10 || a[8] != 0) { Emit("piece " + i + " not taken"); Close(); return 1; }
    }
    p = Ask(Zx(0x22, null), 0x22, 5000);
    Emit(p == null ? "no answer at the end" : (p[6] == 0 ? "loaded: " : "not loaded (" + p[6] + "): ") + d.Length + " B in " + pieces + " pieces");
    Close(); return p != null && p[6] == 0 ? 0 : 1;
  }
  static readonly string[] BUTTONS = { "OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC" };
  static readonly string[] KNOBS = { "SELECT", "ALGORITHM", "K1", "K2", "K3", "K4", "PRESETS" };
  public static int ZxButton(string port, string name, int ms) {
    int b = Array.IndexOf(BUTTONS, name.ToUpperInvariant());
    if (b < 0) { Emit("buttons: " + string.Join(" ", BUTTONS)); return 2; }
    if (!Open(port)) return 2; quiet = true;
    var p = Ask(Zx(0x16, new List<byte> { (byte)b, (byte)(ms & 0x7F), (byte)((ms >> 7) & 0x7F) }), 0x16, 3000);
    Emit(p == null ? "no answer" : "ok"); Close(); return p == null ? 1 : 0;
  }
  public static int ZxNote(string port, int note, int ms) {
    if (note < 0 || note > 26) { Emit("note keys: 0 (F3) .. 26 (G5)"); return 2; }
    if (!Open(port)) return 2; quiet = true;
    var p = Ask(Zx(0x18, new List<byte> { (byte)note, (byte)(ms & 0x7F), (byte)((ms >> 7) & 0x7F) }), 0x18, 3000);
    Emit(p == null ? "no answer" : "ok"); Close(); return p == null ? 1 : 0;
  }
  public static int ZxKnob(string port, string name, int clicks) {
    int k = Array.IndexOf(KNOBS, name.ToUpperInvariant());
    if (k < 0 || clicks < -64 || clicks > 63) { Emit("knobs: " + string.Join(" ", KNOBS) + "; clicks -64..63"); return 2; }
    if (!Open(port)) return 2; quiet = true;
    var p = Ask(Zx(0x17, new List<byte> { (byte)k, (byte)(clicks & 0x7F) }), 0x17, 3000);
    Emit(p == null ? "no answer" : "ok"); Close(); return p == null ? 1 : 0;
  }
  public static int ZxShot(string port, string outPath) { return ZxRead(port, outPath, 0x30, 6960); }
  public static int ZxLayout(string port) {   // the library's blocks, a character each: the file's list number (a-z after 9), . free, | the regions' edge
    if (!Open(port)) return 2; quiet = true;
    var p = Ask(Zx(0x27, new List<byte>()), 0x27, 3000);
    if (p == null || p.Length < 9) { Emit("no answer"); Close(); return 1; }
    int total = p[p.Length - 3] | p[p.Length - 2] << 7, n = (p.Length - 9) / 4; var map = new char[total];
    for (int b = 0; b < total; b++) map[b] = '.';
    for (int i = 0; i < n; i++) {
      int kind = p[6 + 4 * i], first = p[7 + 4 * i] | p[8 + 4 * i] << 7, blocks = p[9 + 4 * i];
      char c = kind == 3 ? 'S' : i < 10 ? (char)('0' + i) : (char)('a' + i - 10);
      for (int b = first; b < first + blocks && b < total; b++) map[b] = c;
      Emit(i + ": kind " + kind + ", blocks " + first + "-" + (first + blocks - 1));
    }
    var s = new string(map); Emit(s.Substring(0, 77) + "|" + s.Substring(77));
    Close(); return 0;
  }
  public static int ZxGet(string port, int i, string outPath) {   // the library's file i (as -ZxFiles lists it), its bytes
    if (!Open(port)) return 2; quiet = true;
    var q = Ask(Zx(0x23, new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }), 0x23, 3000);
    if (q == null || q.Length < 10 || q[8] == 0) { Emit(q == null ? "no answer" : "no file " + i); Close(); return 1; }
    int size = q[9] | q[10] << 7 | q[11] << 14; var name = new System.Text.StringBuilder();
    for (int k = 12; k < q.Length - 1; k++) name.Append((char)q[k]);
    if (string.IsNullOrEmpty(outPath)) outPath = name.ToString();
    var all = new List<byte>();
    for (int k = 0; k < 1000; k++) {
      var p = Ask(Zx(0x26, new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7), (byte)(k & 0x7F), (byte)(k >> 7) }), 0x26, 3000);
      if (p == null || p.Length < 9) { Emit("piece " + k + ": no answer"); Close(); return 1; }
      all.AddRange(Unpack7(p, 9, p.Length - 1));
      if (p[8] == 0) break;
    }
    if (all.Count != size) { Emit("cut short: " + all.Count + " of " + size + " B"); Close(); return 1; }
    System.IO.File.WriteAllBytes(outPath, all.ToArray());
    Emit(name + ": " + size + " B -> " + outPath); Close(); return 0;
  }
  public static int ZxLcd(string port, string outPath) { return ZxRead(port, outPath, 0x31, 115200); }
  public static int ZxSave(string port, string outPath) { return ZxRead(port, outPath, 0x32, int.MaxValue); }
  static int ZxRead(string port, string outPath, byte cmd, int size) {
    if (!Open(port)) return 2; quiet = true;
    var all = new List<byte>();
    bool done = false;
    for (int i = 0; i < 400; i++) {
      var p = Ask(Zx(cmd, new List<byte> { (byte)(i & 0x7F), (byte)(i >> 7) }), cmd, 3000);
      if (p == null || p.Length < 10) { Emit("piece " + i + ": no answer"); Close(); return 1; }
      all.AddRange(Unpack7(p, 9, p.Length - 1));
      if (p[8] == 0) { done = true; break; }
    }
    var f = all.GetRange(0, Math.Min(all.Count, size)).ToArray();
    System.IO.File.WriteAllBytes(outPath, f);
    Emit((cmd == 0x31 ? "the LCD: " : cmd == 0x32 ? "the snapshot (.z80): " : "frame: ") + f.Length + " B -> " + outPath);
    Close(); return done && (size == int.MaxValue || f.Length == size) ? 0 : 1;
  }
}
