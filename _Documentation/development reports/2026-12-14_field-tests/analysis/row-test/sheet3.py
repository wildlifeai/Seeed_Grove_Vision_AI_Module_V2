import pandas as pd, sys
from PIL import Image, ImageDraw, ImageFile
ImageFile.LOAD_TRUNCATED_IMAGES=True
S=sys.argv[1]
d=pd.read_pickle(S+"/d.pkl"); d=d[d.t.notna()&d.cam.str.contains("HM0360")].copy()
d["nz"]=d.t+pd.Timedelta(hours=13)
d["path"]="CARD_COPIES/row-test/"+d.card+"/MEDIA/"+d.dep+"/IMAGES."+d.folder+"/"+d.name+".JPG"
times=["2026-12-18 21:15","2026-12-18 23:15","2026-12-19 00:15","2026-12-19 02:10","2026-12-19 04:10","2026-12-19 05:10"]
W,H=640,480
sh=Image.new("L",(W*len(times),H*4))
for r,(card,lit) in enumerate([("7",False),("7",True),("3",False),("3",True)]):
    for c,t in enumerate(times):
        x=d[(d.card==card)&((d.aemean>=15)==lit)&(d.nz>=pd.Timestamp(t))].sort_values("nz").iloc[0]
        im=Image.open(x.path).convert("L").resize((W,H))
        ImageDraw.Draw(im).text((5,5),f"c{card} {x.nz:%H:%M:%S} ae{x.aemean}",fill=255)
        sh.paste(im,(c*W,r*H))
sh.save(S+"/sheet_rain.jpg",quality=80)
