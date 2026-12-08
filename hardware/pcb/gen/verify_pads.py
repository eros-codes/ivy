import pcbnew, sys
import design as D
b=pcbnew.LoadBoard(sys.argv[1] if len(sys.argv)>1 else __import__('make_pcb').BOARD_FILE)
want={(p.ref,pd['num'],round(pd['x'],2),round(pd['y'],2),pd['net'] or '') for p in D.PARTS for pd in p.pads}
got=set()
for fp in b.GetFootprints():
    for pd in fp.Pads():
        c=pd.GetPosition()
        got.add((fp.GetReference(),pd.GetNumber(),round(pcbnew.ToMM(c.x)-100,2),round(pcbnew.ToMM(c.y)-100,2),pd.GetNetname()))
print("pads", len(want), len(got), "match" if want==got else ("MISMATCH", sorted(want-got)[:4], sorted(got-want)[:4]))
