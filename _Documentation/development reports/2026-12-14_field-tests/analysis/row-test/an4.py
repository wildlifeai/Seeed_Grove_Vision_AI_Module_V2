import numpy as np, sys
S=sys.argv[1]
trig=np.load(S+"/trig.npy",allow_pickle=True).item()
for c in "1234567":
    iv=np.diff(trig[c]).astype(int)
    print(c,"iv 4..40:",np.bincount(iv,minlength=41)[4:41])
print("lag hist A->B, lag=-12..12 s (count of B triggers at tB-tA)")
for a,b in [("1","3"),("1","7"),("2","7"),("3","7"),("4","5"),("5","6"),("2","3"),("6","7")]:
    A=trig[a];B=trig[b]
    lags=[]
    j=0
    for t in A:
        i0=np.searchsorted(B,t-12);i1=np.searchsorted(B,t+12,side="right")
        lags.extend((B[i0:i1]-t).astype(int))
    print(a,b,np.bincount(np.array(lags)+12,minlength=25))
