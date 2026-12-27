"""Retarget Blood's armv7 IR at 32-bit C: narrow.py IR_DIR. Rewrites calls whose C prototype holds
an address or size Blood spells i64, and writes b32_thunks.ll with one narrowing thunk for each."""
import pathlib, re, sys
SHIMMED = set("dlopen dlsym ANativeWindow_lock pthread_cond_timedwait_monotonic_np clock_gettime nanosleep getrlimit mmap pthread_create pthread_key_create uname fstat syscall".split())
REAL64 = set("strtoll strtoull".split())
OURS = re.compile(r"blood|^qfn|^llvm\.")
root = pathlib.Path(sys.argv[1])
files = [f for f in sorted(root.glob("*.ll")) if f.name != "b32_thunks.ll"]
text = {f: f.read_text() for f in files}
defined = {m for t in text.values() for m in re.findall(r'^define [^\n]*?@"?([\w$.]+)"?\(', t, re.M)}
decl = re.compile(r"^declare ([^@\n]*)@([\w$.]+)\(([^\n]*?)\)([^\n]*)$", re.M)
thunks, names, wide_open = {}, set(), False
for t in text.values():
    for ret, name, params, _ in decl.findall(t):
        if name in SHIMMED or name.startswith(("ui_text_", "ui_measure_")): names.add(name); continue
        if OURS.search(name) or name in defined or name in REAL64 or name == "open": continue
        if "i64" not in ret and "i64" not in params: continue
        if "..." in params: sys.exit(f"variadic {name}({params}) needs a hand shim")
        shape = (re.sub(r"\b(noundef|zeroext|signext|noalias|hidden)\b", "", ret).split()[-1],
                 [p.split()[0] for p in params.split(",") if p.strip()])
        if thunks.setdefault(name, shape) != shape: sys.exit(f"{name}: {thunks[name]} vs {shape}")
        names.add(name)
out = ['target datalayout = "e-m:e-p:32:32-Fi8-i64:64-v128:64:128-a:0:32-n32-S64"', 'target triple = "armv7a-unknown-linux-androideabi30"']
for name, (ret, ps) in sorted(thunks.items()):
    n = lambda ty: "i32" if ty == "i64" else ty
    out.append(f"declare {n(ret)} @{name}({', '.join(map(n, ps))})")
    out.append(f"define hidden {ret} @b32_{name}({', '.join(f'{p} %a{i}' for i, p in enumerate(ps))}) {{")
    out += [f"  %n{i} = trunc i64 %a{i} to i32" for i, p in enumerate(ps) if p == "i64"]
    call = f"call {n(ret)} @{name}({', '.join(f'{n(p)} %{chr(110) if p == chr(105)+chr(54)+chr(52) else chr(97)}{i}' for i, p in enumerate(ps))})"
    if ret == "void": out += ["  " + call, "  ret void", "}"]
    elif ret == "i64": out += ["  %r = " + call, f"  %w = {'sext' if name in ('sysconf',) or name in ('send','recv','sendto','recvfrom','readlink','sendfile') else 'zext'} i32 %r to i64", "  ret i64 %w", "}"]
    else: out += ["  %r = " + call, f"  ret {ret} %r", "}"]
(root / "b32_thunks.ll").write_text("\n".join(out) + "\n")
swap = re.compile(r"@(" + "|".join(sorted(names, key=len, reverse=True)) + r")(?![\w$.])") if names else None
for f, t in text.items():
    # Java and C reach the app through android32.c, which widens their arguments first.
    t = re.sub(r"^(define [^@\n]*)@(Java_\w+|uname)\(", r"\1@wide_\2(", t, flags=re.M)
    t = re.sub(r"@(Java_\w+)(?=[, \])])", r"@wide_\1", t)
    if swap: t = swap.sub(r"@b32_\1", t)
    t = re.sub(r"@open\(i64", "@b32_open_wide(i64", t)
    if re.search(r"@open\(", t) and not re.search(r"^declare [^\n]*@open\(", t, re.M):
        t += "\ndeclare i32 @open(ptr, i32, ...)\n"
    t = re.sub(r"@environ(?![\w$.])", "@b32_environ", t)
    t = re.sub(r"@main\(", "@b32_main(", t)
    f.write_text(t)
print("thunks", " ".join(sorted(thunks)))
print("shims ", " ".join(sorted(names - set(thunks))))
