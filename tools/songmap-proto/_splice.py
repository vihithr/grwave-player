t = open("songmap.py", encoding="utf-8").read()
a = t.index("def local_tempo")
b = t.index("def track_beats")
t = t[:a] + open("_new_rate.txt", encoding="utf-8").read() + t[b:]
t = t.replace('''    lt_win_s=8.0, lt_hop_s=2.0, lt_beta=60.0, lt_span_s=8.0, lt_dead=0.04, lt_scale=0.08,
    lt_conf_lo=0.2, lt_conf_span=0.2, w_acc=0.30, acc_r=0.15,''',
'''    rt_win_s=10.0, rt_hop_s=2.0, rt_sep_s=12.0, rt_bpo=24, rt_f0=0.8, rt_f1=12.0, rt_maxshift=10,
    rt_span_s=12.0, rt_dead=0.06, rt_scale=0.06, w_acc=0.30, acc_r=0.15,''')
t = t.replace('''    lt_t, lt_y, lt_c = local_tempo(o, ff["fps"], p)
    B["acc"] = accel_per_bar(edges, lt_t, lt_y, lt_c, p)''', '''    rt = rate_trend(o, ff["fps"], p)
    B["acc"] = accel_per_bar(edges, *rt, p)''')
t = t.replace("lt=(lt_t, lt_y, lt_c))", "rt=rt)")
open("songmap.py", "w", encoding="utf-8").write(t)
