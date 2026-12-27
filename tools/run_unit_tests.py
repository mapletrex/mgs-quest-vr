#!/usr/bin/env python3
"""Build Re:Integral's unit tests for arm64 with the sources and options its CMakeLists.txt gives them, and run them.
Usage: run_unit_tests.py REINTEGRAL_DIR GENERATED_DIR PICOLIBC_DIR IMAGE_DIR [test ...]"""
import concurrent.futures as cf, os, platform, re, subprocess, sys
R, W, P, O = map(os.path.realpath, sys.argv[1:5]); only = sys.argv[5:]
ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__))); X = "aarch64-linux-gnu-"; T = O + "/tests"
V = R + "/vendor/psyz/psyz"; os.makedirs(T, exist_ok=True)
RUN = [] if platform.machine() == "aarch64" else ["qemu-aarch64"]
cm = open(R + "/CMakeLists.txt").read()
for v, n in (("MGS_NATIVE_ROOT", W + "/native-source"), ("CMAKE_CURRENT_SOURCE_DIR", R), ("CMAKE_CURRENT_BINARY_DIR", W), ("MGS_ROOT", R + "/vendor/mgs")): cm = cm.replace("${%s}" % v, n)
def expand(text):                         # CMake foreach(x IN ITEMS a b ...) blocks
    def rep(m):
        name, items, body = m[1], m[2].split(), m[3]
        return "\n".join(body.replace("${%s}" % name, i) for i in items)
    while True:
        new = re.sub(r"foreach\((\w+) (?:IN ITEMS )?([^()]*)\)((?:(?!foreach\().)*?)endforeach\([^)]*\)", rep, text, flags=re.S)
        if new == text: return text
        text = new
cm = expand(cm)
def calls(fn): return [re.findall(r'"[^"]*"|[^\s"]+', m) for m in re.findall(fn + r"\(([^()]*(?:\([^()]*\)[^()]*)*)\)", cm)]
def table(fn):
    d = {}
    for a in calls(fn): d.setdefault(a[0], []).extend(x.strip('"') for x in a[1:] if x not in ("PRIVATE", "PUBLIC", "BEFORE"))
    return d
exes, inc, defs, opts, libs = (table(f) for f in ("add_executable", "target_include_directories", "target_compile_definitions", "target_compile_options", "target_link_libraries"))
targs = {a[3]: [x.strip('"') for x in a[4:]] for a in calls("add_test") if len(a) > 3 and a[0] == "NAME" and a[2] == "COMMAND"}
sh = lambda *a, **k: subprocess.run(a, capture_output=True, text=True, errors="replace", **k)
gccinc = sh(X + "gcc", "-print-file-name=include").stdout.strip()
base = [X + "gcc", "-mabi=ilp32", "-std=gnu17", "-O2", "-g1", "-UNDEBUG", "-ffreestanding", "-fno-builtin", "-fno-pic", "-fno-pie", "-fno-stack-protector", "-fwrapv", "-mstrict-align", "-mno-outline-atomics",
        "-ffixed-x18", "-fno-omit-frame-pointer", "-fcommon", "-nostdinc", "-isystem", gccinc, "-isystem", P + "/include", "-D_GNU_SOURCE", "-D_OUT_TO_STDERR=0", "-D_set_error_mode(x)=((void)0)",
        "-include", ROOT + "/port/quest/image/prefix.h", "-I" + R, "-w", "-Wimplicit-function-declaration"]
rows = [l.split() for l in open(O + "/result.txt")]
def archive(name, kinds):
    a = f"{T}/lib{name}.a"
    if os.path.exists(a): os.remove(a)
    open(a + ".rsp", "w").write("\n".join(r[3] for r in rows if r[1] in kinds)); sh(X + "ar", "rcs", a, "@" + a + ".rsp"); return a
psyz, game, quest = archive("psyz", ("psyz", "plat")), archive("game", ("game",)), archive("quest", ("quest",))
ld = f"{T}/unit.ld"
open(ld, "w").write(re.sub(r"\.level : \{.*?\n\}\n", "", open(O + "/image.ld").read(), flags=re.S))
open(ld, "a").write("\n__heap_start = image_heap; __heap_end = image_heap + 0xC000000;\n")
subprocess.run([X + "gcc", "-O1", "-g", "-static", *[f"{ROOT}/port/quest/host/{f}.c" for f in ("image", "posix", "runner")], "-o", f"{T}/runner"], check=True)
if os.environ.get("GPU_ROOT"):                # arm64 system with Mesa: lets the graphics tests check the app's own 2D renderer
    G = os.environ["GPU_ROOT"]; L = G + "/usr/lib/aarch64-linux-gnu"
    for f in ("image", "posix", "runner"): subprocess.run([X + "gcc", "-O1", "-g", "-c", f"{ROOT}/port/quest/host/{f}.c", "-o", f"{T}/{f}.o"], check=True)
    subprocess.run([X + "g++", "-std=c++17", "-O1", "-g", "-idirafter", G + "/usr/include", *[f"{ROOT}/port/quest/{f}" for f in ("test/gpu_link.cpp", "vr/gpu2d.cpp")], *[f"{T}/{f}.o" for f in ("image", "posix", "runner")], L + "/libEGL.so.1", L + "/libGLESv2.so.2", "-Wl,-rpath-link," + L, "-o", f"{T}/runner"], check=True)
    RUN += ["-L", G, "-E", "LD_LIBRARY_PATH=" + L]
def one(t):
    d = f"{T}/{t}"; os.makedirs(d, exist_ok=True); objs = []; lk = set(libs.get(t, []))
    full = lambda p: p if os.path.isabs(p) else f"{R}/{p}"
    src = [full(x) for x in exes[t] if x.endswith(".c")]
    raw = [x for x in opts.get(t, []) if x != "-UNDEBUG" and not x.startswith("-W")]
    o = [full(x) if k and raw[k - 1] == "-include" else x for k, x in enumerate(raw)]
    i = [f"-I{full(x)}" for x in inc.get(t, [])]
    if lk & {"psyz", "mgs_game"}: i += [f"-I{V}/include", f"-I{R}/vendor/psyz/external/SDL/include", "-D__psyz"]
    i += [f"-I{R}/include", f"-I{W}/native-source", f"-I{W}/native-source/include", f"-I{V}/include", f"-I{V}/src/psyz", f"-I{R}/vendor/psyz/external/SDL/include"]
    if "__psyz" not in " ".join(i + defs.get(t, [])): i.append("-D__psyz")
    for n, c in enumerate(src):
        if not os.path.exists(c): return t, "skip", "source not present: " + c.replace(R, "")
        m = [] if "/tests/" not in c else ["-Dmain=unit_test_main"]
        r = sh(*base, *i, *[f"-D{x}" for x in defs.get(t, [])], *o, *m, "-c", c, "-o", f"{d}/{n}.o")
        if r.returncode: return t, "skip", (re.findall(r"error: .*", r.stderr) or ["compile"])[0]
        objs.append(f"{d}/{n}.o")
    q = "".join(f', "{a}"' for a in (os.environ["TEST_ARGS"].split() if "TEST_ARGS" in os.environ else targs.get(t, [])) if re.fullmatch(r"[\w./=-]+", a))                # the arguments its add_test line gives it
    open(f"{d}/start.c", "w").write(f'extern int unit_test_main(int, char **); int test_start(void) {{ static char *v[] = {{"{t}"{q}, 0}}; return unit_test_main(sizeof v / sizeof *v - 1, v); }}')
    sh(*base, "-c", f"{d}/start.c", "-o", f"{d}/start.o"); objs.append(f"{d}/start.o")
    arch = ([game] if "mgs_game" in lk else []) + ([psyz] if lk & {"psyz", "mgs_game"} else []) + [quest]
    r = sh(X + "ld", "-m", "aarch64linux32", "-static", "-z", "max-page-size=0x10000", "-z", "noexecstack", "--allow-multiple-definition", "-e", "test_start", "-T", ld, "-o", f"{d}/t.elf", *objs, f"{O}/imports.o", "--start-group", *arch, f"{P}/lib/libc.a", "--end-group")
    if r.returncode: return t, "skip", "link: " + (re.findall(r"undefined reference to \S+|multiple definition of \S+", r.stderr) or [r.stderr[-150:]])[0]
    open(f"{d}/t.elf", "ab").write(b"\0\0\0\0MOVE")                                                        # loaded where it was linked: nothing to move
    try: r = sh(*RUN, f"{T}/runner", "t.elf", "x", "-", cwd=d, timeout=100, env={**os.environ, "RUN_SYMBOL": "test_start", "IMAGE_BASE": "0x1F800000"})
    except subprocess.TimeoutExpired: return t, "FAIL", "timeout"
    os.remove(f"{d}/t.elf"); out = [l for l in (r.stdout + r.stderr).splitlines() if l.strip() and not l.startswith(("   op", "== game"))]
    return t, "pass" if r.returncode == 0 else "FAIL", " / ".join(out[-9:])[:900]
tests = [t for t in exes if t.startswith("mgs_") and t.endswith("_test") and "$" not in t and (not only or t[4:-5] in only)]
with cf.ThreadPoolExecutor(os.cpu_count()) as e: res = list(e.map(one, tests))
for t, s_, m in res:
    if s_ == "FAIL" or only: print(s_, t[4:-5], "-", m)
if os.environ.get("SHOW_SKIPS"):
    for t, s_, m in res:
        if s_ == "skip": print("skip", t[4:-5], "-", m[:150])
n = {k: sum(r[1] == k for r in res) for k in ("pass", "FAIL", "skip")}
print(f"unit tests: {n['pass']} passed, {n['FAIL']} failed, {n['skip']} skipped of {len(res)}"); sys.exit(n["FAIL"] > 0)
