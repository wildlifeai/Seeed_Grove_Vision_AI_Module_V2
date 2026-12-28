import pandas as pd, numpy as np, sys
from PIL import Image, ImageDraw, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
S=sys.argv[1]; card=sys.argv[2]; out=sys.argv[3]; mode=sys.argv[4]
root="CARD_COPIES/row-test"
d=pd.read_pickle(S+"/d2.pkl")
n=d[(d.card==card)&(d.cam=="HM0360")&(d.ts>21.25*3600)&(d.ts<29*3600)].copy()
n["path"]=root+"/"+n.card+"/MEDIA/"+n.dep+"/IMAGES."+n.folder+"/"+n.name+".JPG"
bs=n.groupby("b").aemean.max()
bs=bs[bs<15] if mode=="dark" else bs[bs>=15]
pick=bs.sample(8,random_state=3).index.sort_values()
w,h=320,240
im=Image.new("RGB",(3*w*2,4*(h+14)),"white"); dr=ImageDraw.Draw(im)
for i,b in enumerate(pick):
    g=n[n.b==b].head(3)
    for j,(_,p) in enumerate(g.iterrows()):
        a=np.asarray(Image.open(p.path).convert("L").resize((w,h)),dtype=float)
        if mode=="dark": a=np.clip(a*6,0,255)
        x=(i%2)*3*w+j*w; y=(i//2)*(h+14)
        im.paste(Image.fromarray(a.astype("uint8")),(x,y+14))
        dr.text((x+2,y+1),f"{p.t+pd.Timedelta(hours=13):%H:%M:%S} ae{p.aemean:.0f} rat{p.rat:.0f}",fill="black")
im.save(out,quality=75)
