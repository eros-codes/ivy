"""DRC of the board: counts per kind; -v prints the errors that matter.

    python3 drc.py [-v]
"""
import collections
import os
import re
import sys

import pcbnew

import make_pcb as M

os.makedirs(M.WORK, exist_ok=True)
b = pcbnew.LoadBoard(M.BOARD_FILE)
rep = os.path.join(M.WORK, "drc.txt")
pcbnew.WriteDRCReport(b, rep, pcbnew.EDA_UNITS_MILLIMETRES, True)
t = open(rep).read()
kinds = collections.Counter(re.findall(r"^\[(\w+)\]", t, re.M))
print(dict(kinds))
if "-v" in sys.argv:
    for blk in re.findall(r"^\[(?:unconnected_items|clearance|shorting_items|hole_clearance|copper_edge_clearance|track_dangling|annular_width)\].*?(?=^\[|\Z)", t, re.M | re.S):
        print(blk.strip()[:400])
