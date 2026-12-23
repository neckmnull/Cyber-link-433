import math
def toa(pl, sf, bw=125e3, cr=1, pre=8, crc=1, ih=0, de=None):
    if de is None: de = 1 if (2**sf/bw)>=16e-3 else 0
    ts = 2**sf/bw
    n = 8 + max(math.ceil((8*pl-4*sf+28+16*crc-20*ih)/(4*(sf-2*de)))*(cr+4),0)
    return (pre+4.25)*ts + n*ts
# check vs known:
for sf in (7,9,10,12):
    print("SF",sf,"255B ms %.1f"%(toa(255,sf)*1e3),"250B %.1f"%(toa(250,sf)*1e3), "51B %.1f"%(toa(51,sf)*1e3), "20B %.1f"%(toa(20,sf)*1e3))
objs=[("X25519 pk",32),("ML-KEM-512 ek",800),("ML-KEM-512 ct",768),("ML-KEM-768 ek",1184),("ML-KEM-768 ct",1088),("ML-DSA-44 pk",1312),("ML-DSA-44 sig",2420),("Falcon-512 pk",897),("Falcon-512 sig ~",666),("X25519MLKEM768 share",1216),("McEliece348864 ct",96),("Ed25519 sig",64)]
FRAG_PAYLOAD=250-6-2-8  # hypothetical: 250B max, 6B hdr, 2B CRC? we use 230B usable after 20B overhead
for useful in (230,):
  print("usable per frame",useful)
  for name,b in objs:
    n=math.ceil(b/useful); last=b-(n-1)*useful
    row=[name,b,n]
    for sf in (7,9,12):
        t=(n-1)*toa(useful+20,sf)+toa(last+20,sf)
        row.append("%.2fs"%t)
        row.append("1%%:%.0fs"%(t/0.01))
        row.append("10%%:%.0fs"%(t/0.1))
    print(row)
