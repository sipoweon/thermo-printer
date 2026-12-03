# Erzeugt ThermoCam/src/dither_tables.h (Aufruf: python3 tools/gen_dither_tables.py ThermoCam/src/dither_tables.h): Blue-Noise-Schwellen (Void-and-Cluster, 64x64)
# und ein 45°-Halbtonraster (10x10, runde Punkte).
import numpy as np, sys
N=64; SIGMA=1.5
rng=np.random.default_rng(12345)
yy,xx=np.meshgrid(np.arange(N),np.arange(N),indexing='ij')
dx=np.minimum(xx,N-xx); dy=np.minimum(yy,N-yy)
K=np.exp(-(dx*dx+dy*dy)/(2*SIGMA*SIGMA))   # Gauß mit Umlauf, Zentrum (0,0)
def kern(y,x): return np.roll(np.roll(K,y,0),x,1)
def energy(B):
    return np.real(np.fft.ifft2(np.fft.fft2(B)*np.fft.fft2(K)))
B=np.zeros((N,N)); idx=rng.choice(N*N,N*N//10,replace=False); B.flat[idx]=1
E=energy(B)
while True:  # Startmuster entzerren
    i=np.argmax(np.where(B==1,E,-1e9)); y,x=divmod(i,N); B[y,x]=0; E-=kern(y,x)
    j=np.argmin(np.where(B==0,E,1e9)); y2,x2=divmod(j,N); B[y2,x2]=1; E+=kern(y2,x2)
    if j==i: break
rank=np.zeros((N,N),int); ones=int(B.sum())
B1=B.copy(); E1=E.copy(); r=ones-1
while r>=0:  # Phase 1: Cluster entfernen
    i=np.argmax(np.where(B1==1,E1,-1e9)); y,x=divmod(i,N); B1[y,x]=0; E1-=kern(y,x); rank[y,x]=r; r-=1
B2=B.copy(); E2=E.copy(); r=ones
while r<N*N:  # Phase 2+3: Lücken füllen
    j=np.argmin(np.where(B2==0,E2,1e9)); y,x=divmod(j,N); B2[y,x]=1; E2+=kern(y,x); rank[y,x]=r; r+=1
blue=(1+rank*255//(N*N)).astype(np.uint8)  # 1..255: Weiß bleibt weiß, Schwarz schwarz
assert blue.min()==1 and blue.max()==255
# Halbton: 45°, Punktzentren auf (0,0) und (M/2,M/2), Punktfunktion cos+cos. Gleichstände
# innerhalb eines Punkts über den Winkel zum Zentrum auflösen (Punkt wächst rundum), beide
# Punkte der Kachel bekommen dieselben Schwellen.
M=8  # gerade; Rasterweite 203 dpi / (M/sqrt 2): 8 -> ~36 lpi
s=np.zeros((M,M))
for y in range(M):
    for x in range(M):
        px,py=x+0.5,y+0.5
        u=(px+py)/M; v=(px-py)/M
        k=round(u); m=round(v)
        cx,cy=(k+m)*M/2,(k-m)*M/2
        ang=(np.arctan2(py-cy,px-cx)%(2*np.pi))/(2*np.pi)
        s[y,x]=np.round(np.cos(2*np.pi*u)+np.cos(2*np.pi*v),6)+ang*1e-4
order=np.argsort(-s.ravel(),kind='stable')
thr=np.zeros(M*M)
vals=np.round(s.ravel()[order],8); k=0
while k<M*M:  # gleiche Werte = gleiche Schwelle (beide Punkte wachsen gleich)
    l=k
    while l<M*M and vals[l]==vals[k]: l+=1
    r=(k+l-1)/2
    for t in range(k,l): thr[order[t]]=255-(r+0.5)*256/(M*M)
    k=l
half=np.clip(np.round(thr),1,255).astype(np.uint8).reshape(M,M)
out=['// Erzeugt von tools/gen_dither_tables.py, nicht von Hand ändern.','#pragma once','#include <stdint.h>','',
'// Blue Noise (Void-and-Cluster, 64x64, sigma 1.5): Pixel schwarz, wenn Grauwert < Schwelle','static constexpr int kBlueN = 64;',
'static const uint8_t kBlueNoise[64][64] = {']
for y in range(N): out.append('    {'+','.join(str(v) for v in blue[y])+'},')
lpi=round(203/(M/np.sqrt(2)))
out+=['};','',f'// Halbton 45°, {M}x{M} (zwei runde Punkte je Kachel, ~{lpi} lpi bei 203 dpi): schwarz, wenn Grauwert < Schwelle',
f'static constexpr int kHalfN = {M};',f'static const uint8_t kHalftone[{M}][{M}] = {{']
for y in range(M): out.append('    {'+','.join(str(v) for v in half[y])+'},')
out.append('};')
open(sys.argv[1],'w').write('\n'.join(out)+'\n')
