"""mkpdf.py - PDF files made for the tests: mkpdf.py DIR. Nothing but Python's
own library. Pages carry blocks of plain colour at places the tests know."""
import hashlib, os, random, struct, sys, zlib

class Pdf:
    def __init__(self):
        self.objects = {}
        self.n = 0
    def new(self, body=None):
        self.n += 1
        self.objects[self.n] = body
        return self.n
    def set(self, n, body): self.objects[n] = body
    def stream(self, data, extra="", pack=True):
        if isinstance(data, str): data = data.encode("latin-1")
        if pack: data, extra = zlib.compress(data), extra + " /Filter /FlateDecode"
        return self.new((extra, data))
    def write(self, path, root, info=None, key=None, trailer="", break_xref=False):
        out, at = bytearray(b"%PDF-1.7\n%\xe2\xe3\xcf\xd3\n"), {}
        for n, b in self.objects.items():
            at[n] = len(out)
            if isinstance(b, tuple):
                data = rc4(hashlib.md5(key + struct.pack("<I", n)[:3] + b"\0\0").digest()[:len(key) + 5], b[1]) if key else b[1]
                out += b"%d 0 obj\n<< /Length %d %s >>\nstream\n" % (n, len(data), b[0].encode("latin-1")) + data + b"\nendstream\nendobj\n"
            else: out += b"%d 0 obj\n%s\nendobj\n" % (n, b.encode("latin-1"))
        x = len(out)
        out += b"xref\n0 %d\n0000000000 65535 f \n" % (self.n + 1)
        for n in range(1, self.n + 1): out += b"%010d 00000 n \n" % (at[n] + (7777 if break_xref else 0))
        out += b"trailer\n<< /Size %d /Root %d 0 R %s %s >>\nstartxref\n%d\n%%%%EOF\n" % (
            self.n + 1, root, b"/Info %d 0 R" % info if info else b"", trailer.encode("latin-1"), x)
        open(path, "wb").write(out)

def rc4(key, data):
    s, j, out = list(range(256)), 0, bytearray()
    for i in range(256):
        j = (j + s[i] + key[i % len(key)]) & 255
        s[i], s[j] = s[j], s[i]
    i = j = 0
    for b in data:
        i = (i + 1) & 255
        j = (j + s[i]) & 255
        s[i], s[j] = s[j], s[i]
        out.append(b ^ s[(s[i] + s[j]) & 255])
    return bytes(out)

COLORS = [(0.8, 0, 0), (0, 0.6, 0), (0, 0, 0.8), (0.8, 0.6, 0), (0.6, 0, 0.6), (0, 0.6, 0.6)]
WORDS = "river stone lamp garden window silver morning paper quiet engine letter harbour".split()

def content(i, w, h, lines=20, special=""):
    """A block of the page's colour at the top left (x 40..240, 40..100 from
    the top), its number, and lines of words."""
    r = random.Random(i)
    c = "%g %g %g rg 40 %g 200 60 re f 0 g\nBT /F1 24 Tf 260 %g Td (Page %d) Tj ET\n" % (*COLORS[i % 6], h - 100, h - 80, i + 1)
    c += "BT /F1 12 Tf 14 TL 40 %g Td\n" % (h - 140)
    for l in range(lines): c += "(%s) Tj T*\n" % " ".join(r.choice(WORDS) for _ in range(9))
    if special: c += "(%s) Tj T*\n" % special
    return c + "ET\n"

def book(path, count, sizes=((612, 792),), rotate=(0,), special={}, chapters=(), links={}, key=None, trailer="", **kw):
    p = Pdf()
    root, pages, font = p.new(), p.new(), p.new("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>")
    kids = [p.new() for _ in range(count)]
    for i, k in enumerate(kids):
        w, h = sizes[i % len(sizes)]
        s = p.stream(content(i, w, h, special=special.get(i, "")))
        notes = ""
        for x0, y0, x1, y1, what in links.get(i, ()):       # from the top
            do = "/Dest [%d 0 R /XYZ 0 %g 0]" % (kids[what[0]], sizes[what[0] % len(sizes)][1] - what[1]) if isinstance(what, tuple) \
                else "/A << /S /URI /URI (%s) >>" % what
            notes += "<< /Type /Annot /Subtype /Link /Border [0 0 0] /Rect [%g %g %g %g] %s >> " % (x0, h - y1, x1, h - y0, do)
        p.set(k, "<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %g %g] /Rotate %d /Contents %d 0 R /Resources << /Font << /F1 %d 0 R >> >> /Annots [%s] >>"
              % (pages, w, h, rotate[i % len(rotate)], s, font, notes))
    p.set(pages, "<< /Type /Pages /Count %d /Kids [%s] >>" % (count, " ".join("%d 0 R" % k for k in kids)))
    outline = ""
    if chapters:
        top, ids = p.new(), [p.new() for _ in chapters]
        for j, (title, page, sub) in enumerate(chapters):
            subs = [p.new() for _ in sub]
            for m, (st, sp) in enumerate(sub):
                p.set(subs[m], "<< /Title (%s) /Parent %d 0 R /Dest [%d 0 R /Fit] %s %s >>" % (st, ids[j], kids[sp],
                      "/Prev %d 0 R" % subs[m - 1] if m else "", "/Next %d 0 R" % subs[m + 1] if m + 1 < len(subs) else ""))
            p.set(ids[j], "<< /Title (%s) /Parent %d 0 R /Dest [%d 0 R /Fit] %s %s %s >>" % (title, top, kids[page],
                  "/Prev %d 0 R" % ids[j - 1] if j else "", "/Next %d 0 R" % ids[j + 1] if j + 1 < len(ids) else "",
                  "/First %d 0 R /Last %d 0 R /Count %d" % (subs[0], subs[-1], len(subs)) if subs else ""))
        p.set(top, "<< /Type /Outlines /First %d 0 R /Last %d 0 R /Count %d >>" % (ids[0], ids[-1], len(ids)))
        outline = "/Outlines %d 0 R" % top
    p.set(root, "<< /Type /Catalog /Pages %d 0 R %s >>" % (pages, outline))
    info = None if key else p.new("<< /Title (The test book) /Author (mkpdf) >>")
    p.write(path, root, info, key, trailer, **kw)

def locked(path, password):
    """40-bit RC4, revision 2: PDF 1.7, 7.6.3."""
    pad = bytes.fromhex("28BF4E5E4E758A4164004E56FFFA01082E2E00B6D0683E802F0CA9FE6453697A")
    pw = (password.encode() + pad)[:32]
    o = rc4(hashlib.md5(pw).digest()[:5], pw)
    ident = b"0123456789abcdef"
    key = hashlib.md5(pw + o + struct.pack("<i", -4) + ident).digest()[:5]
    u = rc4(key, pad)
    book(path, 3, key=key, special={0: "the secret is out"}, trailer="/ID [<%s> <%s>] /Encrypt << /Filter /Standard /V 1 /R 2 /P -4 /O <%s> /U <%s> >>"
         % (ident.hex(), ident.hex(), o.hex(), u.hex()))

def pictures(path):
    """Shades, see-through colours, pictures, a page with a hard clip."""
    p = Pdf()
    root, pages = p.new(), p.new()
    raw = bytes(v for y in range(200) for x in range(300) for v in ((x * 255 // 299), (y * 255 // 199), (x ^ y) & 255))
    rgb = p.stream(raw, "/Type /XObject /Subtype /Image /Width 300 /Height 200 /BitsPerComponent 8 /ColorSpace /DeviceRGB")
    cmyk = p.stream(bytes(v for y in range(64) for x in range(64) for v in (x * 4, y * 4, 0, 40)),
                    "/Type /XObject /Subtype /Image /Width 64 /Height 64 /BitsPerComponent 8 /ColorSpace /DeviceCMYK")
    shade = p.new("<< /ShadingType 3 /ColorSpace /DeviceRGB /Coords [300 300 0 300 300 200] /Extend [true true] "
                  "/Function << /FunctionType 2 /Domain [0 1] /C0 [1 1 0] /C1 [0.1 0 0.5] /N 1 >> >>")
    c1 = p.stream("q 400 0 0 266 100 480 cm /I Do Q q 200 0 0 200 100 200 cm /K Do Q "
                  "/G gs 1 0 0 rg 250 250 200 200 re f 0 0 1 rg 350 150 200 200 re f")
    c2 = p.stream("q 100 100 m 500 200 l 300 700 l h W n /S sh Q 3 w 0 0.5 0 RG 100 100 m 200 700 400 0 500 700 c S")
    res = "/Resources << /XObject << /I %d 0 R /K %d 0 R >> /Shading << /S %d 0 R >> /ExtGState << /G << /ca 0.5 /BM /Multiply >> >> >>" % (rgb, cmyk, shade)
    kids = [p.new("<< /Type /Page /Parent %d 0 R /MediaBox [0 0 612 792] /Contents %d 0 R %s >>" % (pages, c, res)) for c in (c1, c2)]
    p.set(pages, "<< /Type /Pages /Count 2 /Kids [%d 0 R %d 0 R] >>" % tuple(kids))
    p.set(root, "<< /Type /Catalog /Pages %d 0 R >>" % pages)
    p.write(path, root)

def slow(path):
    """Page 1 would take hours: forms that use forms. Page 2 is plain."""
    p = Pdf()
    root, pages = p.new(), p.new()
    inner = p.stream("0.5 g 0 0 500 500 re f " * 50, "/Type /XObject /Subtype /Form /BBox [0 0 612 792]")
    for _ in range(9):
        inner = p.stream("/X Do " * 40, "/Type /XObject /Subtype /Form /BBox [0 0 612 792] /Resources << /XObject << /X %d 0 R >> >>" % inner)
    a, b = p.stream("/X Do"), p.stream("0 0.6 0 rg 40 692 200 60 re f")
    kids = [p.new("<< /Type /Page /Parent %d 0 R /MediaBox [0 0 612 792] /Contents %d 0 R /Resources << /XObject << /X %d 0 R >> >> >>" % (pages, c, inner)) for c in (a, b)]
    p.set(pages, "<< /Type /Pages /Count 2 /Kids [%d 0 R %d 0 R] >>" % tuple(kids))
    p.set(root, "<< /Type /Catalog /Pages %d 0 R >>" % pages)
    p.write(path, root)

def main(d):
    os.makedirs(d, exist_ok=True)
    at = lambda n: os.path.join(d, n)
    book(at("book.pdf"), 12, special={4: "a needle in the hay", 9: "Needle again and a n\\351edle"},
         chapters=[("One", 0, []), ("Two", 3, [("Two and a half", 5)]), ("Three", 8, [])],
         links={0: [(40, 40, 240, 100, (6, 300)), (260, 50, 360, 80, "https://example.com/a?b=1"), (400, 50, 500, 80, "file:///etc/passwd")]})
    book(at("mixed.pdf"), 9, sizes=((612, 792), (1684, 1190), (300, 200)), rotate=(0, 0, 0, 90))
    book(at("long.pdf"), 3000, special={2500: "a needle far away"})
    book(at("broken.pdf"), 5, break_xref=True)
    book(at("huge.pdf"), 2, sizes=((14400, 14400),))
    locked(at("locked.pdf"), "open sesame")
    pictures(at("pictures.pdf"))
    slow(at("slow.pdf"))
    whole = open(at("book.pdf"), "rb").read()
    open(at("cut.pdf"), "wb").write(whole[:len(whole) * 2 // 3])
    open(at("empty.pdf"), "wb").close()
    open(at("text.pdf"), "w").write("This is not a PDF file.\n" * 50)
    r = random.Random(7)                        # bytes changed here and there
    for i in range(12):
        b = bytearray(open(at(("book.pdf", "pictures.pdf", "locked.pdf")[i % 3]), "rb").read())
        for _ in range(2 + 6 * i): b[r.randrange(len(b))] = r.randrange(256)
        open(at("bad%d.pdf" % i), "wb").write(b)

if __name__ == "__main__": main(sys.argv[1])
