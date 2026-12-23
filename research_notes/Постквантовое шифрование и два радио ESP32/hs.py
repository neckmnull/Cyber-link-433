import math, sys
sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from toa import toa
U,O=230,20
def send(b,sf):
    n=math.ceil(b/U); last=b-(n-1)*U
    return n,(n-1)*toa(U+O,sf)+toa(last+O,sf)
# message bytes per direction (before fragmentation); tag16, X25519 32, small ids ~8
P={
"A PSK+X25519 hybrid (Noise NNpsk0/WireGuard-PSK style)":[32+16+8, 32+16+8],
"B pinned ML-KEM-512 static, KK-KEM (implicit auth, no PQ-FS) +X25519":[32+768+16+8, 32+768+16+8],
"C pinned ML-KEM-768 static, KK-KEM +X25519":[32+1088+16+8, 32+1088+16+8],
"D B + ephemeral ML-KEM-512 for PQ-FS":[32+768+800+16+8, 32+768+768+16+8],
"E C + ephemeral ML-KEM-768 for PQ-FS":[32+1088+1184+16+8, 32+1088+1088+16+8],
"F sig-auth ML-DSA-44 + eph ML-KEM-768 (keys pinned)":[1184+2420+16+8, 1088+2420+16+8],
"G sig-auth Falcon-512 + eph ML-KEM-512 (keys pinned)":[800+666+16+8, 768+666+16+8],
"H Rosenpass-like McEliece-348864 static ct + eph ML-KEM-512":[96+800+16+8, 96+768+16+8],
}
print("name | bytes | frames | SF7 s | SF9 s | SF12 s")
for k,v in P.items():
    tot=sum(v); fr=0; t={7:0,9:0,12:0}
    for m in v:
        for sf in t:
            n,tt=send(m,sf); t[sf]+=tt
        fr+=math.ceil(m/U)
    print(f"{k} | {tot} | {fr} | {t[7]:.2f} | {t[9]:.2f} | {t[12]:.1f}")
print("frames/hour at 1% SF7:", 36/toa(250,7), " 10%:",360/toa(250,7))
print("frames/hour at 1% SF12:", 36/toa(250,12))
# loss: prob all n frames ok with per-frame loss p
for p in (0.05,0.1,0.2):
    print("loss",p,[ (n, round((1-p)**n,3)) for n in (1,4,6,11,21)])
