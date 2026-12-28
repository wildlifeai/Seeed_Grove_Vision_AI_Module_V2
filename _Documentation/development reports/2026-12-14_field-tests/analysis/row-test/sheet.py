import pandas as pd, numpy as np, sys
from PIL import Image, ImageDraw
S=sys.argv[1]
root="CARD_COPIES/row-test"
d=pd.read_pickle(S+"/d.pkl"); d=d[(d.dep!="874DDC2C")&d.t.notna()].copy()
d["nz"]=d.t+pd.Timedelta(hours=13)
d["path"]=root+"/"+d.card+"/MEDIA/"+d.dep+"/IMAGES."+d.folder+"/"+d.name+".JPG"
names={"1":"1 DJUU?","2":"2 JEI5","3":"3 CAAE","4":"4 C2LD","5":"5 HJGV","6":"6 DKOB","7":"7 SIFK"}
def pick(card,cam,when,n=3):
    g=d[(d.card==card)&(d.cam==cam)].sort_values(["nz","name"])
    i=(g.nz-pd.Timestamp(when)).abs().values.argmin()
    return g.iloc[i:i+n]
def sheet(spec,out,w=320,h=240):
    cols=sum(n for _,_,n in spec)
    im=Image.new("RGB",(cols*w,7*(h+14)),"white"); dr=ImageDraw.Draw(im)
    for r,c in enumerate("1234567"):
        x=0
        for cam,when,n in spec:
            for _,p in pick(c,cam,when,n).iterrows():
                try:
                    t=Image.open(p.path).convert("RGB").resize((w,h))
                    im.paste(t,(x,r*(h+14)+14))
                except Exception as e: pass
                dr.text((x+2,r*(h+14)+1),f"{names[c]} {p.cam} {p.nz:%H:%M:%S} ae{p.aemean:.0f} g{p.again:.0f} fl{p.flash:.0f} rat{p.rat:.0f}",fill="black")
                x+=w
    im.save(out,quality=80); print(out,im.size)
sheet([("RP3","2026-12-18 20:44:00",1),("HM0360","2026-12-18 20:50:00",1),("HM0360","2026-12-19 00:30:00",3)],S+"/sheet_night.jpg")
sheet([("HM0360","2026-12-19 05:40:00",2),("RP3","2026-12-19 08:10:00",2),("HM0360","2026-12-19 03:00:00",1)],S+"/sheet_dawn.jpg")
