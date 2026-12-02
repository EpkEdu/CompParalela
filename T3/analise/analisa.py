"""T3: lê as saídas do Slurm (../saidas/*.out), calcula mediana, mínimo e
máximo das 10 repetições, os speed-ups S = T1/TP e Sd = T1d/TP e a eficiência,
e gera resultados.json (usado nas tabelas do relatório) e figura.svg.

Uso: python3 analisa.py
"""
import glob
import json
import os
import re
import statistics
from collections import defaultdict

AQUI = os.path.dirname(os.path.abspath(__file__))
PAR = re.compile(r"(\w+)=(\S+)")


def resumo(xs):
    return {"med": statistics.median(xs), "min": min(xs), "max": max(xs), "reps": len(xs)}


seq_t1, seq_delta, seq_bal = [], defaultdict(list), defaultdict(list)
orig = defaultdict(list)            # (yield, P) -> tempos
orig_delta = {}
niveis = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))  # (y,P) -> nivel -> campo
bal = defaultdict(list)
ranks = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))   # P -> rank -> campo
verif = defaultdict(int)
n = None

for arq in sorted(glob.glob(os.path.join(AQUI, "..", "saidas", "*.out"))):
    y = "padrao"                    # yield não definido (séries 1-31 e balanceada)
    atual = None
    for linha in open(arq, encoding="utf-8", errors="replace"):
        m = re.search(r"OMPI_MCA_mpi_yield_when_idle=(\d)", linha)
        if linha.startswith("==") and m:
            y = m.group(1)
            continue
        kv = dict(PAR.findall(linha))
        if "verificacao" in kv:
            verif[kv["verificacao"]] += 1
            n = int(kv["n"])
            t = float(kv["tempo"])
            if kv.get("versao") == "original":
                atual = ("orig", (y, int(kv["P"])))
                orig[atual[1]].append(t)
                orig_delta[atual[1]] = int(kv["delta"])
            elif kv.get("versao") == "balanceada":
                atual = ("bal", int(kv["P"]))
                bal[atual[1]].append(t)
            elif kv.get("arvore") == "balanceada":
                seq_bal[int(kv["P"])].append(t)
            elif int(kv["delta"]) == n:
                seq_t1.append(t)
            else:
                seq_delta[int(kv["delta"])].append(t)
        elif "nivel" in kv and atual and atual[0] == "orig":
            d = niveis[atual[1]][int(kv["nivel"])]
            d["processos"] = int(kv["processos"])
            d["tam"] = int(kv["tam"])
            for c in ("ocupado_min", "ocupado_med", "ocupado_max"):
                d[c].append(float(kv[c]))
        elif "rank" in kv and atual and atual[0] == "bal":
            r = ranks[atual[1]][int(kv["rank"])]
            r["conquistou"] = int(kv["conquistou"])
            r["ocupado"].append(float(kv["ocupado"]))

T1 = resumo(seq_t1)


def linha(P, tempos, t1d, threads):
    tp = resumo(tempos)
    s = T1["med"] / tp["med"]
    sd = t1d["med"] / tp["med"]
    return {"P": P, "TP": tp, "T1d": t1d, "S": s, "Sd": sd, "E": sd / min(P, threads)}


res = {"n": n, "T1": T1, "verificacao": dict(verif),
       "ganho_algoritmo": {}, "original": [], "balanceada": [],
       "escalonador": {"0": [], "1": []}}

for d, ts in sorted(seq_delta.items(), reverse=True):
    res["ganho_algoritmo"][d] = T1["med"] / resumo(ts)["med"]

for (y, P), ts in sorted(orig.items(), key=lambda k: (k[0][0], k[0][1])):
    d = orig_delta[(y, P)]
    t1d = T1 if d == n else resumo(seq_delta[d])
    li = linha(P, ts, t1d, 32)
    li["delta"] = d
    li["niveis"] = [{"nivel": k, "processos": v["processos"], "tam": v["tam"],
                     "ocupado_med": statistics.median(v["ocupado_med"]),
                     "ocupado_max": statistics.median(v["ocupado_max"])}
                    for k, v in sorted(niveis[(y, P)].items())]
    (res["original"] if y == "padrao" else res["escalonador"][y]).append(li)

for P, ts in sorted(bal.items()):
    li = linha(P, ts, resumo(seq_bal[P]), 32)
    li["ranks"] = [{"rank": k, "conquistou": v["conquistou"],
                    "ocupado": statistics.median(v["ocupado"])}
                   for k, v in sorted(ranks[P].items())]
    # agrupa os ranks pelo nível em que entram na árvore e pelo tamanho da folha
    grupos = defaultdict(list)
    for r in li["ranks"]:
        grupos[(r["rank"].bit_length(), r["conquistou"])].append(r)
    li["grupos"] = [{"nivel": nv, "ranks": f"{g[0]['rank']}–{g[-1]['rank']}" if len(g) > 1
                     else str(g[0]["rank"]), "conquistou": c,
                     "ocupado_min": min(r["ocupado"] for r in g),
                     "ocupado_max": max(r["ocupado"] for r in g)}
                    for (nv, c), g in sorted(grupos.items(), key=lambda k: k[1][0]["rank"])]
    res["balanceada"].append(li)

with open(os.path.join(AQUI, "resultados.json"), "w") as f:
    json.dump(res, f, indent=1)

# ---- tabelas em texto ----
print(f"n = {n}   verificação: {dict(verif)}")
print(f"T1 = {T1['med']:.3f} s (mín {T1['min']:.3f}, máx {T1['max']:.3f})")
for nome, lista in (("original", res["original"]), ("balanceada", res["balanceada"]),
                    ("yield=0", res["escalonador"]["0"]), ("yield=1", res["escalonador"]["1"])):
    print(f"\n{nome}:   P   TP_med   TP_min   TP_max   T1d_med      S     Sd      E")
    for li in lista:
        tp = li["TP"]
        print(f"{li['P']:>14} {tp['med']:8.3f} {tp['min']:8.3f} {tp['max']:8.3f} "
              f"{li['T1d']['med']:9.3f} {li['S']:6.1f} {li['Sd']:6.2f} {li['E']:6.2f}")

# ---- figura ----
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

plt.rcParams.update({"font.size": 8, "axes.spines.top": False, "axes.spines.right": False,
                     "axes.edgecolor": "#8a8a85", "axes.labelcolor": "#33332f",
                     "xtick.color": "#55554f", "ytick.color": "#55554f"})
series = [("original", res["original"], "#2a78d6", "o"),
          ("balanceada", [li for li in res["balanceada"] if li["P"] != 31], "#eb6834", "s"),
          ("original, yield=0", res["escalonador"]["0"], "#1baf7a", "^"),
          ("original, yield=1", res["escalonador"]["1"], "#eda100", "D")]
fig, (a, b) = plt.subplots(1, 2, figsize=(7.0, 2.5))
for nome, lista, cor, mk in series:
    lista = sorted(lista, key=lambda li: li["P"])
    Ps = [li["P"] for li in lista]
    med = [li["TP"]["med"] for li in lista]
    err = [[m - li["TP"]["min"] for m, li in zip(med, lista)],
           [li["TP"]["max"] - m for m, li in zip(med, lista)]]
    a.errorbar(Ps, med, yerr=err, color=cor, marker=mk, ms=4, lw=1.5, capsize=2, label=nome)
    b.plot(Ps, [li["Sd"] for li in lista], color=cor, marker=mk, ms=4, lw=1.5, label=nome)
b31 = next(li for li in res["balanceada"] if li["P"] == 31)   # P não potência de 2
a.plot([31], [b31["TP"]["med"]], "s", color="#eb6834", mfc="white", ms=5)
b.plot([31], [b31["Sd"]], "s", color="#eb6834", mfc="white", ms=5)
a.annotate("bal. 31", (31, b31["TP"]["med"]), xytext=(-30, 6), textcoords="offset points", fontsize=7, color="#33332f")
b.annotate("bal. 31", (31, b31["Sd"]), xytext=(-34, -3), textcoords="offset points", fontsize=7, color="#33332f")
for ax in (a, b):
    ax.set_xscale("log", base=2)
    ax.set_xticks([1, 4, 16, 64, 256, 1024])
    ax.set_xticklabels(["1", "4", "16", "64", "256", "1024"])
    ax.set_xlabel("processos (P)")
    ax.grid(True, color="#e4e3df", lw=0.6)
a.set_yscale("log")
a.set_ylabel("tempo $T_P$ (s), mediana e mín–máx")
b.set_ylabel(r"$S^\delta = T_1^\delta / T_P$")
b.axhline(16, color="#8a8a85", lw=0.8, ls="--")
b.text(1.1, 16.6, "16 núcleos físicos", color="#55554f", fontsize=7)
b.legend(frameon=False, fontsize=7, loc="upper left", bbox_to_anchor=(0.0, 0.93))
fig.tight_layout()
fig.savefig(os.path.join(AQUI, "figura.svg"))
