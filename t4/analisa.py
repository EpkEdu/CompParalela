#!/usr/bin/env python3
"""analisa.py - le as saidas do Slurm (results/slurm/*.out) e gera tabelas e graficos do T4.

Uso:  python3 analisa.py results/slurm/bf-serial-A.out results/slurm/bf-forte-B.out [...]
      (ou um diretorio; se houver varios jobs do mesmo tipo, o de maior numero vence)
Saidas: results/tabelas.md, results/speedup.png, results/fases.png
Cada execucao e delimitada por uma linha '### tipo chave=valor ...' seguida de HOSTS/TIME/PHASES/RESULT.
"""
import sys, re, glob, os, statistics as st
from collections import defaultdict

def med(x): return st.median(x) if x else float("nan")

def parse(path):
    runs, cur = [], None
    for ln in open(path, errors="replace"):
        ln = ln.rstrip("\n")
        if ln.startswith("### ") and "=" in ln and re.match(r"### (serial|forte|coletiva|ht)\b", ln):
            kv = dict(re.findall(r"(\w+)=(\S+)", ln))
            cur = {"kind": ln.split()[1], **kv, "t": {}}
            runs.append(cur)
        elif cur is not None and ln.split(" ")[0] in ("HOSTS", "TIME", "PHASES", "RESULT", "RANKT"):
            tag, *rest = ln.split()
            d = dict(x.split("=", 1) for x in rest)
            if tag == "RANKT": cur.setdefault("rankt", []).append(d)
            else: cur.setdefault(tag, {}).update(d)
    return runs

def jobid(p):
    m = re.search(r"-(\d+)\.out$", p); return int(m.group(1)) if m else 0

def main():
    files = []
    for a in sys.argv[1:]:
        files += sorted(glob.glob(os.path.join(a, "*.out"))) if os.path.isdir(a) else [a]
    if not files: sys.exit(__doc__)
    best = {}
    for f in files:                      # um arquivo por tipo: o de maior id
        rs = parse(f)
        if rs:
            k = rs[0]["kind"]
            if k not in best or jobid(f) > jobid(best[k][0]): best[k] = (f, rs)
    out = []
    def P(s=""): out.append(s)

    # ---- sequencial: T1, s e referencia de equivalencia
    ser = best.get("serial", (None, []))[1]
    if not ser: sys.exit("falta a saida de 01_serial.sbatch")
    ref = ser[0]["RESULT"]
    key = lambda r: tuple(r.get(k) for k in ("R", "C", "W", "seed", "iters", "sum", "maxd", "poscheck"))
    T1 = med([float(r["TIME"]["total"]) for r in ser])
    s_list = [(float(r["TIME"]["setup"]) + float(r["TIME"]["final"])) / float(r["TIME"]["total"]) for r in ser]
    s = med(s_list)
    P("# Resultados T4 - Bellman-Ford em grade (fases paralelas)\n")
    P(f"Arquivos: " + ", ".join(f"{k}={os.path.basename(v[0])}" for k, v in best.items()) + "\n")
    P(f"Grade {ref['R']}x{ref['C']}, pesos 1..{ref['W']}, semente {ref['seed']}; "
      f"referencia: iters={ref['iters']} soma={ref['sum']} max={ref['maxd']} poscheck={ref['poscheck']}\n")
    tt = [float(r["TIME"]["total"]) for r in ser]
    P(f"Sequencial: mediana T1 = {T1:.3f} s (min {min(tt):.3f}, max {max(tt):.3f}, {len(tt)} execucoes); "
      f"s = (setup+final)/total = {s:.5f}  (setup {med([float(r['TIME']['setup']) for r in ser]):.4f} s, "
      f"final {med([float(r['TIME']['final']) for r in ser]):.4f} s)\n")

    # ---- equivalencia
    bad, tot = 0, 0
    for k, (f, rs) in best.items():
        for r in rs:
            if "RESULT" in r:
                tot += 1
                if key(r["RESULT"]) != key(ref): bad += 1; P(f"DIVERGENTE: {r}")
    P(f"Equivalencia: {tot} execucoes conferidas contra a sequencial (iters, soma, max, poscheck): {bad} divergentes.\n")

    # ---- forte
    fo = best.get("forte", (None, []))[1]
    byP = defaultdict(list)
    for r in fo: byP[int(r["P"])].append(r)
    Ps = sorted(byP)
    rows = {}
    if Ps:
        P("## Speed-up e eficiencia (forte, mediana de cada P)\n")
        P("| P | nos | T(P) s | min-max s | S=T1/T | E=S/P | Amdahl S | E Amdahl |")
        P("|--:|--:|--:|--:|--:|--:|--:|--:|")
        for p in Ps:
            ts = [float(r["TIME"]["total"]) for r in byP[p]]
            tp = med(ts); S = T1 / tp; am = 1 / (s + (1 - s) / p)
            rows[p] = dict(T=tp, S=S, E=S / p, A=am)
            P(f"| {p} | {byP[p][0]['HOSTS']['nos']} | {tp:.3f} | {min(ts):.3f}-{max(ts):.3f} | {S:.2f} | {S/p:.3f} | {am:.2f} | {am/p:.3f} |")
        P()
        P("## Divisao do tempo por fase (media entre processos; mediana das execucoes)\n")
        P("| P | iters | comp s | verif. media s | verif. MIN s | espera (media-min) s | troca s | outros s | %comp | %verif | %troca | min verif/iter us | troca/iter us |")
        P("|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|")
        for p in Ps:
            g = lambda k: med([float(r["PHASES"][k]) for r in byP[p]])
            comp, vm, vmin, ex = g("comp_mean"), g("ver_mean"), g("ver_min"), g("exch_mean")
            tp = rows[p]["T"]; it = int(byP[p][0]["RESULT"]["iters"]); out_ = tp - comp - vm - ex
            rows[p].update(comp=comp, vm=vm, vmin=vmin, ex=ex, out=out_)
            P(f"| {p} | {it} | {comp:.3f} | {vm:.3f} | {vmin:.3f} | {vm-vmin:.3f} | {ex:.3f} | {out_:.3f} | "
              f"{100*comp/tp:.1f} | {100*vm/tp:.1f} | {100*ex/tp:.1f} | {1e6*vmin/it:.1f} | {1e6*ex/it:.1f} |")
        P()
        # desbalanceamento: max/media da computacao
        P("Desbalanceamento da fase 1 (comp_max / comp_mean): " +
          ", ".join(f"P={p}: {med([float(r['PHASES']['comp_max'])/float(r['PHASES']['comp_mean']) for r in byP[p]]):.2f}" for p in Ps) + "\n")

    # ---- coletiva
    co = best.get("coletiva", (None, []))[1]
    if co:
        P("## Coletiva da verificacao: MPI_Allreduce x P MPI_Bcast (mediana)\n")
        P("| P | coletiva | T(P) s | verif. MIN s | verif. MIN/iter us | verif. media s |")
        P("|--:|--|--:|--:|--:|--:|")
        d = defaultdict(list)
        for r in co: d[(int(r["P"]), r["c"])].append(r)
        for (p, c) in sorted(d):
            rs = d[(p, c)]; it = int(rs[0]["RESULT"]["iters"])
            vmin = med([float(r["PHASES"]["ver_min"]) for r in rs])
            P(f"| {p} | {c} | {med([float(r['TIME']['total']) for r in rs]):.3f} | {vmin:.3f} | {1e6*vmin/it:.1f} | "
              f"{med([float(r['PHASES']['ver_mean']) for r in rs]):.3f} |")
        P()

    # ---- HT
    ht = best.get("ht", (None, []))[1]
    if ht:
        P("## Efeito do HT: mesmo P, com e sem HT (mediana)\n")
        P("| P | nos | proc/no | HT | T(P) s | comp s | verif. media s | troca s |")
        P("|--:|--:|--:|--|--:|--:|--:|--:|")
        d = defaultdict(list)
        for r in ht: d[(int(r["P"]), int(r["nos"]))].append(r)
        for (p, n) in sorted(d):
            rs = d[(p, n)]
            gg = lambda k: med([float(r["PHASES"][k]) for r in rs])
            P(f"| {p} | {n} | {p//n} | {'sim' if p//n > 8 else 'nao'} | {med([float(r['TIME']['total']) for r in rs]):.3f} | "
              f"{gg('comp_mean'):.3f} | {gg('ver_mean'):.3f} | {gg('exch_mean'):.3f} |")
        P()

    os.makedirs("results", exist_ok=True)
    open("results/tabelas.md", "w").write("\n".join(out) + "\n")
    print("\n".join(out))

    # ---- graficos
    try:
        import matplotlib; matplotlib.use("Agg")
        import matplotlib.pyplot as plt
    except ImportError:
        print("(matplotlib ausente: so as tabelas foram geradas)"); return
    if Ps:
        fig, ax = plt.subplots(1, 2, figsize=(9, 3.6))
        ax[0].plot(Ps, Ps, "k--", label="ideal $S=P$")
        ax[0].plot(Ps, [rows[p]["A"] for p in Ps], "r-.", label=f"teto de Amdahl ($s$={s:.4f})")
        ax[0].plot(Ps, [rows[p]["S"] for p in Ps], "o-", label="medido")
        ax[0].set_xscale("log", base=2); ax[0].set_yscale("log", base=2)
        ax[0].set_xticks(Ps); ax[0].set_xticklabels(Ps); ax[0].set_yticks(Ps); ax[0].set_yticklabels(Ps)
        ax[0].set_xlabel("processos P"); ax[0].set_ylabel("speed-up"); ax[0].legend(fontsize=8); ax[0].grid(alpha=.3)
        ax[0].axvline(32, color="gray", lw=.6); ax[0].text(34, 1.1, "HT", color="gray", fontsize=8)
        ax[1].plot(Ps, [rows[p]["E"] for p in Ps], "o-")
        ax[1].set_xscale("log", base=2); ax[1].set_xticks(Ps); ax[1].set_xticklabels(Ps)
        ax[1].set_ylim(0, 1.1); ax[1].set_xlabel("processos P"); ax[1].set_ylabel("eficiencia $S/P$"); ax[1].grid(alpha=.3)
        fig.tight_layout(); fig.savefig("results/speedup.png", dpi=200)
        fig, ax = plt.subplots(figsize=(6.2, 3.6))
        x = range(len(Ps)); bot = [0] * len(Ps)
        for lab, vals, kw in (("computação local", [rows[p]["comp"] for p in Ps], {}),
                              ("verificação: custo (mín.)", [rows[p]["vmin"] for p in Ps], {}),
                              ("verificação: espera (média−mín.)", [rows[p]["vm"] - rows[p]["vmin"] for p in Ps], {"hatch": "//"}),
                              ("troca de bordas", [rows[p]["ex"] for p in Ps], {})):
            ax.bar(x, vals, bottom=bot, label=lab, edgecolor="k", linewidth=.4, **kw)
            bot = [b + v for b, v in zip(bot, vals)]
        ax.set_xticks(list(x)); ax.set_xticklabels(Ps); 
        ax.set_xlabel("processos P"); ax.set_ylabel("tempo por processo (s, média)")
        ax.legend(fontsize=7, loc="lower center", bbox_to_anchor=(0.5, 1.0), ncol=2, frameon=False)
        fig.tight_layout(); fig.savefig("results/fases.png", dpi=200)
        print("graficos: results/speedup.png results/fases.png")

if __name__ == "__main__":
    main()
