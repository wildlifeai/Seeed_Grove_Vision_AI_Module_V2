import pandas as pd
from PIL import Image, ImageDraw, ImageFont, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
d=pd.read_pickle("d2.pkl")
d["path"]="CARD_COPIES/spread-test/"+d.card+"/MEDIA/"+d.dep+"/IMAGES."+d.folder+"/"+d.name+".JPG"
nm={"1":"HJGV","2":"CAAE","3":"DJUU","4":"SIFK","5":"JEI5","6":"C2LD","7":"DKOB"}
try: F=ImageFont.truetype("arial.ttf",18)
except: F=None
w,h=400,300
def strip(picks,out):
    im=Image.new("RGB",(len(picks)*w,h+26),"white"); dr=ImageDraw.Draw(im)
    for i,(card,when,k) in enumerate(picks):
        x=d[(d.card==card)&(d.nz>=pd.Timestamp("2026-12-"+when))]
        if k: x=x[x.k==k]
        p=x.iloc[0]
        im.paste(Image.open(p.path).convert("RGB").resize((w,h)),(i*w,26))
        dr.text((i*w+4,3),f"{nm[card]}  {p.nz:%d %b %H:%M:%S}",fill="black",font=F)
        print(out,nm[card],p.nz,p.k,p.aemean,p.rat)
    im.save(out,quality=85)
strip([("7","19 20:39:43",None),("7","19 20:39:44",None),("7","19 20:39:54",None),("7","19 20:39:55",None)],"p1_cat.jpg")
strip([("7","20 02:06:50",None),("7","20 02:06:55",None),("7","20 02:07:10",None),("7","20 02:07:12",None)],"p2_night_visitor.jpg")
strip([("4","20 01:14:01",None),("4","20 01:14:51",None),("4","20 01:15:08",None),("6","20 01:33:15",None)],"p3_insect.jpg")
strip([("1","19 16:04:43","RP"),("1","19 17:26:01","RP"),("4","19 18:52:07","RP"),("7","19 17:58:27","RP")],"p4_shadows.jpg")
strip([("3","19 18:47:03","RP"),("3","19 19:07:52","HM"),("5","19 18:01:16","RP"),("5","19 18:35:20","HM")],"p5_flips.jpg")
