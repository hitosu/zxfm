# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Vasily Kazantsev
"""tools/build_manual.py: ZX/FM OWNER'S MANUAL (specs/manual.md): manual/src's chapters, the screenshots drawn by
ZX/FM's own code (tools/manual_shots.js on the emulator's WebAssembly), the FM-1 drawn from panel/layout.js
(tools/manual_panel.py); built twice: the page, dist/manual/manual.html, and the print page, build/manual/print.html,
which --pdf prints to dist/manual/zxfm-manual.pdf (twice: the contents' and the index's page numbers from the first
print; the dates and the tagged structure's node ids pinned, so the same sources give the same bytes).

    python3 -I tools/build_manual.py [--pdf] [--work DIR]   (from zxfm/, after python3 -I emulator/build.py)

  --work DIR   both pages and the PDF into DIR instead of dist/manual/ and build/manual/ (the tests)

Checks: every figure's screenshot made, every key the text names on the drawing, every link inside a page leads
somewhere, every id once; written into dist/, tools/check_dist.py over it (only ZX/FM's own work there: no ROM).
Needs node; --pdf a headless Chrome (CHROME names another) and pdfinfo (poppler)."""
import argparse
import base64
import bisect
import html
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import manual_panel  # noqa: E402

MAN = ROOT / "manual"
VERSION = (ROOT / "fw" / "VERSION").read_text(encoding="utf-8").strip()     # (the cover's and the header's: fw/VERSION)
WORK = ROOT / "build" / "manual"                        # (the screenshots, the demo tape, the print page, Chrome's)
DIST = ROOT / "dist" / "manual"
SHOTS = WORK / "shots"
WASM = ROOT / "build" / "emulator" / "zxfm.wasm"
TITLE = "ZX/FM OWNER'S MANUAL"
LICENCE = "<!-- SPDX-License-Identifier: GPL-3.0-only\n     Copyright (C) 2026 Vasily Kazantsev -->\n"
GROUPS = [("00", "START"), ("05", "USING ZX/FM"), ("A", "REFERENCE")]
PANEL_SCREEN = "demo"                                   # what the FM-1 drawn beside the text shows on its screen
PDF_NAME = "zxfm-manual.pdf"                            # the PDF, beside the page (the header's DOWNLOAD PDF MANUAL)


class BuildError(Exception):
    pass


def _newest(paths):
    return max((p.stat().st_mtime for p in paths if p.is_file()), default=0)


def sources():
    return list((MAN / "src").glob("*.html")) + [MAN / "web.css", MAN / "print.css", MAN / "manual.js",
                                                 Path(__file__), ROOT / "tools" / "manual_panel.py"]


def stamp_time():
    """the build's time: SOURCE_DATE_EPOCH, else the newest of what the manual is made of"""
    t = os.environ.get("SOURCE_DATE_EPOCH")
    return int(float(t)) if t is not None else int(_newest(sources()))


# ------------------------------------------------------------------------------------------------- screenshots ---
def make_shots():
    if not WASM.exists():
        raise BuildError("no %s: python3 -I emulator/build.py first" % WASM.relative_to(ROOT))
    if SHOTS.exists():                                  # (made anew: a figure without its shot fails, not an old one)
        shutil.rmtree(SHOTS)
    SHOTS.mkdir(parents=True, exist_ok=True)
    tap = WORK / "zxfm-demo.tap"
    subprocess.run(["python3", "-I", str(ROOT / "tools" / "zxfm_demo.py"), str(tap)], check=True,
                   stdout=subprocess.DEVNULL)
    progs = WORK / "programs"                          # (PT/FM/ZX's chapter: its tape and map, built)
    subprocess.run(["python3", "-I", str(ROOT / "programs" / "build.py")], check=True, stdout=subprocess.DEVNULL)
    if progs.exists():
        shutil.rmtree(progs)
    progs.mkdir(parents=True)
    for n in ("PTFMZX.TAP", "PTFMZX.ZXMAP"):
        shutil.copyfile(ROOT / "build" / "programs" / n, progs / n)
    r = subprocess.run(["node", "--single-threaded", str(ROOT / "tools" / "manual_shots.js"), str(WASM), str(tap),
                        str(SHOTS), str(progs)], capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode:
        raise BuildError("the screenshots failed:\n" + r.stdout + r.stderr)


def shot_ids():
    return sorted(p.stem for p in SHOTS.glob("*.png"))


def read_png(path):
    """a screenshot as manual_shots.js writes it (8-bit RGB, no interlace, each row filter 0): w, h, its RGB bytes"""
    data = path.read_bytes()
    w, h, depth, ctype, _, _, lace = struct.unpack(">IIBBBBB", data[16:29])
    if data[12:16] != b"IHDR" or depth != 8 or ctype != 2 or lace:
        raise BuildError("%s: not a PNG the screenshots program writes" % path)
    idat, p = b"", 8
    while p < len(data):
        n, kind = struct.unpack(">I4s", data[p:p + 8])
        if kind == b"IDAT":
            idat += data[p + 8:p + 8 + n]
        p += 12 + n
    raw = zlib.decompress(idat)
    row = 1 + w * 3
    if any(raw[y * row] for y in range(h)):
        raise BuildError("%s: a row filtered: not a PNG the screenshots program writes" % path)
    return w, h, b"".join(raw[y * row + 1:(y + 1) * row] for y in range(h))


def png(w, h, rgb, scale=2):
    """an RGB image as PNG, each pixel scale x scale (the screen's pixels kept sharp)"""
    rows = []
    for y in range(h):
        line = rgb[y * w * 3:(y + 1) * w * 3]
        wide = b"".join(line[x * 3:x * 3 + 3] * scale for x in range(w))
        rows += [b"\0" + wide] * scale

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))


_SHOT = {}


def shot_png(sid):
    """a screenshot as a data: URI, at twice its size, in its colours (the page and the PDF alike)"""
    if sid not in _SHOT:
        _SHOT[sid] = "data:image/png;base64," + base64.b64encode(png(*read_png(SHOTS / (sid + ".png")))).decode()
    return _SHOT[sid]


# ---------------------------------------------------------------------------------------------------- chapters ---
def chapters(src):
    out = []
    for f in sorted(Path(src).glob("*.html")):
        text = f.read_text(encoding="utf-8")
        text = re.sub(r"\A\s*<!--.*?-->\s*", "", text, flags=re.S)
        m = re.match(r'<section class="chapter" id="([a-z0-9-]+)" data-kind="(front|basics|screen|appendix)">\s*'
                     r"<h2>(.*?)</h2>", text, flags=re.S)
        if not m:
            raise BuildError("%s: does not start with its chapter's <section> and <h2>" % f.name)
        pre = f.name.split("-")[0]
        num = "" if pre in ("00", "Z") else (str(int(pre)) if pre.isdigit() else pre)
        out.append(dict(file=f.name, pre=pre, id=m.group(1), kind=m.group(2), num=num,
                        title=re.sub(r"<[^>]+>", "", m.group(3)).strip(), html=text))
    # the shortcuts: a topic's key tables copied in where a fragment says <div data-keys-from="TOPIC"></div>
    tables = {}
    for ch in out:
        for t in re.finditer(r'<section class="topic" id="([a-z0-9-]+)">(.*?)</section>', ch["html"], re.S):
            k = "\n".join(re.findall(r'<table class="keys">.*?</table>', t.group(2), flags=re.S))
            if k:
                tables[t.group(1)] = k

    def copy(fname, m):
        if m.group(1) not in tables:
            raise BuildError('%s: <div data-keys-from="%s">: that topic has no key tables' % (fname, m.group(1)))
        return tables[m.group(1)]
    for ch in out:
        ch["html"] = re.sub(r'<div data-keys-from="([a-z0-9-]+)"></div>', lambda m: copy(ch["file"], m), ch["html"])
    return out


def _attr(s):
    return html.escape(s, quote=True)


def _plain(s):
    return html.unescape(re.sub(r"<[^>]+>", "", s)).strip()


KBD = re.compile(r'<kbd(?: class="([nz])")?>(.*?)</kbd>', re.S)


def _targets(fname, cls, text):
    if cls == "z":                                      # (a key of the Spectrum's keyboard: none on the FM-1)
        return []
    try:
        return manual_panel.kbd_targets(cls or "", _plain(text))
    except KeyError as e:
        raise BuildError("%s: <kbd%s>%s</kbd>: %s" % (fname, ' class="%s"' % cls if cls else "", text, e.args[0]))


def _lit(ids):
    return ' data-k="%s" tabindex="0"' % " ".join(dict.fromkeys(ids))


def keys(fname, s):
    """data-k (the drawing's elements to light) on every key outside a combination, every combination and every key
    table row"""
    held = []

    def combo(m):
        ids = [i for k in KBD.finditer(m.group(1)) for i in _targets(fname, k.group(1), k.group(2))]
        held.append('<span class="combo"%s>%s</span>' % (_lit(ids), m.group(1)))
        return "\0%d\0" % (len(held) - 1)
    s = re.sub(r'<span class="combo">(.*?)</span>', combo, s, flags=re.S)

    def row(m):
        cell = re.match(r"\s*<t[dh][^>]*>(.*?)</t[dh]>", m.group(2), flags=re.S)
        inner = re.sub("\0(\\d+)\0", lambda c: held[int(c.group(1))], cell.group(1)) if cell else ""
        ids = [i for k in KBD.finditer(inner) for i in _targets(fname, k.group(1), k.group(2))]
        if not ids:
            raise BuildError("%s: a key table row names no key of the FM-1: %s" % (fname, _plain(m.group(2))[:80]))
        return "<tr%s%s>%s</tr>" % (m.group(1), _lit(ids), m.group(2))

    def table(m):
        body = re.sub(r"<thead>.*?</thead>", lambda h: h.group(0).replace("<tr", "<tr data-head"), m.group(0), flags=re.S)
        body = re.sub(r"<tr(?! data-head)([^>]*)>(.*?)</tr>", row, body, flags=re.S)
        return body.replace("<tr data-head", "<tr")
    s = re.sub(r'<table class="keys">.*?</table>', table, s, flags=re.S)

    def one(m):
        ids = _targets(fname, m.group(1), m.group(2))
        cls = ' class="%s"' % m.group(1) if m.group(1) else ""
        return "<kbd%s%s>%s</kbd>" % (cls, _lit(ids) if ids else "", m.group(2))
    s = KBD.sub(one, s)
    return re.sub("\0(\\d+)\0", lambda c: held[int(c.group(1))], s)


def figures(fname, s, target, ids):
    def shot(m):
        sid = m.group(1)
        if sid not in ids:
            raise BuildError('%s: <figure data-shot="%s">: the screenshots program made no such figure' % (fname, sid))
        cap = re.search(r"<figcaption>(.*?)</figcaption>", m.group(2), flags=re.S)
        alt = _plain(cap.group(1)) if cap else sid
        img = '<div class="lcd"><img data-shot="%s" src="%s" alt="%s" width="480" height="480"></div>' % (
            sid, shot_png(sid), _attr(alt))
        return '<figure class="shot" data-shot="%s">%s%s</figure>' % (sid, img, m.group(2))
    s = re.sub(r'<figure data-shot="([^"]+)">(.*?)</figure>', shot, s, flags=re.S)

    def panel(m):
        crop = m.group(2) or "full"
        screen = shot_png(PANEL_SCREEN) if crop == "full" and PANEL_SCREEN in ids and target == "web" else None
        try:
            svg = manual_panel.panel_svg("print" if target == "print" else "web", crop, m.group(1).split(), screen)
        except (KeyError, ValueError) as e:
            raise BuildError("%s: <figure data-panel>: %s" % (fname, e))
        return '<figure class="panel-fig">%s%s</figure>' % (svg, m.group(3))
    return re.sub(r'<figure data-panel="([^"]*)"(?: data-crop="(keys|full)")?>(.*?)</figure>', panel, s, flags=re.S)


def render(ch, target, ids):
    s = ch["html"].replace("{{BUILD}}", time.strftime("%Y-%m-%d", time.gmtime(stamp_time()))).replace("{{VERSION}}", VERSION)
    s = s.replace("<h2>", '<h2 data-num="%s">' % ch["num"], 1)
    s = keys(ch["file"], s)
    s = figures(ch["file"], s, target, ids)
    left = re.findall(r"\{\{[^}]*\}\}", s)
    if left:
        raise BuildError("%s: left unfilled: %s" % (ch["file"], left))
    return s


def topics(ch):
    return [(m.group(1), _plain(m.group(2)))
            for m in re.finditer(r'<section class="topic" id="([^"]+)">\s*<h3>(.*?)</h3>', ch["html"], flags=re.S)]


# ------------------------------------------------------------------------------------------------------- pages ---
def _group(pre):
    name = None
    for start, label in GROUPS:
        if (pre.isdigit() and start.isdigit() and int(pre) >= int(start)) or (not pre.isdigit() and not start.isdigit()):
            name = label
    return name


def web_page(chs, ids):
    toc, last = [], None
    for ch in chs:
        g = _group(ch["pre"])
        if g != last:
            toc.append('<li class="h">%s</li>' % g)
            last = g
        no = '<span class="n">%s</span>' % ch["num"] if ch["num"] else ""
        toc.append('<li class="c"><a href="#%s">%s%s</a>' % (ch["id"], no, html.escape(ch["title"])))
        sub = topics(ch)
        if sub:
            toc.append('<ul>%s</ul>' % "".join('<li><a href="#%s">%s</a></li>' % (t, html.escape(n)) for t, n in sub))
        toc.append("</li>")
    body = "\n".join(render(ch, "web", ids) for ch in chs)
    body = re.sub(r"<table\b.*?</table>", lambda m: '<div class="tw">%s</div>' % m.group(0), body, flags=re.S)   # (a
    # table wider than a phone scrolls in its own box, never the page)
    css = (MAN / "web.css").read_text(encoding="utf-8")
    js = (MAN / "manual.js").read_text(encoding="utf-8")
    return ("<!doctype html>\n" + LICENCE + '<html lang="en">\n<head>\n<meta charset="utf-8">\n'
            '<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">\n'
            "<title>%s</title>\n<style>\n%s\n</style>\n</head>\n<body class=\"manual\">\n"
            '<header class="mtop"><button class="menu" type="button" aria-label="Contents">&#9776;</button>'
            '<a class="mark home" href="https://hitosu.github.io/zxfm/" title="ZX/FM\'s page" aria-label="ZX/FM\'s page">ZX/FM</a><span class="mt">OWNER\'S MANUAL</span><span class="mv">VERSION %s</span>'
            '<a class="pdf" href="%s" download><span class="long">DOWNLOAD PDF MANUAL</span><span class="short">PDF'
            '</span></a></header>\n'
            '<nav class="side" aria-label="Contents"><input class="search" type="search" placeholder="Search the manual"'
            ' aria-label="Search the manual"><ul class="toc">%s</ul></nav>\n'
            '<main class="doc">\n%s\n</main>\n'
            '<aside class="pcol" aria-label="The FM-1"><div class="pstick">'
            '<button class="pfold" type="button" aria-expanded="true">HIDE THE FM-1</button>%s'
            '<p class="hint">Point at a key in the text, or a row of a key table: it lights here.</p>'
            '<div class="pshot" aria-live="polite"></div></div></aside>\n'
            "<script>\n%s\n</script>\n</body>\n</html>\n") % (
        TITLE, css, VERSION, PDF_NAME, "".join(toc), body,
        manual_panel.panel_svg("web", screen=shot_png(PANEL_SCREEN) if PANEL_SCREEN in ids else None, say=True), js)


def _index_key(term):
    """an index entry's place: case aside, a leading "the" or "a" aside"""
    return re.sub(r"^(the|a|an) ", "", term.lower())


def panel_names():
    """the panel's printed names: {name: the panel chapter's topic that shows it}"""
    L = manual_panel.layout()
    out = {k["name"]: "panel-knobs" for k in L["knobs"]}
    out.update({b["name"]: "panel-buttons" for b in L["buttons"]})
    return out


# words a reader looks up that no heading names: (term, the place that answers it)
INDEX_MORE = [("joystick", "keys-pages"), ("Kempston", "keys-pages"), ("reset", "panel-buttons"),
              ("volume", "panel-knobs"), ("toast", "panel-screen"), ("lights", "panel-leds"),
              ("messages", "messages"), ("update mode", "install"), ("shortcuts", "shortcuts")]


def index_terms(ch):
    """the print page's index entries of one chapter: its title, each topic's heading"""
    out = [(ch["title"], ch["id"])] if ch["kind"] != "front" else []
    out += [(n, t) for t, n in topics(ch)]
    if ch["id"] == "panel":
        out += [(name, tid) for name, tid in panel_names().items()]
    return out


def _page(pages, tid):
    if pages is None:
        return 0
    if tid not in pages:
        raise BuildError("the PDF has no page for #%s (a place the contents or the index points at)" % tid)
    return pages[tid]


def index_section(entries, pages, main=()):
    """the index: every entry once, its pages in order, each a link to its place, a chapter's start (main) in bold;
    before the PDF's first pass knows them, a page reads 000"""
    by = {}
    for term, tid in entries:
        e = by.setdefault(_index_key(term), {"term": term, "ids": []})
        if tid not in e["ids"]:
            e["ids"].append(tid)
    out, letter = [], None
    for key in sorted(by):
        e = by[key]
        first = key[:1].upper() if key[:1].isalpha() else "#"
        if first != letter:
            out.append('<li class="ih">%s</li>' % first)
            letter = first
        seen, refs = set(), []
        for tid in sorted(e["ids"], key=lambda t: _page(pages, t)):
            pg = str(_page(pages, tid)) if pages else "000"
            if pg not in seen or not pages:             # (the first pass links every place: each gets its page)
                seen.add(pg)
                refs.append(('<a href="#%s"><b>%s</b></a>' if tid in main else '<a href="#%s">%s</a>') % (tid, pg))
        out.append('<li>%s <span class="ipg">%s</span></li>' % (html.escape(e["term"]), ", ".join(refs)))
    return ('<section class="chapter index" id="index" data-kind="appendix"><h2 data-num="">Index</h2><ul>%s</ul>'
            '</section>' % "".join(out))


def print_page(chs, ids, pages=None):
    """the print page; pages (each id's page, from the PDF's first pass) fills the contents' and the index's numbers"""
    parts, contents, entries = [], [], []

    def pg(tid):
        return '<span class="pg" data-for="%s">%s</span>' % (tid, _page(pages, tid) if pages else "")
    for ch in chs:
        parts.append(render(ch, "print", ids))
        if ch["kind"] != "front":
            entries += index_terms(ch)
            contents.append('<li class="c"><a href="#%s"><span class="n">%s</span>%s</a>%s</li>' % (
                ch["id"], ch["num"], html.escape(ch["title"]), pg(ch["id"])))
            contents += ['<li class="t"><a href="#%s">%s</a>%s</li>' % (t, html.escape(n), pg(t)) for t, n in topics(ch)]
        if ch["kind"] == "front":
            parts.append("\0CONTENTS\0")                # (the contents after the front, once all are known)
    contents.append('<li class="c"><a href="#index"><span class="n"></span>Index</a>%s</li>' % pg("index"))
    entries += INDEX_MORE
    parts.append(index_section(entries, pages, {ch["id"] for ch in chs}))   # (last: its length moves no other page)
    body = "\n".join(parts).replace("\0CONTENTS\0", '<section class="contents" id="contents"><h2>Contents</h2><ol>'
                                    + "".join(contents) + "</ol></section>")
    css = (MAN / "print.css").read_text(encoding="utf-8")
    return ("<!doctype html>\n" + LICENCE + '<html lang="en">\n<head>\n<meta charset="utf-8">\n<title>%s</title>\n'
            "<style>\n%s\n</style>\n</head>\n<body class=\"print\">\n%s\n</body>\n</html>\n") % (TITLE, css, body)


def check(name, s):
    """every id once, every link inside the page to an id it has"""
    seen = set()
    for i in re.findall(r'\sid="([^"]+)"', s):
        if i in seen:
            raise BuildError("%s: the id %s twice" % (name, i))
        seen.add(i)
    for h in re.findall(r'href="#([^"]+)"', s):
        if h not in seen:
            raise BuildError("%s: a link to #%s, which is nowhere" % (name, h))


# --------------------------------------------------------------------------------------------------------- PDF ---
def print_pdf(page, pdf):
    """the print page printed by a headless Chrome (a profile of its own in build/manual/chrome)"""
    pdf.unlink(missing_ok=True)
    cmd = [os.environ.get("CHROME", "google-chrome"), "--headless=new", "--no-pdf-header-footer", "--no-first-run",
           "--disable-gpu", "--user-data-dir=" + str(WORK / "chrome"), "--print-to-pdf=" + str(pdf),
           page.resolve().as_uri()]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    except (OSError, subprocess.TimeoutExpired) as e:
        raise BuildError("--pdf: Chrome did not print: %s" % e)
    if r.returncode or not pdf.exists():
        raise BuildError("--pdf: Chrome did not print:\n" + r.stderr[-2000:])


DEST = re.compile(r'^\s*(\d+) \[.*\] "(.*)"$')


def pages_of(pdf):
    """each place's page: Chrome names a destination, with its page, for every id a link of the page points at
    (pdfinfo -dests lists them)"""
    try:
        out = subprocess.run(["pdfinfo", "-dests", str(pdf)], capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError) as e:
        raise BuildError("--pdf: pdfinfo -dests: %s" % e)
    return {m.group(2): int(m.group(1)) for m in map(DEST.match, out.splitlines()) if m}


def pin(data, when):
    """two builds of the same page byte for byte: the Info dates set to when, and the tagged structure's node ids
    (the page's DOM node numbers, different at every load) numbered again from 0 in their order (so the ID tree stays
    sorted); every rewrite keeps its length, so the cross-reference table stays right"""
    n = len(data)
    data = re.sub(rb"/(CreationDate|ModDate) \(D:\d{14}", lambda m: b"/%s (D:%s" % (m.group(1), when), data)
    nodes = {k: i for i, k in enumerate(sorted(set(re.findall(rb"\(node(\d{8})\)", data)), key=int))}
    data = re.sub(rb"\(node(\d{8})\)", lambda m: b"(node%08d)" % nodes[m.group(1)], data)
    if len(data) != n:
        raise BuildError("--pdf: pinning changed the PDF's length")
    return data


def page_links(data):
    """every link a plain jump to its page (/Dest [page /XYZ x y z]) instead of a named one, and the names' table
    taken out of the catalog: nothing a viewer could take for a look-up elsewhere (a PDF opened from a network share
    made one ask to connect). The cross-reference table follows the new lengths."""
    cat = re.search(rb"/Dests (\d+) 0 R\n", data)
    if not cat:
        return data
    obj = re.search(rb"\n%s 0 obj\n<<(.*?)>>\nendobj" % cat.group(1), data, flags=re.S)
    names = dict(re.findall(rb"/([^\s\[/]+) (\[\d+ 0 R /XYZ [^\]]*\])", obj.group(1)) if obj else [])
    edits = [(cat.start(), cat.end(), b"")]
    for m in re.finditer(rb"/Dest /([^\s/>]+)", data):
        if m.group(1) not in names:
            raise BuildError("--pdf: a link to %s, which the PDF does not place" % m.group(1).decode())
        edits.append((m.start(), m.end(), b"/Dest " + names[m.group(1)]))
    edits.sort()
    parts, pos, ends, shifts, delta = [], 0, [], [], 0
    for s, e, r in edits:
        parts += [data[pos:s], r]
        pos = e
        delta += len(r) - (e - s)
        ends.append(e)
        shifts.append(delta)
    parts.append(data[pos:])
    new = bytearray(b"".join(parts))

    def moved(off):                                     # (an object's offset: never inside an edit)
        i = bisect.bisect_right(ends, off)
        return off + (shifts[i - 1] if i else 0)
    sx = re.search(rb"startxref\n(\d+)\n%%EOF\s*$", data)
    xref = int(sx.group(1)) if sx else -1
    if data[xref:xref + 5] != b"xref\n":
        raise BuildError("--pdf: the PDF's cross-reference table is not where its end says")
    p = moved(xref) + 5
    while True:
        m = re.match(rb"(\d+) (\d+)\r?\n", bytes(new[p:p + 32]))
        if not m:
            break                                       # (the trailer)
        p += m.end()
        for _ in range(int(m.group(2))):
            if new[p + 17:p + 18] == b"n":
                new[p:p + 10] = b"%010d" % moved(int(new[p:p + 10]))
            p += 20
    end = re.search(rb"startxref\n(\d+)\n%%EOF\s*$", new)
    return bytes(new[:end.start(1)]) + b"%d" % moved(xref) + bytes(new[end.end(1):])


def make_pdf(chs, ids, prn_out, pdf_out):
    """two passes: the first finds each place's page, the second prints them in the contents and the index; a place
    on another page in the second fails the build"""
    tmp = WORK / "pass.pdf"
    WORK.mkdir(parents=True, exist_ok=True)
    print_pdf(prn_out, tmp)
    first = pages_of(tmp)
    prn_out.write_text(print_page(chs, ids, first), encoding="utf-8")
    print_pdf(prn_out, tmp)
    second = pages_of(tmp)
    used = set(re.findall(r'href="#([^"]+)"', prn_out.read_text(encoding="utf-8")))
    moved = sorted(k for k in used if first.get(k) != second.get(k))
    if moved:
        raise BuildError("--pdf: places moved between the passes: %s" % ", ".join(
            "#%s %s -> %s" % (k, first.get(k), second.get(k)) for k in moved[:8]))
    when = time.strftime("%Y%m%d%H%M%S", time.gmtime(stamp_time())).encode()
    pdf_out.write_bytes(page_links(pin(tmp.read_bytes(), when)))
    info = subprocess.run(["pdfinfo", str(pdf_out)], capture_output=True, text=True).stdout
    m = re.search(r"^Pages:\s+(\d+)", info, flags=re.M)
    return int(m.group(1)) if m else 0


def shown(p):
    p = p.resolve()
    return p.relative_to(ROOT) if p.is_relative_to(ROOT) else p


def main():
    ap = argparse.ArgumentParser(description="ZX/FM's manual: dist/manual/manual.html (and its PDF)")
    ap.add_argument("--pdf", action="store_true")
    ap.add_argument("--work", type=Path)
    a = ap.parse_args()
    try:
        make_shots()
        ids = shot_ids()
        chs = chapters(MAN / "src")
        web_out = a.work / "manual.html" if a.work else DIST / "manual.html"
        prn_out = a.work / "print.html" if a.work else WORK / "print.html"
        web, prn = web_page(chs, ids), print_page(chs, ids)
        check("the page", web)
        check("the print page", prn)
        for p, t in ((web_out, web), (prn_out, prn)):
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(t, encoding="utf-8")
        print("manual: %d chapters, %d topics, %d screenshots, %d KB -> %s" % (
            len(chs), sum(len(topics(c)) for c in chs), web.count('<figure class="shot"'), len(web.encode()) // 1024,
            shown(web_out)))
        if a.pdf:
            pdf_out = (a.work if a.work else DIST) / PDF_NAME
            n = make_pdf(chs, ids, prn_out, pdf_out)
            print("PDF: %d KB, %d pages -> %s" % (pdf_out.stat().st_size // 1024, n, shown(pdf_out)))
    except BuildError as e:
        print("build_manual:", e)
        sys.exit(1)
    if not a.work:
        subprocess.run(["python3", "-I", str(ROOT / "tools" / "check_dist.py")], check=True)


if __name__ == "__main__":
    main()
