import pandas as pd, numpy as np, sys
S=sys.argv[1]
pd.set_option("display.width",300); pd.set_option("display.max_rows",500)
d=pd.read_pickle(S+"/d.pkl"); d=d[(d.dep!="874DDC2C")&d.t.notna()].copy()
d["ts"]=(d.t-pd.Timestamp("2026-12-18")).dt.total_seconds()+13*3600
d=d.sort_values(["card","ts","name"])
d["b"]=d.groupby("card").ts.transform(lambda x:(x.diff().fillna(99)>2.5).cumsum())
d["pos"]=d.groupby(["card","b"]).cumcount()
n=d[(d.cam=="HM0360")&(d.ts>21.25*3600)&(d.ts<29*3600)]   # full dark 21:15-05:00
print("night frames: ae mean distribution per card")
print(n.groupby("card").aemean.describe(percentiles=[.5,.75,.9]).round(1))
n=n.assign(bright=n.aemean>=15)
print("fraction bright (ae>=15) by burst position"); print(n.pivot_table(index="card",columns="pos",values="bright",aggfunc="mean").round(3))
pat=n[n.pos<3].groupby(["card","b"]).bright.apply(lambda x:"".join("B" if v else "d" for v in x))
print(pd.crosstab(pat.index.get_level_values(0),pat.values,normalize="index").round(3))
print("gain/integ/flash", n.groupby("card").agg(g=("again","median"),integ=("integ","median"),dg=("dgain","median"),fl=("flash","mean"),mnfl=("mnflash","median"),rat57=("rat",lambda x:(x>=57).mean()),ratB=("rat",lambda x:0)))
print("rat>=57 share among bright vs dark frames"); print(n.assign(r=n.rat>=57).pivot_table(index="card",columns="bright",values="r",aggfunc="mean").round(3))
# after burst: interval to next trigger depending on pattern
first=n[n.pos==0].set_index(["card","b"]).ts
nxt=first.groupby(level=0).diff().shift(-1)
df=pd.DataFrame({"pat":pat,"gap":nxt}).dropna()
print("median gap to next trigger and share<=7s by pattern");print(df.groupby([df.index.get_level_values(0),"pat"]).gap.agg(["size","median",lambda x:(x<=7).mean()]).round(2).to_string())
d.to_pickle(S+"/d2.pkl")
