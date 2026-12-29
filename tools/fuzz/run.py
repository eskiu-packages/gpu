#!/usr/bin/env python3
"""Feeds damaged files to every loader under AddressSanitizer.

    python3 -I tools/fuzz/run.py [--seconds 3] [--from 0] [--only gltf] [--memory 200]

Prints one line for each different crash, with the case that makes it, and exits with 1 when
there is one. --memory is the largest allocation in MB that works; a small one tests what a
loader does when memory runs out.
"""
import argparse, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = ROOT + "/tests/data/"
OWN = HERE + "/samples/"
JOBS = [
    ("gltf", OWN + "sparse.gltf", "text"), ("gltf", DATA + "lights.gltf", "text"), ("gltf", DATA + "skin_anim.gltf", "text"),
    ("gltf", DATA + "textured_quad.glb", "bin"), ("vrxpb", OWN + "quad.vrx.pb", "bin"),
    ("vrxpb", OWN + "object_star_anim.vrx.pb", "bin"), ("vrx", DATA + "quad.vrx", "bin"), ("obj", DATA + "quad.obj", "text"),
    ("ktx", OWN + "a.ktx2", "bin"), ("ktx", OWN + "a.ktx", "bin"), ("hdr", OWN + "a.hdr", "text"), ("hdr", OWN + "a.hdr", "bin"),
    ("drc", DATA + "sphere_0.drc", "bin"), ("drc", DATA + "sphere_7.drc", "bin"), ("drc", DATA + "sphere_10.drc", "bin"),
    ("gguf", DATA + "quant.gguf", "bin"), ("st", DATA + "sample.safetensors", "text"), ("st", DATA + "sample.safetensors", "bin"),
] + [("image", DATA + f, "bin") for f in (
    "j420.jpg", "jprog420.jpg", "jprog_rst.jpg", "jseq_scans.jpg", "jgray.jpg", "exif_6.jpg", "j422.jpg",
    "i_rgba16.png", "p4.png", "i_p2.png", "rgb8_split.png", "g16_trns.png")]
STEP = 400


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=3)
    ap.add_argument("--from", type=int, default=0, dest="base")
    ap.add_argument("--only", default="")
    ap.add_argument("--memory", type=int, default=200)
    a = ap.parse_args()
    subprocess.run([os.environ.get("ESKIUC", "eskiuc"), "build", "-O1", "--asan"], cwd=HERE, check=True)
    env = dict(os.environ, ASAN_OPTIONS="allocator_may_return_null=1:quarantine_size_mb=8:hard_rss_limit_mb=900:"
               "detect_leaks=0:max_allocation_size_mb=%d" % a.memory)
    seen = set()
    for kind, path, mode in JOBS:
        if a.only not in kind + path:
            continue
        at, cases, crashes, end = a.base, 0, 0, time.time() + a.seconds
        while time.time() < end and crashes < 25:
            cmd = [HERE + "/build/gpu_fuzz", kind, path, str(at), str(at + STEP), mode]
            try:
                r = subprocess.run(cmd, capture_output=True, cwd=ROOT, env=env, timeout=20)
                err, why = r.stderr, ""
            except subprocess.TimeoutExpired as e:
                r, err, why = None, e.stderr or b"", "no end"
            if r is not None and r.returncode == 0:
                at += STEP
                cases += STEP
                continue
            last = re.findall(rb"^(\d+)$", err, re.M)
            case = int(last[-1]) if last else at
            frames = [f.decode() for f in re.findall(rb"#\d+ 0x[0-9a-f]+ in ([^\s+]+)", err) if not f.startswith((b"_asan", b"__"))][:3]
            key = (why or "exit %d" % r.returncode) + " in " + " < ".join(frames)
            crashes += 1
            cases += case - at
            at = case + 1
            if key not in seen:
                seen.add(key)
                print("CRASH %s %s %s case %d: %s" % (kind, os.path.basename(path), mode, case, key), flush=True)
        print("%s %s %s: %d cases, %d crashes" % (kind, os.path.basename(path), mode, cases, crashes), flush=True)
    return 1 if seen else 0


sys.exit(main())
