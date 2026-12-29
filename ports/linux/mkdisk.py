"""mkdisk.py IMAGE OUT.gz: a raw disk image as the file of disk.h, packed.
Parts that are all zeros are left out."""
import gzip, os, struct, sys

BLOCK = 65536
image, out = sys.argv[1:]
blocks, zero = [], bytes(BLOCK)
with open(image, "rb") as f:
    size = f.seek(0, 2)
    assert size % BLOCK == 0
    table, at = [0] * (size // BLOCK), 0
    while at < size:
        try: at = os.lseek(f.fileno(), at, os.SEEK_DATA) // BLOCK * BLOCK       # over the holes
        except OSError: break
        f.seek(at)
        b = f.read(BLOCK)
        if b != zero:
            blocks.append(b)
            table[at // BLOCK] = len(blocks)
        at += BLOCK
head = struct.pack("<QIIQ", 0x314B5349444B5842, 1, BLOCK, size).ljust(4096, b"\0") + struct.pack("<%dI" % len(table), *table)
head = head.ljust((len(head) + BLOCK - 1) // BLOCK * BLOCK, b"\0")
with open(out, "wb") as f, gzip.GzipFile("", "wb", 9, f, 0) as z:
    z.write(head)
    for b in blocks: z.write(b)
print("%s: %d MB of %d GB in use" % (out, len(blocks) >> 4, size >> 30))
