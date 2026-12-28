import pandas as pd, numpy as np, sys, warnings
warnings.filterwarnings("ignore")
pd.set_option("display.width",300); pd.set_option("display.max_rows",500); pd.set_option("display.max_columns",50)
d=pd.read_pickle("d.pkl")
names={"1":"1 HJGV apple tree","2":"2 CAAE under house","3":"3 DJUU small shed","4":"4 SIFK chimenea","5":"5 JEI5 (no note)","6":"6 C2LD behind car","7":"7 DKOB facing bucket"}
keep={"0729F646","8E1DB0E5","E9C3ADAC","D7FE1287","C09A8530","CEE827B5","3911DA86"}
print(d[~d.dep.isin(keep)][["card","dep","date","cam","aemean"]].to_string())
d=d[d.dep.isin(keep)&d.t.notna()].copy()
d["nz"]=d.t+pd.Timedelta(hours=13); d["c"]=d.card.map(names); d["k"]=d.cam.str[:2]
d=d.sort_values(["card","nz","name"])
d["new"]=d.groupby("card").nz.diff().dt.total_seconds().fillna(99)>3
d.to_pickle("d2.pkl")
tr=d[d.new]
g=d.groupby("c")
print(g.agg(n=("name","size"),trig=("new","sum"),t0=("nz","min"),t1=("nz","max"),rp3=("k",lambda x:(x=="RP").sum()),hm=("k",lambda x:(x=="HM").sum()),rat57=("rat",lambda x:(x>=57).sum()),kb=("size",lambda x:round(x.mean()/1e3,1))).to_string())
d["h"]=d.nz.dt.strftime("%d %H")
print(pd.crosstab(d.h,[d.card,d.k]).to_string())
# switch times
for c,x in d.groupby("c"):
    sw=x[x.k!=x.k.shift()]
    print(c, [(r.nz.strftime("%d %H:%M:%S"),r.k) for r in sw.itertuples()][:12])
# gaps between triggers
for c,x in tr.groupby("c"):
    gp=x.nz.diff().dt.total_seconds().dropna()
    if len(gp): print(c,"trig",len(x),"gap med",gp.median(),"pct<=7s",round((gp<=7).mean()*100),"burst sizes",d[d.card==x.card.iloc[0]].groupby(d.new.cumsum()).size().value_counts().head(3).to_dict())
print(d.groupby(["c","k"]).agg(ae=("aemean","median"),ae10=("aemean",lambda x:x.quantile(.1)),ae90=("aemean",lambda x:x.quantile(.9)),integ=("integ","median"),rat=("rat","median")).to_string())
