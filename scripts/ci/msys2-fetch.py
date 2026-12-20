#!/usr/bin/env python3
"""Take MSYS2 packages (prebuilt Windows libraries) on Linux, always the same ones.

Used by the Windows cross-build: the libraries the app links against come from
MSYS2's CLANG64 repository, the same binaries a native MSYS2 build would use.
MSYS2 moves on every day, so a lock file in the repository (msys2-lock.json) names
the exact file and SHA-256 of every package, dependencies included, and a build
takes those and nothing else.

    msys2-fetch.py unpack   --lock FILE --prefix DIR [--runtime-only NAMES] [--skip NAMES] PACKAGE...
    msys2-fetch.py lock     --lock FILE [--runtime-only NAMES] [--skip NAMES] PACKAGE...
    msys2-fetch.py download --lock FILE --to DIR

unpack    downloads the locked files, checks each against its SHA-256 and unpacks
          them below a prefix
lock      writes the lock file anew: a small stand-in for pacman that reads MSYS2's
          current index and follows the dependencies (the only command that looks at
          what is newest). scripts/ci/setup-windows-cross.sh --renew-lock calls it
download  only puts the checked files into a folder, under the names they have in the
          project's own copy (scripts/ci/msys2-keep.sh)

Package names are given without the "mingw-w64-clang-x86_64-" prefix.

--skip          packages that are neither downloaded nor followed (the compiler
                and its runtime come from llvm-mingw, not from MSYS2)
--runtime-only  packages of which only the DLLs are kept, in <prefix>/runtime-bin,
                so that their headers and import libraries can't shadow the
                toolchain's own

A file comes from the project's own copy (a pre-release of this repository,
PSRPT_MSYS2_COPY names another address), and from MSYS2 where the copy does not have it.
Where it comes from makes no difference: the SHA-256 decides.

Needs python3 and the zstd and tar commands.
"""

import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

REPO = "clang64"
PKG_PREFIX = "mingw-w64-clang-x86_64-"
COPY = os.environ.get("PSRPT_MSYS2_COPY",
                      "https://github.com/Crypto90/ControlTogether/releases/download/windows-build-packages")
MIRRORS = [
    "https://mirror.msys2.org/mingw/" + REPO,
    "https://repo.msys2.org/mingw/" + REPO,
]
ATTEMPTS = 4
HOW_TO_RENEW = 'see "The Windows build\'s libraries" in docs/releasing.md'


def copy_name(filename):
    """The name of a package file in the project's copy: GitHub allows no ~ or + in one."""
    return re.sub(r"[^A-Za-z0-9._-]", "_", filename)


def sha256_of(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def fetch(name, dest, urls, sha256=None, hint=""):
    """Download the file `name` to `dest` from the first of `urls` that has it.

    Returns the address it came from. An address that does not have the file is asked
    once; one that fails or sends something else is asked again a few times.
    """
    tmp = dest + ".part"
    problems = {}
    missing = set()
    for attempt in range(ATTEMPTS):
        for url in urls:
            if url in missing:
                continue
            try:
                req = urllib.request.Request(url, headers={"User-Agent": "msys2-fetch"})
                with urllib.request.urlopen(req, timeout=120) as r, open(tmp, "wb") as f:
                    shutil.copyfileobj(r, f)
            except urllib.error.HTTPError as e:
                if e.code in (404, 410):
                    missing.add(url)
                    problems[url] = "the file is not there (HTTP %d)" % e.code
                else:
                    problems[url] = "the server answers HTTP %d %s" % (e.code, e.reason)
                continue
            except Exception as e:  # noqa: BLE001 - any failure means "try the next address"
                problems[url] = "the download failed: %s" % (getattr(e, "reason", None) or e)
                continue
            got = sha256_of(tmp)
            if sha256 and got != sha256:
                problems[url] = "another file than expected: %d bytes with the SHA-256 %s" % (os.path.getsize(tmp), got)
                os.remove(tmp)
                continue
            os.replace(tmp, dest)
            return url
        if len(missing) == len(urls):
            break
        if attempt + 1 < ATTEMPTS:
            time.sleep(2 + attempt * 3)
    if os.path.exists(tmp):
        os.remove(tmp)
    lines = ["error: cannot get " + name]
    lines += ["  %s\n    %s" % (url, problems[url]) for url in urls]
    if sha256:
        lines.append("  expected SHA-256: " + sha256)
    if hint:
        lines.append(hint)
    raise SystemExit("\n".join(lines))


def fetch_locked(lock_path, short, entry, dest):
    """Download one package of the lock file; returns whether it came from the project's copy."""
    name = entry["file"]
    copy = COPY.rstrip("/") + "/" + urllib.parse.quote(copy_name(name))
    urls = [copy] + [m + "/" + urllib.parse.quote(name) for m in MIRRORS]
    hint = ("%s names exactly this file for %s. MSYS2 deletes a file 1.75 years after a newer one\n"
            "took its place. If it is gone everywhere, the lock file has to be renewed: %s." % (lock_path, short, HOW_TO_RENEW))
    return fetch(name, dest, urls, entry["sha256"], hint) == copy


### The lock file ##############################################################

def names(text):
    return sorted(n for n in text.split(",") if n)


def read_lock(path, args=None):
    """The lock file, checked; with `args` also that it was written for the same packages."""
    try:
        with open(path, encoding="utf-8") as f:
            lock = json.load(f)
        files = lock["files"]
        entries = sorted(files.items())
    except FileNotFoundError:
        raise SystemExit("error: the lock file %s is missing: %s" % (path, HOW_TO_RENEW))
    except (ValueError, KeyError, AttributeError, TypeError) as e:
        raise SystemExit("error: %s is not a lock file this script can read (%s): %s" % (path, e, HOW_TO_RENEW))
    for short, entry in entries:
        for key, pattern in (("file", r"[^/\\]+\.pkg\.tar\.zst"), ("sha256", r"[0-9a-f]{64}"), ("version", r".+")):
            if not re.fullmatch(pattern, str(entry.get(key, ""))):
                raise SystemExit("error: %s has no valid \"%s\" for %s: %s" % (path, key, short, HOW_TO_RENEW))
    if args is not None:
        wanted = {"packages": sorted(args.packages), "skip": names(args.skip), "runtime_only": names(args.runtime_only)}
        for key, value in wanted.items():
            if lock.get(key) != value:
                differ = sorted(set(value) ^ set(lock.get(key) or []))
                raise SystemExit("error: %s was written for another list of packages (%s: %s): %s"
                                 % (path, key, ", ".join(differ), HOW_TO_RENEW))
    return lock


def read_index():
    if not shutil.which("zstd"):
        raise SystemExit("error: the zstd command is missing, MSYS2's index is packed with it")
    with tempfile.TemporaryDirectory() as tmp:
        db_path = os.path.join(tmp, REPO + ".db")
        fetch(REPO + ".db", db_path, [m + "/" + REPO + ".db" for m in MIRRORS])
        raw = subprocess.run(["zstd", "-dc", db_path], check=True, stdout=subprocess.PIPE).stdout
    packages = {}
    provides = {}
    with tarfile.open(fileobj=io.BytesIO(raw)) as tf:
        for member in tf.getmembers():
            if not member.name.endswith("/desc"):
                continue
            fields = {}
            key = None
            for line in tf.extractfile(member).read().decode("utf-8").splitlines():
                if line.startswith("%") and line.endswith("%"):
                    key = line.strip("%")
                    fields[key] = []
                elif line.strip() and key:
                    fields[key].append(line.strip())
            name = fields["NAME"][0]
            packages[name] = fields
            for p in fields.get("PROVIDES", []):
                provides.setdefault(strip_constraint(p), name)
    return packages, provides


def strip_constraint(dep):
    return re.split(r"[<>=]", dep)[0]


def write_lock(args):
    skip = {PKG_PREFIX + n for n in names(args.skip)}
    runtime_only = {PKG_PREFIX + n for n in names(args.runtime_only)}
    packages, provides = read_index()

    def resolve(name):
        if name in packages:
            return name
        if name in provides:
            return provides[name]
        raise SystemExit("error: MSYS2 has no package called %s (any more)" % name)

    wanted = {}
    queue = [resolve(PKG_PREFIX + n) for n in args.packages] + [resolve(n) for n in sorted(runtime_only)]
    while queue:
        name = queue.pop(0)
        if name in wanted or name in skip:
            continue
        fields = wanted[name] = packages[name]
        if name not in runtime_only:
            queue += [resolve(strip_constraint(d)) for d in fields.get("DEPENDS", [])]

    files = {}
    for name, fields in sorted(wanted.items()):
        missing = [k for k in ("VERSION", "FILENAME", "SHA256SUM") if not fields.get(k)]
        if missing:
            raise SystemExit("error: MSYS2's index has no %s for %s" % (" and no ".join(missing), name))
        files[name[len(PKG_PREFIX):]] = {
            "version": fields["VERSION"][0], "file": fields["FILENAME"][0], "sha256": fields["SHA256SUM"][0]}

    before = read_lock(args.lock)["files"] if os.path.exists(args.lock) else {}
    changes = 0
    for short in sorted(set(before) | set(files)):
        old, new = before.get(short), files.get(short)
        if old != new:
            changes += 1
            print("  %-20s %s -> %s" % (short, old["version"] if old else "(new)", new["version"] if new else "(gone)"))

    # One package a line: a renewal reads as a list of what moved
    head = {
        "about": "The MSYS2 packages of the Windows build. Written by scripts/ci/setup-windows-cross.sh --renew-lock, "
                 "not by hand: docs/releasing.md, \"The Windows build's libraries\".",
        "packages": sorted(args.packages), "skip": names(args.skip), "runtime_only": names(args.runtime_only),
    }
    text = "{\n" + "".join(" %s: %s,\n" % (json.dumps(k), json.dumps(v)) for k, v in head.items())
    text += ' "files": {\n' + ",\n".join("  %s: %s" % (json.dumps(k), json.dumps(v)) for k, v in files.items()) + "\n }\n}\n"
    with open(args.lock, "w", encoding="utf-8") as f:
        f.write(text)
    print("%s: %d packages, %s" % (args.lock, len(files), "%d changed" % changes if changes else "nothing changed"))


### Download and unpack ########################################################

def download(args):
    lock = read_lock(args.lock)
    os.makedirs(args.to, exist_ok=True)
    for short, entry in sorted(lock["files"].items()):
        dest = os.path.join(args.to, copy_name(entry["file"]))
        if not os.path.exists(dest) or sha256_of(dest) != entry["sha256"]:
            fetch_locked(args.lock, short, entry, dest)
    print("%d package files in %s" % (len(lock["files"]), args.to))


def unpack(args):
    lock = read_lock(args.lock, args)
    prefix = os.path.abspath(args.prefix)
    cache = os.path.join(prefix, ".cache")
    root = os.path.join(prefix, REPO)
    runtime_bin = os.path.join(prefix, "runtime-bin")
    for d in (cache, root, runtime_bin):
        os.makedirs(d, exist_ok=True)

    installed = {}
    from_msys2 = 0
    for short, entry in sorted(lock["files"].items()):
        version = entry["version"]
        archive = os.path.join(cache, copy_name(entry["file"]))
        if not fetch_locked(args.lock, short, entry, archive):
            from_msys2 += 1
        if short in lock["runtime_only"]:
            tmp = os.path.join(cache, "unpack-" + short)
            shutil.rmtree(tmp, ignore_errors=True)
            os.makedirs(tmp)
            members = subprocess.run(["tar", "--zstd", "-tf", archive], check=True, capture_output=True, text=True).stdout.split("\n")
            dlls = 0
            if any(m.startswith(REPO + "/bin/") for m in members):
                subprocess.run(["tar", "--zstd", "-xf", archive, "-C", tmp, REPO + "/bin"], check=True)
                for f in os.listdir(os.path.join(tmp, REPO, "bin")):
                    if f.lower().endswith(".dll"):
                        shutil.copy2(os.path.join(tmp, REPO, "bin", f), os.path.join(runtime_bin, f))
                        dlls += 1
            shutil.rmtree(tmp)
            # libc++ is only headers since 23.1.6-2: its DLL is in libc++-runtime
            print("  %-28s %s (runtime DLLs only: %d)" % (short, version, dlls))
        else:
            subprocess.run(
                ["tar", "--zstd", "-xf", archive, "-C", prefix, "--exclude=.*", REPO],
                check=True,
            )
            print("  %-28s %s" % (short, version))
        installed[short] = version
        os.remove(archive)

    # MSYS2 writes its own install location (/clang64) into pkg-config and CMake
    # files; point those at where the files really are.
    pattern = re.compile(r"(?<![\w/.\-])/" + REPO + r"(?=[/\s\"';]|$)", re.M)
    for sub in ("lib/pkgconfig", "share/pkgconfig", "lib/cmake", "share/cmake"):
        top = os.path.join(root, sub)
        for dirpath, _dirs, files in os.walk(top):
            for f in files:
                if not f.endswith((".pc", ".cmake")):
                    continue
                path = os.path.join(dirpath, f)
                with open(path, "r", encoding="utf-8", errors="surrogateescape") as fh:
                    text = fh.read()
                fixed = pattern.sub(root, text)
                if fixed != text:
                    with open(path, "w", encoding="utf-8", errors="surrogateescape") as fh:
                        fh.write(fixed)

    with open(os.path.join(prefix, "packages.json"), "w") as fh:
        json.dump(installed, fh, indent=1, sort_keys=True)
    print("%d MSYS2 packages of %s unpacked into %s" % (len(installed), os.path.basename(args.lock), root))
    if from_msys2:
        print("note: %d of them came from MSYS2, not from this project's copy (scripts/ci/msys2-keep.sh makes it)" % from_msys2)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = ap.add_subparsers(dest="command", required=True)
    for name, run in (("unpack", unpack), ("lock", write_lock), ("download", download)):
        p = commands.add_parser(name)
        p.set_defaults(run=run)
        p.add_argument("--lock", required=True)
        if name == "download":
            p.add_argument("--to", required=True)
            continue
        if name == "unpack":
            p.add_argument("--prefix", required=True)
        p.add_argument("--skip", default="")
        p.add_argument("--runtime-only", default="")
        p.add_argument("packages", nargs="+")
    args = ap.parse_args()
    args.run(args)


if __name__ == "__main__":
    sys.exit(main())
