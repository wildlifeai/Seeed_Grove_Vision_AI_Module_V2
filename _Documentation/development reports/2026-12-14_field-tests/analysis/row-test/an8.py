import pandas as pd, numpy as np, sys, os, glob
S=sys.argv[1]
pd.set_option("display.width",300)
d=pd.read_pickle(S+"/d2.pkl"); d["nz"]=d.t+pd.Timedelta(hours=13)
for c,fs in (("2",["025","026","028"]),("5",["030","031","033"])):
    for f in fs:
        g=d[(d.card==c)&(d.folder==f)]
        print(c,f,len(g),g.nz.min(),g.nz.max())
# gaps > 5 min at night per card
for c,g in d[d.cam=="HM0360"].groupby("card"):
    g=g.sort_values("nz"); dt=g.nz.diff().dt.total_seconds()
    big=g[dt>240]
    print(c,"gaps>4min:",[(str(a.time()),int(b)) for a,b in zip(big.nz,dt[dt>240])])
for c in "25":
    fs=sorted(glob.glob(f"CARD_COPIES/row-test/{c}/RECOVERED/*"))
    print(c,len(fs),sum(os.path.getsize(f) for f in fs),[os.path.basename(f) for f in fs[:3]])
# sequence: photos per card vs CONFIG op0/op1
