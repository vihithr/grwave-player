"""Markdown result table from out/results.json and out/synth-results.json."""
import json
import os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
ABBR = dict(INTRO="I", VERSE="V", LIFT="L", BUILD="B", CLIMAX="C", BREAK="K", OUTRO="O")


def fmt_t(t):
    return "-" if t is None else f"{int(t // 60)}:{t % 60:04.1f}"


def run_len(secs):
    out = []
    for s in secs:
        tag = ABBR[s[2]]
        out.append(f"{tag}{s[4]}")
    return " ".join(out)


r = json.load(open(os.path.join(OUT, "results.json"), encoding="utf-8"))
print("| track | dur s | BPM / conf | sections (label+bars) | POSSESSED (start s, dur s) | share new / old | "
      "first BUILD | first CLIMAX | transitions new / old | proto s |")
print("|---|---|---|---|---|---|---|---|---|---|")
for k, v in r.items():
    poss = ", ".join(f"{a:.1f}+{d:.1f}" for a, d in v["possessed"]) or "none"
    print(f"| {k} | {v['dur']:.0f} | {v['bpm']:.1f} / {v['conf']:.2f}{'' if v['locked'] else ' (unlocked)'} | "
          f"{run_len(v['sections'])} | {poss} | {v['share_new']:.1f} % / {v['share_old']:.1f} % | "
          f"{fmt_t(v['first_build'])} | {fmt_t(v['first_climax'])} | {v['transitions_new']} / {v['transitions_old']} | "
          f"{v['t_proto_s']:.1f} |")
print()
s = json.load(open(os.path.join(OUT, "synth-results.json")))
print("| synthetic | BPM / conf | sections (start s) | POSSESSED | share |")
print("|---|---|---|---|---|")
for k, v in s.items():
    secs = " ".join(f"{ABBR[l]}@{t:.0f}" for t, l in v["sections"])
    poss = ", ".join(f"{a:.1f}+{d:.1f}" for a, d in v["possessed"]) or "none"
    print(f"| {k} | {v['bpm']:.1f} / {v['conf']:.2f} | {secs} | {poss} | {v['share']:.1f} % |")
