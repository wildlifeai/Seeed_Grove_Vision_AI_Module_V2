import pandas as pd, numpy as np, sys
from PIL import Image, ImageDraw, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
d=pd.read_pickle("d2.pkl")
d["path"]="CARD_COPIES/spread-test/"+d.card+"/MEDIA/"+d.dep+"/IMAGES."+d.folder+"/"+d.name+".JPG"
w,h=384,288
def sheet(rows,out,cols=8):
    n=len(rows); R=(n+cols-1)//cols
    im=Image.new("RGB",(cols*w,R*(h+14)),"white"); dr=ImageDraw.Draw(im)
    for i,p in enumerate(rows.itertuples()):
        x,y=(i%cols)*w,(i//cols)*(h+14)
        try: im.paste(Image.open(p.path).convert("RGB").resize((w,h)),(x,y+14))
        except Exception as e: pass
        dr.text((x+2,y+1),f"{p.c[:6]} {p.nz:%d %H:%M:%S} {p.k} ae{p.aemean:.0f} rat{p.rat:.0f}",fill="black")
    im.save(out,quality=78)
tr=d[d.new]
mode=sys.argv[1]
if mode=="day":
    for c,x in tr.groupby("card"):
        x=x[(x.nz.dt.hour>=7)&(x.nz.dt.hour<21)]
        idx=np.linspace(0,len(x)-1,min(24,len(x))).astype(int)
        sheet(x.iloc[idx],f"day_{c}.jpg")
elif mode=="night":
    x=d[(d.nz>="2026-12-19 20:30")&(d.nz<"2026-12-20 06:30")&d.new]
    print(x.groupby("c").size())
    sheet(x,"night_all.jpg",cols=10)
elif mode=="burst":
    card,when=sys.argv[2],sys.argv[3]
    x=d[(d.card==card)&(d.nz>=pd.Timestamp(when))].head(int(sys.argv[4]))
    sheet(x,f"burst_{card}_{when[-8:].replace(':','')}.jpg",cols=6)
