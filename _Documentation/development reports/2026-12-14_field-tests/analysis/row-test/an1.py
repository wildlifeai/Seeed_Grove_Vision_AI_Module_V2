import pandas as pd, numpy as np, sys
S=sys.argv[1]
d=pd.read_csv(S+"/index.csv",dtype=str,keep_default_na=False)
d["nt"]=d.name.apply(lambda x:int(x,16)/16.0)
d["t"]=pd.to_datetime(d.date,format="%Y:%m:%d %H:%M:%S",errors="coerce")
d["cam"]=d.model.str.replace("WW500 ","")
for c in ["size","integ","again","dgain","aemean","rat","mnflash","flash"]:
    d[c]=pd.to_numeric(d[c],errors="coerce")
d.to_pickle(S+"/d.pkl")
pd.set_option("display.width",250); pd.set_option("display.max_rows",500)
print(d.groupby(["card","dep"]).agg(n=("name","size"),nodate=("t",lambda x:x.isna().sum()),t0=("t","min"),t1=("t","max"),mb=("size",lambda x:round(x.sum()/1e6,1)),kb=("size",lambda x:round(x.mean()/1e3,1))))
print(d.groupby(["card","dep","cam","software"]).agg(n=("name","size"),t0=("t","min"),t1=("t","max"),rat50=("rat",lambda x:(x>=57).sum()),ae=("aemean","median"),fl=("flash","mean"),kb=("size",lambda x:round(x.mean()/1e3,1))))
print("errors",(d.err!="").sum(), d.custom.value_counts().head(8).to_dict())
# name clock vs exif date offset
x=d.dropna(subset=["t"]); off=(x.t.astype("int64")/1e9-x.nt)
print(x.assign(off=off).groupby("card").off.agg(["min","max","median"]))
