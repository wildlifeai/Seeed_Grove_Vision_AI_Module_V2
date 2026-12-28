import pandas as pd, numpy as np, sys
S=sys.argv[1]
d=pd.read_pickle(S+"/d.pkl")
pd.set_option("display.width",300); pd.set_option("display.max_rows",500); pd.set_option("display.max_columns",50)
d=d[(d.dep!="874DDC2C")&d.t.notna()].copy()
d["ts"]=(d.t-pd.Timestamp("2026-12-18")).dt.total_seconds()+13*3600
d=d.sort_values(["card","ts","name"])
names={"1":"DJUU?","2":"JEI5","3":"CAAE","4":"C2LD","5":"HJGV","6":"DKOB","7":"SIFK"}
trig={}
for c,g in d.groupby("card"):
    ts=g.ts.values
    new=np.r_[True,np.diff(ts)>2.5]
    bid=np.cumsum(new)
    g=g.assign(b=bid)
    b=g.groupby("b").agg(t=("ts","min"),n=("ts","size"),cam=("cam","first"),dur=("ts",lambda x:x.max()-x.min()))
    night=b[b.cam=="HM0360"]
    trig[c]=night.t.values
    iv=np.diff(night.t.values)
    q=np.percentile(iv,[1,5,25,50,75,95,99])
    print(c,names[c],"bursts",len(b),"night",len(night),"burst sizes",b.n.value_counts().to_dict(),"dur",b.dur.value_counts().head(4).to_dict())
    print("   interval pct 1,5,25,50,75,95,99:",np.round(q,1),"max",iv.max(),"frac<=10s",round((iv<=10).mean(),2),"frac<=12",round((iv<=12).mean(),2))
    h=np.histogram(iv,bins=[0,6,7,8,9,10,11,12,14,16,20,30,60,120,600,1e5])[0]
    print("   hist",h)
np.save(S+"/trig.npy",trig,allow_pickle=True)
# cross-correlation: for each trigger in A, lag to nearest trigger in B
cs=sorted(trig)
print("fraction of A triggers with a B trigger starting within +-2 s / expected by chance")
for a in cs:
    row=[]
    for b in cs:
        if a==b: row.append("  --   "); continue
        A=trig[a];B=np.sort(trig[b])
        i=np.searchsorted(B,A)
        lo=B[np.clip(i-1,0,len(B)-1)];hi=B[np.clip(i,0,len(B)-1)]
        near=np.minimum(np.abs(A-lo),np.abs(A-hi))
        span=B.max()-B.min()
        chance=1-np.exp(-len(B)*5/span)
        row.append(f"{(near<=2).mean():.2f}/{chance:.2f}")
    print(a,names[a],row)
