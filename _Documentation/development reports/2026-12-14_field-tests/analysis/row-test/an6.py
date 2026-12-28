import pandas as pd, numpy as np, sys
from PIL import Image, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
S=sys.argv[1]
root="CARD_COPIES/row-test"
d=pd.read_pickle(S+"/d2.pkl")
n=d[(d.cam=="HM0360")&(d.ts>21.25*3600)&(d.ts<29*3600)&(d.aemean>=15)].copy()
n["path"]=root+"/"+n.card+"/MEDIA/"+n.dep+"/IMAGES."+n.folder+"/"+n.name+".JPG"
rows=[]
for c,g in n.groupby("card"):
    g=g.sample(min(len(g),700),random_state=1)
    for _,p in g.iterrows():
        a=np.asarray(Image.open(p.path).convert("L").resize((64,48)),dtype=float)
        a=np.clip(a-np.percentile(a,30),0,None); s=a.sum()+1e-9
        cx=(a.sum(0)*np.arange(64)).sum()/s; cy=(a.sum(1)*np.arange(48)).sum()/s
        rows.append((c,p.b,p.pos,p.aemean,round(cx),round(cy),a.max()))
r=pd.DataFrame(rows,columns="card b pos ae cx cy mx".split())
r.to_pickle(S+"/cent.pkl")
for c,g in r.groupby("card"):
    print(c,"cx hist (0..63 by 4):",np.histogram(g.cx,bins=range(0,68,4))[0])
    print("  cy hist (0..47 by 4):",np.histogram(g.cy,bins=range(0,52,4))[0])
