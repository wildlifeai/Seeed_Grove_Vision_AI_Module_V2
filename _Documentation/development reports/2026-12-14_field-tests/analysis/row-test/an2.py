import pandas as pd, numpy as np, sys
S=sys.argv[1]
d=pd.read_pickle(S+"/d.pkl")
pd.set_option("display.width",300); pd.set_option("display.max_rows",500); pd.set_option("display.max_columns",50)
d=d[d.dep!="874DDC2C"].copy()
d["nz"]=d.t+pd.Timedelta(hours=13)
g=d.groupby(["card","cam"])
print(g.agg(n=("name","size"),t0=("nz","min"),t1=("nz","max"),rat57=("rat",lambda x:(x>=57).sum()),ae=("aemean","median"),fl=("flash","mean"),kb=("size",lambda x:round(x.mean()/1e3,1))).to_string())
d["h"]=d.nz.dt.strftime("%d %H")
print(pd.crosstab(d.h,[d.card,d.cam]).to_string())
print(d[d.t.isna()][["card","folder","name","cam","mtime","aemean","flash"]].to_string())
