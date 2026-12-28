import pandas as pd, numpy as np, sys
from PIL import Image, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
S=sys.argv[1]; root="CARD_COPIES/row-test"
d=pd.read_pickle(S+"/d2.pkl"); d["nz"]=d.t+pd.Timedelta(hours=13)
names={"1":"DJUU","2":"JEI5","3":"CAAE","4":"C2LD","5":"HJGV","6":"DKOB","7":"SIFK"}
d["path"]=root+"/"+d.card+"/MEDIA/"+d.dep+"/IMAGES."+d.folder+"/"+d.name+".JPG"
def sharp(p):
    im=Image.open(p); w,h=im.size
    a=np.asarray(im.convert("L"),dtype=float)
    c=a[h//4:3*h//4,w//4:3*w//4]
    lap=c[1:-1,1:-1]*4-c[:-2,1:-1]-c[2:,1:-1]-c[1:-1,:-2]-c[1:-1,2:]
    return lap.var()/max(c.mean(),1)**2*1e4, (w,h), c.mean()
for label,q in (("HM0360 dawn 05:36-05:45 ae>=60",(d.cam=="HM0360")&(d.nz>"2026-12-19 05:36")&(d.aemean>=60)),("RP3 dusk 20:40-20:47",(d.cam=="RP3")&(d.nz<"2026-12-18 20:47")&(d.nz>"2026-12-18 20:40")),("RP3 morning 08:11+",(d.cam=="RP3")&(d.nz>"2026-12-19 08:11"))):
    print(label)
    for c,g in d[q].groupby("card"):
        g=g.sample(min(len(g),25),random_state=0)
        r=[sharp(p) for p in g.path]
        print("  ",names[c],"n",len(r),"size",r[0][1],"sharp med",round(np.median([x[0] for x in r]),1),"mean luma",round(np.median([x[2] for x in r])),"kb",round(g["size"].mean()/1e3,1))
