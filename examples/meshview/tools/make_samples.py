#!/usr/bin/env python3
"""Make meshview's sample models, one in each format it reads:

  samples/knot.obj    a torus knot and a textured plinth (knot.mtl, checker.png)
  samples/flag.md2    a flag on a pole, two animations (skin flag.pcx)
  samples/house.fbx   binary FBX 7.4: two models, materials, a texture

    python3 tools/make_samples.py [outdir]      (default: samples)

Only the standard library is used. The models are made from formulas,
so they are the project's own.
"""
import math
import os
import struct
import sys
import zlib

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "samples")
ASCII_FBX = "--ascii-fbx" in sys.argv          # also write house_ascii.fbx (for tests)
RAW_FBX = "--raw-fbx" in sys.argv              # arrays not zlib-packed (for tests)
os.makedirs(OUT, exist_ok=True)


def path(name):
    return os.path.join(OUT, name)


# ---- checker.png -----------------------------------------------------------

def write_png(name, w, h, pixel):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixel(x, y))

    def chunk(kind, data):
        c = struct.pack(">I", len(data)) + kind + data
        return c + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    with open(path(name), "wb") as f:
        f.write(png)


def checker(x, y):
    a = ((x // 8) + (y // 8)) % 2
    edge = x % 8 == 0 or y % 8 == 0
    if edge:
        return (60, 62, 70)
    return (220, 214, 196) if a else (150, 120, 90)


write_png("checker.png", 64, 64, checker)

# ---- knot.obj --------------------------------------------------------------


def knot_point(t, p=2, q=3):
    r = 2 + math.cos(q * t)
    return (r * math.cos(p * t), math.sin(q * t), r * math.sin(p * t))


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    l = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2) or 1
    return (a[0] / l, a[1] / l, a[2] / l)


SEG, SIDES, TUBE = 160, 14, 0.42
lines = ["# meshview sample: a (2,3) torus knot on a plinth",
         "mtllib knot.mtl", "o knot", "usemtl knot"]
verts, normals, uvs = [], [], []
for i in range(SEG):
    t = 2 * math.pi * i / SEG
    c = knot_point(t)
    tangent = norm(sub(knot_point(t + 0.001), knot_point(t - 0.001)))
    side = norm(cross(tangent, (0, 1, 0)))
    up = cross(side, tangent)
    for j in range(SIDES):
        a = 2 * math.pi * j / SIDES
        n = tuple(math.cos(a) * side[k] + math.sin(a) * up[k] for k in range(3))
        verts.append(tuple(c[k] + TUBE * n[k] + (1.6 if k == 1 else 0) for k in range(3)))
        normals.append(n)
for v in verts:
    lines.append("v %.5f %.5f %.5f" % v)
for n in normals:
    lines.append("vn %.5f %.5f %.5f" % n)
lines.append("vt 0 0")
for i in range(SEG):
    for j in range(SIDES):
        a = i * SIDES + j + 1
        b = ((i + 1) % SEG) * SIDES + j + 1
        c = ((i + 1) % SEG) * SIDES + (j + 1) % SIDES + 1
        d = i * SIDES + (j + 1) % SIDES + 1
        lines.append("f %d//%d %d//%d %d//%d %d//%d" % (a, a, b, b, c, c, d, d))

# the plinth: a box with a texture and no normals (meshview makes them)
base = len(verts)
x0, x1, y0, y1, z0, z1 = -3.6, 3.6, -1.3, -0.5, -3.6, 3.6
box = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
       (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
lines += ["o plinth", "usemtl plinth"]
for v in box:
    lines.append("v %.3f %.3f %.3f" % v)
lines += ["vt 0 0", "vt 1 0", "vt 1 1", "vt 0 1", "vt 0 0", "vt 3 0", "vt 3 0.35", "vt 0 0.35"]
# top, bottom and four sides, counter-clockwise seen from outside
quads = [((3, 7, 6, 2), (2, 3, 4, 5)),        # top (y1)
         ((0, 1, 5, 4), (2, 3, 4, 5)),        # bottom
         ((0, 3, 2, 1), (6, 7, 8, 9)),        # back (z0)
         ((4, 5, 6, 7), (6, 7, 8, 9)),        # front (z1)
         ((0, 4, 7, 3), (6, 7, 8, 9)),        # left
         ((1, 2, 6, 5), (6, 7, 8, 9))]        # right
for q, t in quads:
    lines.append("f " + " ".join("%d/%d" % (base + 1 + q[k], t[k]) for k in range(4)))
with open(path("knot.obj"), "w") as f:
    f.write("\n".join(lines) + "\n")
with open(path("knot.mtl"), "w") as f:
    f.write("# meshview sample materials\n"
            "newmtl knot\nKd 0.95 0.45 0.18\nKs 0.3 0.3 0.3\nd 1\n\n"
            "newmtl plinth\nKd 1 1 1\nmap_Kd checker.png\n")

# ---- flag.pcx and flag.md2 -------------------------------------------------

SKW, SKH = 64, 64


def skin_index(x, y):
    """Palette index of the skin at x, y: the flag in the top 48 rows, the pole below."""
    if y < 48:
        stripe = (y // 8) % 3
        if (x - 32) ** 2 + (y - 24) ** 2 < 100:
            return 4                         # a white disc
        return 1 + stripe                    # three stripes
    return 5 + (x // 4) % 2                  # the pole: two greys


PAL = [(0, 0, 0), (200, 40, 40), (240, 200, 60), (40, 90, 190), (250, 250, 245),
       (150, 150, 155), (110, 110, 118)] + [(0, 0, 0)] * 249


def write_pcx(name):
    hdr = struct.pack("<BBBBHHHHHH48sBBHHHH54s", 10, 5, 1, 8, 0, 0, SKW - 1, SKH - 1, 72, 72,
                      b"\0" * 48, 0, 1, SKW, 1, 0, 0, b"\0" * 54)
    data = bytearray()
    for y in range(SKH):
        row = [skin_index(x, y) for x in range(SKW)]
        x = 0
        while x < SKW:
            v, run = row[x], 1
            while x + run < SKW and row[x + run] == v and run < 63:
                run += 1
            if run > 1 or v >= 0xC0:
                data += bytes((0xC0 | run, v))
            else:
                data.append(v)
            x += run
    data.append(12)
    for c in PAL:
        data += bytes(c)
    with open(path(name), "wb") as f:
        f.write(hdr + data)


write_pcx("flag.pcx")

# The model in GL's axes (x right, y up, z towards the viewer): a pole at
# x = 0 and a flag of GX x GY quads to its right.
GX, GY = 10, 6
FW, FH, TOP = 3.0, 1.8, 5.0


def flag_frame(phase, amp):
    pts, uv = [], []
    # pole: a square tube
    r = 0.08
    for (px, pz) in ((-r, -r), (r, -r), (r, r), (-r, r)):
        pts.append((px, 0.0, pz))
        pts.append((px, TOP + 0.2, pz))
    for j in range(GY + 1):
        for i in range(GX + 1):
            u = i / GX
            x = 0.1 + u * FW
            y = TOP - j / GY * FH
            z = amp * u * math.sin(phase + u * 5.0 + j * 0.4)
            y -= amp * 0.15 * u * u
            pts.append((x, y, z))
    return pts


tris = []           # (vertex indices, skin st indices)
st = []
# pole sides: 4 quads
for k in range(4):
    a, b = k * 2, ((k + 1) % 4) * 2
    s0 = len(st)
    st += [(4 + k * 8, 50), (4 + k * 8, 63), (12 + k * 8, 50), (12 + k * 8, 63)]
    tris.append(((a, b, b + 1), (s0, s0 + 2, s0 + 3)))
    tris.append(((a, b + 1, a + 1), (s0, s0 + 3, s0 + 1)))
fbase = 8
sbase = len(st)
for j in range(GY + 1):
    for i in range(GX + 1):
        st.append((int(i / GX * (SKW - 1)), int(j / GY * 47)))
for j in range(GY):
    for i in range(GX):
        a = fbase + j * (GX + 1) + i
        b, c, d = a + 1, a + GX + 2, a + GX + 1
        sa = sbase + j * (GX + 1) + i
        sb, sc, sd = sa + 1, sa + GX + 2, sa + GX + 1
        # MD2 counts front faces clockwise
        tris.append(((a, b, c), (sa, sb, sc)))
        tris.append(((a, c, d), (sa, sc, sd)))
tris = [((v[0], v[2], v[1]), (s[0], s[2], s[1])) for v, s in tris]

frames = []
for f in range(16):
    frames.append(("wave%02d" % (f + 1), flag_frame(2 * math.pi * f / 16, 0.45)))
for f in range(8):
    frames.append(("droop%02d" % (f + 1), flag_frame(2 * math.pi * f / 8, 0.45 * (1 - f / 8) + 0.05)))
nxyz = len(frames[0][1])

frame_bytes = []
for name, pts in frames:
    q = [(p[2], p[0], p[1]) for p in pts]          # GL -> Quake: x forward, y left, z up
    lo = [min(v[k] for v in q) for k in range(3)]
    hi = [max(v[k] for v in q) for k in range(3)]
    sc = [(hi[k] - lo[k]) / 255 or 1e-6 for k in range(3)]
    b = struct.pack("<3f3f16s", *sc, *lo, name.encode())
    for v in q:
        b += bytes([max(0, min(255, round((v[k] - lo[k]) / sc[k]))) for k in range(3)] + [0])
    frame_bytes.append(b)
framesize = len(frame_bytes[0])

skins = struct.pack("64s", b"models/flag/flag.pcx")
st_b = b"".join(struct.pack("<hh", s, t) for s, t in st)
tri_b = b"".join(struct.pack("<6H", *v, *s) for v, s in tris)
glcmds = struct.pack("<i", 0)
ofs_skins = 68
ofs_st = ofs_skins + len(skins)
ofs_tris = ofs_st + len(st_b)
ofs_frames = ofs_tris + len(tri_b)
ofs_glcmds = ofs_frames + framesize * len(frames)
ofs_end = ofs_glcmds + len(glcmds)
hdr = struct.pack("<4s16i", b"IDP2", 8, SKW, SKH, framesize, 1, nxyz, len(st), len(tris), 1,
                  len(frames), ofs_skins, ofs_st, ofs_tris, ofs_frames, ofs_glcmds, ofs_end)
with open(path("flag.md2"), "wb") as f:
    f.write(hdr + skins + st_b + tri_b + b"".join(frame_bytes) + glcmds)

# ---- house.fbx (binary FBX 7.4) ---------------------------------------------


class Node:
    def __init__(self, name, *props, kids=None):
        self.name, self.props, self.kids = name, list(props), kids or []


class Arr:
    def __init__(self, kind, values):
        self.kind, self.values = kind, values


def prop_bytes(p):
    if isinstance(p, Arr):
        fmt = {"d": "d", "i": "i", "f": "f", "l": "q"}[p.kind]
        raw = struct.pack("<%d%s" % (len(p.values), fmt), *p.values)
        if RAW_FBX or len(raw) < 64:
            return p.kind.encode() + struct.pack("<III", len(p.values), 0, len(raw)) + raw
        z = zlib.compress(raw)
        return p.kind.encode() + struct.pack("<III", len(p.values), 1, len(z)) + z
    if isinstance(p, bool):
        return b"C" + bytes([p])
    if isinstance(p, int):
        if -2 ** 31 <= p < 2 ** 31 and not isinstance(p, Long):
            return b"I" + struct.pack("<i", p)
        return b"L" + struct.pack("<q", p)
    if isinstance(p, float):
        return b"D" + struct.pack("<d", p)
    if isinstance(p, bytes):
        return b"R" + struct.pack("<I", len(p)) + p
    s = p.encode()
    return b"S" + struct.pack("<I", len(s)) + s


class Long(int):
    pass


def node_bytes(n, offset):
    props = b"".join(prop_bytes(p) for p in n.props)
    name = n.name.encode()
    head = 13 + len(name) + len(props)
    body = b""
    pos = offset + head
    for k in n.kids:
        kb = node_bytes(k, pos)
        body += kb
        pos += len(kb)
    if n.kids:
        body += b"\0" * 13
    end = offset + head + len(body)
    return struct.pack("<IIIB", end, len(n.props), len(props), len(name)) + name + props + body


def P(name, kind, *vals):
    flags = "A" if kind.startswith("Lcl") else ""
    return Node("P", name, kind, "", flags, *vals)


def geometry(gid, name, polys, pts, uvs_per_corner):
    vert = [c for p in pts for c in p]
    pvi, normals, uv, uvidx = [], [], [], []
    for poly in polys:
        a, b, c = (pts[poly[k]] for k in range(3))
        n = norm(cross(sub(b, a), sub(c, a)))
        for k, vi in enumerate(poly):
            pvi.append(vi if k < len(poly) - 1 else ~vi)
            normals += list(n)
    for u in uvs_per_corner:
        uvidx.append(len(uv) // 2)
        uv += list(u)
    return Node("Geometry", Long(gid), name + "\0\x01Geometry", "Mesh", kids=[
        Node("Vertices", Arr("d", vert)),
        Node("PolygonVertexIndex", Arr("i", pvi)),
        Node("GeometryVersion", 124),
        Node("LayerElementNormal", 0, kids=[
            Node("Version", 102), Node("Name", ""),
            Node("MappingInformationType", "ByPolygonVertex"),
            Node("ReferenceInformationType", "Direct"),
            Node("Normals", Arr("d", normals))]),
        Node("LayerElementUV", 0, kids=[
            Node("Version", 101), Node("Name", "UVMap"),
            Node("MappingInformationType", "ByPolygonVertex"),
            Node("ReferenceInformationType", "IndexToDirect"),
            Node("UV", Arr("d", uv)), Node("UVIndex", Arr("i", uvidx))]),
        Node("LayerElementMaterial", 0, kids=[
            Node("Version", 101), Node("Name", ""),
            Node("MappingInformationType", "ByPolygon"),
            Node("ReferenceInformationType", "IndexToDirect"),
            Node("Materials", Arr("i", [m for m in matidx_of(polys)]))]),
    ])


_matidx = {}


def matidx_of(polys):
    return _matidx.get(id(polys), [0] * len(polys))


# walls: a box 4 x 2.4 x 3, faces anticlockwise seen from outside
bx, by, bz = 2.0, 2.4, 1.5
wpts = [(-bx, 0, -bz), (bx, 0, -bz), (bx, by, -bz), (-bx, by, -bz),
        (-bx, 0, bz), (bx, 0, bz), (bx, by, bz), (-bx, by, bz)]
wpolys = [(4, 5, 6, 7), (1, 0, 3, 2), (5, 1, 2, 6), (0, 4, 7, 3), (0, 1, 5, 4)]
wuv = []
for poly in wpolys:
    wuv += [(0, 0), (2, 0), (2, 1.2), (0, 1.2)]
_matidx[id(wpolys)] = [0, 0, 0, 0, 1]          # the floor uses the second material
# roof: a pyramid, placed by its model's translation
rpts = [(-2.3, 0, -1.8), (2.3, 0, -1.8), (2.3, 0, 1.8), (-2.3, 0, 1.8), (0, 1.6, 0)]
rpolys = [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 3, 2, 1)]
ruv = []
for poly in rpolys:
    ruv += [(0, 0), (1, 0), (0.5, 1), (0, 1)][: len(poly)]

GW, GR, MW, MR, MWALL, MFLOOR, MROOF, TEX, VID = (1000 + i for i in range(9))
objects = Node("Objects", kids=[
    geometry(GW, "Walls", wpolys, wpts, wuv),
    geometry(GR, "Roof", rpolys, rpts, ruv),
    Node("Model", Long(MW), "Walls\0\x01Model", "Mesh", kids=[
        Node("Version", 232),
        Node("Properties70", kids=[P("Lcl Rotation", "Lcl Rotation", "", "A", 0.0, 15.0, 0.0)])]),
    Node("Model", Long(MR), "Roof\0\x01Model", "Mesh", kids=[
        Node("Version", 232),
        Node("Properties70", kids=[P("Lcl Translation", "Lcl Translation", "", "A", 0.0, 2.4, 0.0)])]),
    Node("Material", Long(MWALL), "Walls\0\x01Material", "", kids=[
        Node("Properties70", kids=[P("DiffuseColor", "Color", "", "A", 1.0, 1.0, 1.0)])]),
    Node("Material", Long(MFLOOR), "Floor\0\x01Material", "", kids=[
        Node("Properties70", kids=[P("DiffuseColor", "Color", "", "A", 0.35, 0.3, 0.25)])]),
    Node("Material", Long(MROOF), "Roof\0\x01Material", "", kids=[
        Node("Properties70", kids=[P("DiffuseColor", "Color", "", "A", 0.75, 0.2, 0.15)])]),
    Node("Texture", Long(TEX), "checker\0\x01Texture", "", kids=[
        Node("FileName", "C:\\Users\\someone\\textures\\checker.png"),
        Node("RelativeFilename", "textures\\checker.png")]),
])
# the roof is a child of the walls: it turns with them
conns = Node("Connections", kids=[
    Node("C", "OO", Long(MW), Long(0)),
    Node("C", "OO", Long(MR), Long(MW)),
    Node("C", "OO", Long(GW), Long(MW)),
    Node("C", "OO", Long(GR), Long(MR)),
    Node("C", "OO", Long(MWALL), Long(MW)),
    Node("C", "OO", Long(MFLOOR), Long(MW)),
    Node("C", "OO", Long(MROOF), Long(MR)),
    Node("C", "OP", Long(TEX), Long(MWALL), "DiffuseColor"),
])
settings = Node("GlobalSettings", kids=[Node("Version", 1000), Node("Properties70", kids=[
    P("UpAxis", "int", "Integer", "", 1), P("UpAxisSign", "int", "Integer", "", 1)])])
top = [Node("FBXHeaderExtension", kids=[Node("FBXVersion", 7400)]), settings, objects, conns]

out = bytearray(b"Kaydara FBX Binary  \x00\x1a\x00" + struct.pack("<I", 7400))
for n in top:
    out += node_bytes(n, len(out))
out += b"\0" * 13
out += bytes.fromhex("fa bc ab 09 d0 c8 d4 66 b1 76 fb 83 1c f7 26 7e") + b"\0" * 4
with open(path("house.fbx"), "wb") as f:
    f.write(out)


def ascii_node(n, ind=""):
    def val(p):
        if isinstance(p, Arr):
            return "*%d {\n%s\ta: %s\n%s}" % (len(p.values), ind, ",".join(
                ("%g" % v) for v in p.values), ind)
        if isinstance(p, str):
            return '"%s"' % p
        if isinstance(p, float):
            return "%g" % p
        return str(int(p))
    s = ind + n.name + ": " + ", ".join(val(p) for p in n.props)
    if n.kids:
        s += " {\n" + "".join(ascii_node(k, ind + "\t") for k in n.kids) + ind + "}"
    return s + "\n"


def ascii_name(p):
    # ASCII FBX writes "Model::Walls", the binary "Walls\0\1Model"
    if isinstance(p, str) and "\0\x01" in p:
        a, b = p.split("\0\x01")
        return b + "::" + a
    return p


def to_ascii(n):
    return Node(n.name, *[ascii_name(p) for p in n.props], kids=[to_ascii(k) for k in n.kids])


if ASCII_FBX:
    with open(path("house_ascii.fbx"), "w") as f:
        f.write("; FBX 7.4.0 project file\n; made by meshview's make_samples.py\n\n")
        for n in top:
            f.write(ascii_node(to_ascii(n)))

print("samples in", os.path.abspath(OUT))
