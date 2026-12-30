"""Checks the split geometry without Sublime: python3 test/split_test.py"""
import os, random, sys, types
sys.modules["sublime"] = types.ModuleType("sublime")
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from plugin.lib.panes import close, split
def boxes(l):
    return [(l["cols"][a], l["rows"][b], l["cols"][c], l["rows"][d]) for a, b, c, d in l["cells"]]
for seed in range(500):
    random.seed(seed)
    l = {"cols": [0.0, 1.0], "rows": [0.0, 1.0], "cells": [[0, 0, 1, 1]]}
    for _ in range(6):
        g, side = random.randrange(len(l["cells"])), random.choice(["left", "right", "top", "bottom"])
        old, l = boxes(l), split(l, g, side)
        new = boxes(l)
        assert all(new[i] == old[i] for i in range(len(old)) if i != g)
        area = lambda b: (b[2] - b[0]) * (b[3] - b[1])
        assert abs(sum(map(area, new)) - 1) < 1e-9 and all(area(b) > 0 for b in new)
        a, b = new[g], new[-1]
        assert {"left": b[2] == a[0], "right": b[0] == a[2], "top": b[3] == a[1], "bottom": b[1] == a[3]}[side]
    while len(l["cells"]) > 1:
        g = random.randrange(len(l["cells"]))
        l2 = close(l, g)
        if l2 is None:
            break
        new = boxes(l2)
        assert len(new) == len(l["cells"]) - 1 and abs(sum(map(area, new)) - 1) < 1e-9
        old = [b for i, b in enumerate(boxes(l)) if i != g]
        assert all(n[0] <= o[0] and n[1] <= o[1] and n[2] >= o[2] and n[3] >= o[3] for n, o in zip(new, old))
        l = l2
print("split and close geometry ok")

from plugin.lib.keep_case import keep_case  # the cases of test/search_test.c
for match, to, want in (("NEEDLE", "pin", "PIN"), ("needle", "Pin", "pin"), ("Needle", "pin", "Pin"), ("needleBox", "PinBox", "pinBox"),
                        ("12", "pin", "pin"), ("Foo-BAR", "one-two", "One-TWO"), ("FOO_bar", "one_two", "ONE_two"),
                        ("FOO_BAR", "onetwo", "ONETWO"), ("", "Pin", "Pin")):
    assert keep_case(match, to) == want, (match, to, keep_case(match, to))
print("preserve case ok")
