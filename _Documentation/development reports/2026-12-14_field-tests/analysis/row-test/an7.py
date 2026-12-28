import pandas as pd, numpy as np, sys
S=sys.argv[1]
pd.set_option("display.width",300); pd.set_option("display.max_rows",500); pd.set_option("display.max_columns",60)
d=pd.read_pickle(S+"/d2.pkl")
d["nz"]=d.t+pd.Timedelta(hours=13)
names={"1":"DJUU","2":"JEI5","3":"CAAE","4":"C2LD","5":"HJGV","6":"DKOB","7":"SIFK"}
d["camn"]=d.card.map(names)
f=d[d.pos==0]
f=f.assign(bin=f.nz.dt.floor("10min"))
tw=f[(f.nz<"2026-12-18 21:40")|(f.nz>"2026-12-19 04:40")]
print("triggers per 10 min (dusk and dawn), HM0360+RP3")
print(pd.crosstab(tw.bin.dt.strftime("%H:%M"),tw.camn).to_string())
amb=d[(d.cam=="HM0360")].assign(bin=d.nz.dt.floor("10min"))
amb=amb[(amb.nz<"2026-12-18 21:40")|(amb.nz>"2026-12-19 04:40")]
print("median ae mean / median again per 10 min (all cams)")
print(amb.groupby(amb.bin.dt.strftime("%H:%M")).agg(ae25=("aemean",lambda x:x.quantile(.25)),ae50=("aemean","median"),gain=("again","median"),n=("ae_mean" if False else "aemean","size")).to_string())
print("switch times")
for c,g in d.groupby("camn"):
    h=g[g.cam=="HM0360"]; r=g[g.cam=="RP3"]
    print(c,"last RP3 dusk",r[r.nz<"2026-12-19"].nz.max().time(),"first HM",h.nz.min().time(),"last HM",h.nz.max().time(),"first RP3 dawn",r[r.nz>"2026-12-19"].nz.min().time())
print("RP3 photos after dawn")
r=d[(d.cam=="RP3")&(d.nz>"2026-12-19")]
print(r[["camn","nz","integ","again","dgain","aemean","conv","size","rat"]].to_string())
print("RP3 dusk summary"); r=d[(d.cam=="RP3")&(d.nz<"2026-12-19")]
print(r.groupby("camn").agg(n=("name","size"),integ0=("integ","first"),integ1=("integ","last"),integmed=("integ","median"),ae=("aemean","median"),convY=("conv",lambda x:(x=="Y").mean()),kb=("size",lambda x:x.mean()/1e3),rat57=("rat",lambda x:(x>=57).sum())).round(1))
