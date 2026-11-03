#!/usr/bin/env python3
"""analisa.py - recalcula tabelas e graficos do T2 a partir das saidas do Slurm.

    python3 analisa.py results/slurm/*.out [--saida results] [--g-escolhido G]

Le as linhas de formato fixo impressas pelos programas (RESULT, SLAVE,
BALANCE, MASTER, PLACEMENT, PINGPONG_SUMMARY, TASKTIME) e escreve:
    <saida>/tabelas.md      uma tabela por experimento (mediana, min, max)
    <saida>/speedup.png     speed-up da forte com a reta ideal
    <saida>/eficiencia.png  eficiencia da forte e da fraca
Tags usadas pelos scripts: serial, serial_v, forte, fraca, gran, prof, pingpong.
"""
import argparse
import re
import sys
from collections import defaultdict
from statistics import median

M64 = (1 << 64) - 1


def kv(line):
    """'RESULT a=1 b=x' -> {'a': '1', 'b': 'x'}"""
    return dict(p.split("=", 1) for p in line.split()[1:] if "=" in p)


def parse(paths):
    """Devolve (execucoes, pingpongs, tasktimes). Os SLAVE/BALANCE/MASTER/
    PLACEMENT impressos antes de um RESULT pertencem a ele."""
    runs, pings, tasktimes = [], [], []
    pend = {"slaves": [], "balance": None, "master": None, "placement": []}
    for path in paths:
        with open(path, errors="replace") as f:
            for line in f:
                line = line.strip()
                head = line.split(" ", 1)[0]
                if head == "SLAVE":
                    pend["slaves"].append(kv(line))
                elif head == "BALANCE":
                    pend["balance"] = kv(line)
                elif head == "MASTER":
                    pend["master"] = kv(line)
                elif head == "PLACEMENT":
                    pend["placement"].append(kv(line))
                elif head == "PINGPONG_SUMMARY":
                    pings.append(kv(line))
                elif head == "TASKTIME":
                    tasktimes.append(kv(line))
                elif head == "RESULT":
                    r = kv(line)
                    r.update(pend)
                    runs.append(r)
                    pend = {"slaves": [], "balance": None, "master": None, "placement": []}
    return runs, pings, tasktimes


def stats(xs):
    return min(xs), median(xs), max(xs)


def md_table(header, rows):
    out = ["| " + " | ".join(header) + " |", "|" + "|".join("---" for _ in header) + "|"]
    out += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(out) + "\n"


def fmt(x, nd=4):
    return f"{x:.{nd}f}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("logs", nargs="+")
    ap.add_argument("--saida", default="results")
    ap.add_argument("--g-escolhido", type=int, default=None,
                    help="G da tabela por escravo (default: o de menor tempo mediano em 'gran')")
    a = ap.parse_args()

    runs, pings, tasktimes = parse(a.logs)
    if not runs:
        sys.exit("Nenhuma linha RESULT encontrada nos arquivos.")
    md = []

    # ---------- T1 e equivalencia -------------------------------------------
    ser = [r for r in runs if r["version"] == "seq" and r["timed"] == "0" and r["reps"] == "1"]
    if not ser:
        sys.exit("Sem execucoes sequenciais (tag serial): T1 indefinido.")
    ref = ser[0]
    n_ref, d_ref = ref["n"], ref["depth"]
    ser = [r for r in ser if r["n"] == n_ref and r["depth"] == d_ref]
    t1s = [float(r["time"]) for r in ser]
    T1 = median(t1s)
    ntasks_ref = int(ref["ntasks"])
    sol1 = int(ref["solutions"])
    pc1 = int(ref["poscheck"])
    sumcnt1 = int(ref["sumcnt1"])
    nsub = int(ref["nsub"])
    md.append(f"## T1 (sequencial, N={n_ref}, profundidade={d_ref})\n")
    mn, md_, mx = stats(t1s)
    md.append(md_table(["execucoes", "min (s)", "mediana (s)", "max (s)", "tarefas", "solucoes"],
                       [[len(t1s), fmt(mn), fmt(md_), fmt(mx), ntasks_ref, sol1]]))

    # equivalencia: toda execucao (seq e mpi) com o mesmo (n, depth) contra a referencia.
    # Com R replicas: solucoes = R*sol1 e poscheck = R*pc1 + nsub*sumcnt1*R(R-1)/2 (mod 2^64),
    # o que permite conferir a fraca sem rodar a sequencial com R replicas.
    bad, checked = [], 0
    for r in runs:
        if r["n"] != n_ref or r["depth"] != d_ref:
            continue
        R = int(r["reps"])
        exp_sol = R * sol1
        exp_pc = (R * pc1 + nsub * sumcnt1 * (R * (R - 1) // 2)) & M64
        checked += 1
        if int(r["solutions"]) != exp_sol or int(r["poscheck"]) != exp_pc or r["known"] == "FAIL":
            bad.append((r["version"], r["tag"], r["procs"], r["reps"], r["g"]))
    md.append("## Equivalencia entre a sequencial e a paralela\n")
    md.append(f"{checked} execucoes conferidas (solucoes e checksum sensivel a posicao, "
              f"`poscheck`) contra a sequencial: **{len(bad)} divergentes**. "
              f"Divergencias: {bad if bad else 'nenhuma'}.\n")

    mpi = [r for r in runs if r["version"] == "mpi" and r["n"] == n_ref]
    by = lambda tag: [r for r in mpi if r["tag"] == tag]

    # ---------- forte --------------------------------------------------------
    strong = {}
    for r in by("forte"):
        strong.setdefault(int(r["procs"]), []).append(float(r["time"]))
    rows = []
    for P in sorted(strong):
        mn, med, mx = stats(strong[P])
        S = T1 / med
        rows.append([P, len(strong[P]), fmt(mn), fmt(med), fmt(mx), fmt(S, 2),
                     f"{fmt(T1 / mx, 2)}-{fmt(T1 / mn, 2)}", fmt(S / P, 3), fmt((P - 1) / P, 3)])
    md.append("## Escalabilidade forte\n")
    md.append(md_table(["P", "exec", "min (s)", "mediana (s)", "max (s)", "S (mediana)",
                        "S (faixa)", "E = S/P", "teto (P-1)/P"], rows))

    # ---------- fraca --------------------------------------------------------
    weak = {}
    wtasks = {}
    for r in by("fraca"):
        P = int(r["procs"])
        weak.setdefault(P, []).append(float(r["time"]))
        wtasks[P] = int(r["ntasks"])
    rows = []
    for P in sorted(weak):
        mn, med, mx = stats(weak[P])
        rows.append([P, len(weak[P]), wtasks[P], fmt(wtasks[P] / ntasks_ref, 2), fmt(mn), fmt(med),
                     fmt(mx), fmt(T1 / med, 3), fmt((P - 1) / P, 3)])
    md.append("## Escalabilidade fraca\n")
    md.append("Trabalho medido em tarefas (cada tarefa tem o mesmo custo: sao copias das mesmas "
              f"subarvores). Referencia: {ntasks_ref} tarefas.\n")
    md.append(md_table(["P", "exec", "tarefas", "trabalho / referencia", "min (s)", "mediana (s)",
                        "max (s)", "E_fraca = T1/TP", "teto (P-1)/P"], rows))

    # ---------- granularidade -----------------------------------------------
    def table_group(tag, key, label):
        grp = defaultdict(list)
        for r in by(tag):
            grp[int(r[key])].append(r)
        rows = []
        for k in sorted(grp):
            rs = grp[k]
            ts = [float(r["time"]) for r in rs]
            mn, med, mx = stats(ts)
            f = lambda name: [float(r[name]) for r in rs if name in r]
            im, tl, mu = f("imbalance"), f("tail"), f("master_util")
            rows.append([k, len(rs), rs[0]["ntasks"], rs[0]["nchunks"], fmt(mn), fmt(med), fmt(mx),
                         fmt(median(im), 3) if im else "-", fmt(median(tl), 4) if tl else "-",
                         fmt(median(mu), 3) if mu else "-"])
        return md_table([label, "exec", "tarefas", "mensagens", "min (s)", "mediana (s)", "max (s)",
                         "busy_max/busy_medio", "cauda (s)", "util. mestre"], rows), grp

    t, ggrp = table_group("gran", "g", "G (tarefas/msg)")
    md.append("## Granularidade: tarefas por mensagem (G), P fixo\n")
    md.append(t)
    t, _ = table_group("prof", "depth", "profundidade")
    md.append("## Granularidade: tamanho da tarefa (profundidade), P fixo\n")
    md.append(t)

    # ---------- por escravo --------------------------------------------------
    if ggrp:
        g_ch = a.g_escolhido or min(ggrp, key=lambda k: median(float(r["time"]) for r in ggrp[k]))
        rs = sorted(ggrp.get(g_ch, []), key=lambda r: float(r["time"]))
        if rs:
            r = rs[len(rs) // 2]   # execucao de tempo mediano
            md.append(f"## Por escravo (G={g_ch}, execucao de tempo mediano, P={r['procs']})\n")
            md.append("Distribuicao dos processos: " +
                      "; ".join(f"{p['host']}: {p['procs']} (ranks {p['ranks']})" for p in r["placement"]) + "\n")
            md.append(md_table(["rank", "no", "tarefas", "lotes", "ocupado (s)", "ocioso (s)", "termino (s)"],
                               [[s["rank"], s["host"], s["tasks"], s["chunks"], s["busy"], s["idle"], s["t_end"]]
                                for s in r["slaves"]]))
            if r["balance"]:
                b = r["balance"]
                md.append(f"Balanceamento: tarefas {b['tasks_min']}..{b['tasks_max']}, "
                          f"busy_max/busy_medio = {b['imbalance']}, cauda (ultimo termino - primeiro) = "
                          f"{b['tail']} s.\n")
            if r["master"]:
                m = r["master"]
                md.append(f"Mestre: {m['msgs']} mensagens, {m['us_per_msg']} us de processamento por "
                          f"mensagem, ocupacao = {m['util']}.\n")

    # ---------- computacao x comunicacao ------------------------------------
    tt = next((x for x in tasktimes), None)
    if pings:
        task_mean = float(tt["mean"]) if tt else None
        pp = defaultdict(list)
        for p in pings:
            pp[int(p["g"])].append(p)
        rows = []
        for g in sorted(pp):
            p = pp[g][0]
            intra, inter = float(p["intra_mean_us"]), float(p["inter_mean_us"])
            comp = g * task_mean * 1e6 if task_mean else None
            ratio = lambda c, x: fmt(c / x, 1) if (c and x > 0) else "-"
            rtt = lambda x: fmt(x, 2) if x >= 0 else "-"   # -1 = nao havia par nesse caso
            rows.append([g, p["bytes_out"], p["bytes_back"], rtt(intra), rtt(inter),
                         fmt(comp, 1) if comp else "-", ratio(comp, intra), ratio(comp, inter)])
        md.append("## Computacao x comunicacao de um lote\n")
        if tt:
            md.append(f"Tarefa media (sequencial, -v): {fmt(task_mean * 1e6, 1)} us; "
                      f"minima {fmt(float(tt['min']) * 1e6, 1)} us; "
                      f"maxima {fmt(float(tt['max']) * 1e6, 1)} us "
                      f"(max/media = {tt['max_over_mean']}).\n")
        md.append(md_table(["G", "bytes ida", "bytes volta", "ida e volta no no (us)",
                            "ida e volta entre nos (us)", "computacao do lote (us)",
                            "razao comp/com (no)", "razao comp/com (entre nos)"], rows))

    # ---------- graficos -----------------------------------------------------
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    if strong:
        Ps = sorted(strong)
        S = [T1 / median(strong[P]) for P in Ps]
        lo = [T1 / max(strong[P]) for P in Ps]
        hi = [T1 / min(strong[P]) for P in Ps]
        fig, ax = plt.subplots(figsize=(5, 4))
        ax.plot([1] + Ps, [1] + Ps, "k--", label="ideal (S = P)")
        ax.plot(Ps, S, "o-", label="medido (mediana)")
        ax.fill_between(Ps, lo, hi, alpha=0.2, label="min-max")
        ax.set_xscale("log", base=2)
        ax.set_yscale("log", base=2)
        ax.set_xticks(Ps)
        ax.set_xticklabels(Ps)
        ax.set_xlabel("processos P (mestre incluido)")
        ax.set_ylabel("speed-up S = T1/TP")
        ax.legend()
        ax.grid(alpha=0.3)
        fig.tight_layout()
        fig.savefig(f"{a.saida}/speedup.png", dpi=150)

        fig, ax = plt.subplots(figsize=(5, 4))
        ax.plot(Ps, [s / p for s, p in zip(S, Ps)], "o-", label="forte  S/P")
        if weak:
            Pw = sorted(weak)
            ax.plot(Pw, [T1 / median(weak[P]) for P in Pw], "s-", label="fraca  T1/TP")
        ax.plot(Ps, [(p - 1) / p for p in Ps], "k:", label="teto (P-1)/P (mestre nao calcula)")
        ax.set_xscale("log", base=2)
        ax.set_xticks(Ps)
        ax.set_xticklabels(Ps)
        ax.set_xlabel("processos P (mestre incluido)")
        ax.set_ylabel("eficiencia")
        ax.set_ylim(0, 1.15)
        ax.legend(fontsize=8)
        ax.grid(alpha=0.3)
        fig.tight_layout()
        fig.savefig(f"{a.saida}/eficiencia.png", dpi=150)

    with open(f"{a.saida}/tabelas.md", "w") as f:
        f.write("\n".join(md))
    print("\n".join(md))
    print(f"\n[escrito: {a.saida}/tabelas.md, speedup.png, eficiencia.png]", file=sys.stderr)


if __name__ == "__main__":
    main()
