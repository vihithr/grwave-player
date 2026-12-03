import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

COL = dict(INTRO="#4b5563", VERSE="#2563eb", LIFT="#0891b2", BUILD="#f59e0b", CLIMAX="#dc2626",
           BREAK="#7c3aed", OUTRO="#374151")
SCOL = ["#1f2937", "#16a34a", "#2563eb", "#dc2626"]
SNAME = ["DORMANT", "AWAKE", "MANIFEST", "POSSESSED"]


def state_band(ax, t0, t1, st, y):
    for a, b, s in zip(t0, t1, st):
        ax.add_patch(plt.Rectangle((a, y), b - a, 0.8, color=SCOL[s], lw=0))


def plot_track(name, m, old, path):
    e = m["edges"]
    t0, t1 = e[:-1], e[1:]
    tc = 0.5 * (t0 + t1)
    fig, axs = plt.subplots(4, 1, figsize=(14, 9), sharex=True,
                            gridspec_kw=dict(height_ratios=[2.2, 2.0, 1.2, 1.0]))
    ax = axs[0]
    for (a, b), l in zip(m["secs"], m["labels"]):
        ax.axvspan(e[a], e[b], color=COL[l], alpha=0.18, lw=0)
        ax.text(0.5 * (e[a] + e[b]), 2.55, l, ha="center", va="top", fontsize=7, color=COL[l], rotation=0)
        ax.axvline(e[a], color="#9ca3af", lw=0.6)
    ax.step(t0, m["I"], where="post", color="#9ca3af", lw=0.8, label="bar intensity I")
    ax.step(t0, m["Is"], where="post", color="#111827", lw=1.4, label="smoothed")
    for (a, b), s in zip(m["secs"], m["S"]):
        ax.plot([e[a], e[b]], [s, s], color="#ef4444", lw=1.0)
    ax.axhline(m["thr"], color="#dc2626", ls=":", lw=0.8, label="climax threshold")
    ax.set_ylim(-3.1, 2.7)
    ax.set_ylabel("intensity (floored z)")
    ax.legend(loc="lower left", fontsize=7)
    ttl = (f"{name}   {m['dur']:.0f} s   {m['bpm']:.1f} BPM  conf {m['conf']:.2f} "
           f"{'LOCKED' if m['locked'] else 'UNLOCKED'}   POSSESSED new {m['share_new']*100:.0f} % / "
           f"old {m['share_old']*100:.0f} %")
    ax.set_title(ttl, fontsize=10, loc="left")
    ax = axs[1]
    Z = m["Z"]
    for k, c in (("loud", "#111827"), ("low", "#b91c1c"), ("ons", "#f59e0b"), ("cent", "#0891b2"),
                 ("peaks", "#7c3aed"), ("tension", "#16a34a")):
        ax.step(t0, Z[k], where="post", color=c, lw=0.9, label=k)
    ax.set_ylim(-3.1, 3.1)
    ax.set_ylabel("features (z)")
    ax.legend(loc="lower left", fontsize=7, ncol=6)
    ax = axs[2]
    C = m["B"]["chroma"].T
    ax.imshow(C, aspect="auto", origin="lower", cmap="magma",
              extent=[0, m["dur"], -0.5, 11.5], interpolation="nearest")
    ax.set_yticks(range(12))
    ax.set_yticklabels("C C# D D# E F F# G G# A A# B".split(), fontsize=6)
    ax2 = ax.twinx()
    ax2.step(t0, m["B"]["pc_active"], where="post", color="#22d3ee", lw=0.9)
    ax2.set_ylim(0, 12.5)
    ax2.set_ylabel("active PCs", fontsize=7)
    ax.set_ylabel("chroma")
    ax = axs[3]
    ot, os_ = old
    ch = np.r_[0, np.nonzero(np.diff(os_))[0] + 1]
    oe = np.r_[ch[1:], len(os_)]
    state_band(ax, ot[ch], np.r_[ot[oe - 1]], os_[ch], 1.1)
    state_band(ax, t0, t1, m["states"], 0.1)
    ax.set_ylim(0, 2)
    ax.set_yticks([0.5, 1.5])
    ax.set_yticklabels(["new plan", "old (approx)"])
    for i, n in enumerate(SNAME):
        ax.plot([], [], color=SCOL[i], lw=6, label=n)
    ax.legend(loc="upper right", fontsize=7, ncol=4, bbox_to_anchor=(1, -0.25))
    ax.set_xlim(0, m["dur"])
    ax.set_xlabel("seconds")
    fig.tight_layout()
    fig.savefig(path, dpi=90)
    plt.close(fig)


def contact_sheet(paths, out, cols=3):
    import matplotlib.image as mpimg
    rows = (len(paths) + cols - 1) // cols
    fig, axs = plt.subplots(rows, cols, figsize=(cols * 7, rows * 4.6))
    axs = np.atleast_2d(axs)
    for i, ax in enumerate(axs.ravel()):
        ax.axis("off")
        if i < len(paths):
            ax.imshow(mpimg.imread(paths[i]))
    fig.tight_layout()
    fig.savefig(out, dpi=80)
    plt.close(fig)
