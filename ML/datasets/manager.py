"""Dataset manager of the ZYGOTE REPAIR ML lab.

    python manager.py list                      registry with licences and sizes
    python manager.py fetch NAME [NAME ...]     explicit download with resume, checksum and extraction
    python manager.py fetch vctk --sentences 60 subset read through HTTP ranges (no full download)
    python manager.py index                     builds ML/data/index.json (files, durations, sample rates)

Nothing is downloaded unless `fetch` names it. Data stays in ML/data (git-ignored)."""
import argparse, bz2, concurrent.futures as cf, hashlib, http.client, io, json, os, re, ssl, sys, tarfile, threading, time, urllib.parse, urllib.request, zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parent / "data"
REGISTRY = json.loads((HERE / "registry.json").read_text(encoding="utf-8"))["datasets"]
AGENT = {"User-Agent": "dataset-manager/1.0"}
OPENER = urllib.request.build_opener(urllib.request.HTTPSHandler(context=ssl.create_default_context()))  # reading the certificates anew for every file took most of a processor


def request(url, start=None, end=None, tries=6):
    for k in range(tries):
        try:
            h = dict(AGENT)
            if start is not None:
                h["Range"] = f"bytes={start}-{'' if end is None else end}"
            return OPENER.open(urllib.request.Request(url, headers=h), timeout=60)
        except Exception:
            if k == tries - 1:
                raise
            time.sleep(1.5 * (k + 1))


def download(name, url, target, size=None, md5=None):
    target.parent.mkdir(parents=True, exist_ok=True)
    part = target.with_suffix(target.suffix + ".part")
    if target.exists():
        return target
    for _ in range(20):
        have = part.stat().st_size if part.exists() else 0
        if size and have >= size:
            break
        try:
            with request(url, have if have else None) as r, open(part, "ab" if have and r.status == 206 else "wb") as f:
                if have and r.status != 206:
                    have = 0
                t = time.time()
                while True:
                    b = r.read(1 << 20)
                    if not b:
                        break
                    f.write(b)
                    have += len(b)
                    if time.time() - t > 15:
                        t = time.time()
                        print(f"{name}: {have/1e6:.0f} / {(size or 0)/1e6:.0f} MB", flush=True)
            if not size:
                break
        except Exception as e:
            print(f"{name}: retry after {e}", flush=True)
            time.sleep(3)
    if size and part.stat().st_size != size:
        raise RuntimeError(f"{name}: size {part.stat().st_size} instead of {size}")
    h = hashlib.md5()
    s = hashlib.sha256()
    with open(part, "rb") as f:
        while b := f.read(1 << 22):
            h.update(b)
            s.update(b)
    if md5 and h.hexdigest() != md5:
        raise RuntimeError(f"{name}: checksum mismatch")
    part.rename(target)
    (target.parent / (target.name + ".sha256")).write_text(s.hexdigest() + "\n")
    print(f"{name}: downloaded, sha256 {s.hexdigest()}", flush=True)
    return target


def safe_members(names, root):
    root = Path(root).resolve()
    for n in names:
        p = (root / n).resolve()
        if root in p.parents or p == root:
            yield n


class RangeFile(io.RawIOBase):
    """Read-only file on top of HTTP ranges, with a small block cache; offset/length select a window."""
    BLOCK = 1 << 18

    def __init__(self, url, size, base=0):
        self.url, self.size, self.base, self.pos, self.cache, self.lock = url, size, base, 0, {}, threading.Lock()

    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.pos

    def seek(self, o, w=0):
        self.pos = o if w == 0 else (self.pos + o if w == 1 else self.size + o)
        return self.pos

    def readinto(self, b):
        d = self.read(len(b))
        b[:len(d)] = d
        return len(d)

    def read(self, n=-1):
        if n < 0:
            n = self.size - self.pos
        n = min(n, self.size - self.pos)
        if n <= 0:
            return b""
        if n > 4 * self.BLOCK:
            out = self.fetch(self.pos, n)
        else:
            out = b""
            p = self.pos
            while len(out) < n:
                k = p // self.BLOCK
                if k not in self.cache:
                    if len(self.cache) > 64:
                        self.cache.clear()
                    self.cache[k] = self.fetch(k * self.BLOCK, min(self.BLOCK, self.size - k * self.BLOCK))
                c = self.cache[k][p - k * self.BLOCK:]
                c = c[:n - len(out)]
                out += c
                p += len(c)
        self.pos += len(out)
        return out

    def fetch(self, a, n):
        with request(self.url, self.base + a, self.base + a + n - 1) as r:
            return r.read()


class Ranges:
    """HTTP ranges over one reused connection per thread: opening a new one for every small file costs seconds."""

    def __init__(self, url):
        self.parts, self.local = urllib.parse.urlsplit(url), threading.local()
        self.path = self.parts.path + (f"?{self.parts.query}" if self.parts.query else "")

    def read(self, start, count, tries=6):
        for k in range(tries):
            try:
                c = getattr(self.local, "connection", None)
                if c is None:
                    c = self.local.connection = http.client.HTTPSConnection(self.parts.netloc, timeout=60)
                c.request("GET", self.path, headers={"User-Agent": "dataset-manager/1.0", "Range": f"bytes={start}-{start + count - 1}"})
                r = c.getresponse()
                b = r.read()
                if r.status == 206:
                    return b
                raise OSError(f"HTTP {r.status}")
            except (OSError, http.client.HTTPException):
                self.local.connection = None
                if k == tries - 1:
                    raise
                time.sleep(2 ** k)


def member_offset(f, info):
    f.seek(info.header_offset)
    h = f.read(30)
    return info.header_offset + 30 + int.from_bytes(h[26:28], "little") + int.from_bytes(h[28:30], "little")


def fetch_vctk(entry, sentences, workers=4):
    out = DATA / "vctk"
    out.mkdir(parents=True, exist_ok=True)
    base = 0
    zi = zipfile.ZipFile(RangeFile(entry["url"], entry["bytes"]))
    for i in zi.infolist():
        if re.search(r"(license|speaker-info|README)[^/]*$", i.filename, re.I) and i.file_size < 1e6:
            (out / Path(i.filename).name).write_bytes(zi.read(i))
    speakers = {}
    for i in zi.infolist():
        m = re.search(r"wav48_silence_trimmed/([ps]\d+)/\1_(\d+)_mic1\.flac$", i.filename)
        if m:
            speakers.setdefault(m[1], []).append((int(m[2]), i))
    jobs = []
    for s, files in sorted(speakers.items()):
        files.sort(key=lambda t: t[0])
        step = max(1, len(files) // sentences)
        for k, i in files[::step][:sentences]:
            jobs.append((s, i))
    total = sum(i.compress_size for _, i in jobs)
    print(f"vctk: {len(speakers)} speakers, {len(jobs)} files, {total/1e6:.0f} MB", flush=True)
    done = [0, 0]
    ranges = Ranges(entry["url"])

    def one(job):
        s, i = job
        p = out / s / Path(i.filename).name
        if p.exists() and p.stat().st_size == i.file_size:
            return
        a = base + i.header_offset
        b = ranges.read(a, min(30 + len(i.filename.encode()) + 2048 + i.compress_size, entry["bytes"] - a))
        k = 30 + int.from_bytes(b[26:28], "little") + int.from_bytes(b[28:30], "little")
        d = b[k:k + i.compress_size]
        if i.compress_type == zipfile.ZIP_DEFLATED:
            import zlib
            d = zlib.decompress(d, -15)
        import zlib as z
        if z.crc32(d) != i.CRC:
            raise RuntimeError("crc " + i.filename)
        p.parent.mkdir(exist_ok=True)
        part = p.with_suffix(".part")
        part.write_bytes(d)
        part.replace(p)
        done[0] += 1
        done[1] += len(d)
        if done[0] % 500 == 0:
            print(f"vctk: {done[0]}/{len(jobs)} files, {done[1]/1e6:.0f} MB", flush=True)

    with cf.ThreadPoolExecutor(workers) as ex:
        for f in cf.as_completed([ex.submit(one, j) for j in jobs]):
            f.result()
    print("vctk: complete", flush=True)


def fetch_more_vctk(entry, sentences, workers=4, block=12_000_000):
    """Many sentences of every speaker. The files of a speaker lie next to each other in the archive: they are read in large pieces, ten times
    faster than one by one, and only the first microphone is kept."""
    import zlib
    out, ranges = DATA / "vctk", Ranges(entry["url"])
    speakers = {}
    for i in zipfile.ZipFile(RangeFile(entry["url"], entry["bytes"])).infolist():
        if m := re.search(r"wav48_silence_trimmed/([ps]\d+)/\1_\d+_mic1\.flac$", i.filename):
            speakers.setdefault(m[1], []).append(i)
    pieces = []
    for s, files in sorted(speakers.items()):
        files.sort(key=lambda i: i.header_offset)
        want = files[:sentences]
        while want:
            end = lambda i: i.header_offset + 30 + len(i.filename.encode()) + 2048 + i.compress_size
            part = [i for i in want if end(i) - want[0].header_offset <= block]
            pieces.append((s, part))
            want = want[len(part):]
    print(f"vctk: {len(speakers)} speakers, {sum(len(p) for _, p in pieces)} sentences in {len(pieces)} pieces", flush=True)
    count = [0]

    def one(job):
        s, files = job
        files = [i for i in files if not ((p := out / s / Path(i.filename).name).exists() and p.stat().st_size == i.file_size)]
        if files:
            a = files[0].header_offset
            data = ranges.read(a, min(files[-1].header_offset + 30 + len(files[-1].filename.encode()) + 2048 + files[-1].compress_size, entry["bytes"]) - a)
            for i in files:
                b = data[i.header_offset - a:]
                k = 30 + int.from_bytes(b[26:28], "little") + int.from_bytes(b[28:30], "little")
                d = b[k: k + i.compress_size]
                d = zlib.decompress(d, -15) if i.compress_type == zipfile.ZIP_DEFLATED else d
                if zlib.crc32(d) != i.CRC:
                    raise RuntimeError("crc " + i.filename)
                p = out / s / Path(i.filename).name
                p.parent.mkdir(exist_ok=True)
                p.with_suffix(".part").write_bytes(d)
                p.with_suffix(".part").replace(p)
        count[0] += 1
        if count[0] % 50 == 0:
            print(f"vctk: {count[0]}/{len(pieces)} pieces", flush=True)

    with cf.ThreadPoolExecutor(workers) as ex:
        for f in cf.as_completed([ex.submit(one, j) for j in pieces]):
            f.result()
    print("vctk: complete", flush=True)


def fetch(name, sentences, count=None):
    e = REGISTRY[name]
    if e["use"] == "excluded":
        sys.exit(f"{name} is excluded: {e['reason']}")
    if e["kind"] == "local":
        print(f"{name}: local copy in {e['local']}")
        return
    if e["kind"] == "zip-subset":
        (fetch_vctk if sentences <= 60 else fetch_more_vctk)(e, sentences)
        return
    if e["kind"] == "third":
        import third
        third.fetch(sys.modules[__name__], name, count)
        return
    if e["kind"] == "more":
        import more
        if name == "rooms":
            more.fetch_rooms(request, RangeFile)
        else:
            {"librivox": more.fetch_librivox, "fsd50k_cc0": more.fetch_fsd50k, "fsd50k_by": lambda r: more.fetch_fsd50k(r, "fsd50k_by"), "aishell3": more.fetch_aishell3}[name](request)
        return
    ext = {"zip": ".zip", "tar.bz2": ".tar.bz2", "tar": ".tar.gz"}[e["kind"]]
    archive = download(name, e["url"], DATA / "archives" / (name + ext), e.get("bytes"), e.get("md5"))
    target = DATA / name
    if (target / ".complete").exists():
        return
    target.mkdir(parents=True, exist_ok=True)
    count = 0
    if e["kind"] == "zip":
        with zipfile.ZipFile(archive) as z:
            for n in safe_members(z.namelist(), target):
                z.extract(n, target)
                count += 1
    else:
        with tarfile.open(archive, "r:*") as t:
            for m in t:
                if m.isfile() and list(safe_members([m.name], target)):
                    t.extract(m, target, filter="data")
                    count += 1
    (target / ".complete").write_text(str(count))
    print(f"{name}: {count} files extracted", flush=True)


def index():
    import soundfile as sf
    result = {}
    for name in sorted(p.name for p in DATA.iterdir() if p.is_dir() and p.name not in ("archives",)):
        items = []
        files = [p for p in (DATA / name).rglob("*") if p.suffix.lower() in (".wav", ".flac")]
        def info(p):
            try:
                i = sf.info(str(p))
                return [str(p.relative_to(DATA)).replace("\\", "/"), i.samplerate, i.channels, round(i.frames / i.samplerate, 3)]
            except Exception:
                return None
        with cf.ThreadPoolExecutor(6) as ex:
            items = [x for x in ex.map(info, files) if x]
        result[name] = items
        print(f"{name}: {len(items)} files, {sum(x[3] for x in items)/3600:.2f} h, rates {sorted(set(x[1] for x in items))}", flush=True)
    (DATA / "index.json").write_text(json.dumps(result))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("command", choices=["list", "fetch", "index"])
    ap.add_argument("names", nargs="*")
    ap.add_argument("--sentences", type=int, default=60)
    ap.add_argument("--count", type=int, help="how many pieces of hcrc, outdoor, fma")
    a = ap.parse_args()
    DATA.mkdir(exist_ok=True)
    if a.command == "list":
        for n, e in REGISTRY.items():
            print(f"{n:16s} {e['use']:9s} {e.get('bytes', 0)/1e9:6.2f} GB  {e['licence']}")
    elif a.command == "fetch":
        for n in a.names:
            fetch(n, a.sentences, a.count)
    else:
        index()
