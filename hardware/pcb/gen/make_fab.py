"""Factory files + paper print + BOM + pictures, into ../fab

    python3 make_fab.py
"""
import csv
import os
import shutil
import subprocess
import tempfile
import zipfile

import design as D
import make_pcb as M
import render

ROOT = M.ROOT
FAB = os.path.join(ROOT, "fab")
B = M.BOARD_FILE


def run(*cmd):
    subprocess.run(list(cmd), check=True, capture_output=True)


def gerbers():
    with tempfile.TemporaryDirectory() as tmp:
        run("kicad-cli", "pcb", "export", "gerbers", "--no-x2", "--subtract-soldermask",
            "-l", "F.Cu,B.Cu,F.Mask,B.Mask,F.SilkS,B.SilkS,Edge.Cuts", "-o", tmp + "/", B)
        run("kicad-cli", "pcb", "export", "drill", "--format", "excellon", "--excellon-units", "mm",
            "--excellon-separate-th", "-o", tmp + "/", B)
        z = os.path.join(FAB, D.PROJECT + "-gerbers.zip")
        with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED) as zf:
            for f in sorted(os.listdir(tmp)):
                zf.write(os.path.join(tmp, f), f)
        return sorted(os.listdir(tmp))


def paper():
    """1:1 print: page 1 the back as you see it from behind, page 2 the front"""
    with tempfile.TemporaryDirectory() as tmp:
        back, front = os.path.join(tmp, "b.pdf"), os.path.join(tmp, "f.pdf")
        run("kicad-cli", "pcb", "export", "pdf", "--black-and-white", "--ibt", "--mirror",
            "-l", "B.Mask,B.SilkS,Edge.Cuts", "-o", back, B)
        run("kicad-cli", "pcb", "export", "pdf", "--black-and-white", "--ibt",
            "-l", "F.Mask,F.SilkS,Edge.Cuts", "-o", front, B)
        run("pdfunite", back, front, os.path.join(FAB, "print-1to1-back-then-front.pdf"))


def bom():
    rows = {}
    order = []
    for p in D.PARTS:
        if p.kind in ("wire", "module") and p.ref != "M1":
            continue
        key = (p.value, p.kind)
        if key not in rows:
            rows[key] = []
            order.append(key)
        rows[key].append(p)
    path = os.path.join(FAB, "bom.csv")
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["qty", "refs", "part", "side", "note"])
        for key in order:
            ps = rows[key]
            w.writerow([len(ps), " ".join(p.ref for p in ps), key[0], "/".join(sorted({p.side for p in ps})),
                        ps[0].desc])
        w.writerow([1, "-", "ESP32-S3-CAM (HW-679) with its own male headers", "F", "plugs into X1/X2"])
        w.writerow([1, "-", "the PCB", "", "2 layers, 1.6 mm FR4, 1 oz, any colour"])
    return path


def main():
    if os.path.isdir(FAB):
        shutil.rmtree(FAB)
    os.makedirs(FAB)
    files = gerbers()
    paper()
    bom()
    render.main(FAB)
    print("fab:", sorted(os.listdir(FAB)))
    print("in the gerber zip:", files)


if __name__ == "__main__":
    main()
