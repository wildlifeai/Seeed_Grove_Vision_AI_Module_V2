import pandas as pd, numpy as np, sys
S=sys.argv[1]
d=pd.read_pickle(S+"/d.pkl")
pd.set_option("display.width",300); pd.set_option("display.max_rows",500)
d=d[(d.dep!="874DDC2C")&d.t.notna()].copy()
d["nz"]=d.t+pd.Timedelta(hours=13)
n=d[d.cam.str.contains("HM0360")].sort_values(["card","nz"])
# triggers: gap>3s starts new burst
n["new"]=n.groupby("card").nz.diff().dt.total_seconds().fillna(99)>3
tr=n[n.new].copy()
tr["h"]=tr.nz.dt.floor("30min").dt.strftime("%d %H:%M")
n["h"]=n.nz.dt.floor("30min").dt.strftime("%d %H:%M")
a=pd.crosstab(tr.h,tr.card); a["all"]=a.sum(1)
n["lit"]=n.aemean>=15
a["lit%"]=(n.groupby("h").lit.mean()*100).round(0)
a["ae_med"]=n.groupby("h").aemean.median()
a["kb"]=(n.groupby("h")["size"].mean()/1e3).round(1)
print(a.to_string())
