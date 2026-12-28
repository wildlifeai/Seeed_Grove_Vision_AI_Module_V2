import sys, types, glob, os, csv, re
stub = types.ModuleType("structlog")
stub.get_logger = lambda *a, **k: types.SimpleNamespace(**{n: (lambda *a, **k: None) for n in ("info","warning","error","debug","exception")})
sys.modules.setdefault("structlog", stub)
sys.path.insert(0, "../ww-website/backend")
from app.domain import exif as w
root = "CARD_COPIES/spread-test"
out = csv.writer(open(sys.argv[1], "w", newline=""))
out.writerow("card dep folder name size mtime date model software integ again dgain aemean conv wbr wbb mnflash flash rat custom err".split())
for card in "1234567":
    for f in sorted(glob.glob(f"{root}/{card}/MEDIA/*/IMAGES.*/*.JPG")):
        p = f.replace("\\", "/").split("/")
        st = os.stat(f)
        try:
            m = w.parse_exif_from_bytes(open(f, "rb").read())
            err = ""
        except Exception as e:
            m = {}; err = repr(e)[:60]
        mn = [x.strip() for x in str(m.get("MakerNote", "")).replace("\x00", "").split(",")]
        mn += [""] * (8 - len(mn))
        uc = m.get("user_comment_fields") or {}
        rat = str(uc.get("rat", "")).rstrip("%")
        cd = m.get("Custom_Data", "")
        out.writerow([card, p[-3], p[-2][-3:], p[-1][:-4], st.st_size, int(st.st_mtime), m.get("Datetime_Original", ""), m.get("Model", ""), m.get("Software", ""), *mn[:8], m.get("Flash", ""), rat, cd if isinstance(cd, str) and cd.isprintable() else repr(cd), err])
