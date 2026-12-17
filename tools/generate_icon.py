from PIL import Image, ImageDraw
import os
S=4; N=256
im=Image.new("RGB",(N*S,N*S),(0,0,0)); d=ImageDraw.Draw(im)
def bezier(a,b,c,e,steps=32):
    out=[]
    for i in range(steps+1):
        t=i/steps; u=1-t
        x=u**3*a[0]+3*u*u*t*b[0]+3*u*t*t*c[0]+t**3*e[0]
        y=u**3*a[1]+3*u*u*t*b[1]+3*u*t*t*c[1]+t**3*e[1]
        out.append((int(x*S),int(y*S)))
    return out
segs=[
((128,28),(82,28),(55,63),(57,108)),((57,108),(59,139),(43,151),(24,170)),
((24,170),(13,181),(19,196),(38,190)),((38,190),(56,183),(58,170),(70,166)),
((70,166),(66,190),(53,204),(62,224)),((62,224),(68,242),(83,234),(91,219)),
((91,219),(106,193),(130,190),(150,175)),((150,175),(142,198),(143,216),(155,222)),
((155,222),(167,234),(177,218),(181,201)),((181,201),(190,180),(213,164),(218,136)),
((218,136),(229,91),(204,42),(165,31)),((165,31),(151,27),(139,27),(128,28))]
pts=[]
for seg in segs:
    p=bezier(*seg); pts.extend(p if not pts else p[1:])
d.polygon(pts,fill=(247,247,247))
d.polygon([(91*S,79*S),(121*S,99*S),(104*S,116*S),(91*S,108*S),(86*S,94*S)],fill=(0,0,0))
d.polygon([(153*S,99*S),(179*S,77*S),(179*S,99*S),(171*S,113*S),(160*S,111*S)],fill=(0,0,0))
im=im.resize((N,N),Image.Resampling.LANCZOS)
os.makedirs("resources",exist_ok=True)
im.save("resources/DotaHelperByPeell.ico",format="ICO",sizes=[(16,16),(24,24),(32,32),(48,48),(64,64),(128,128),(256,256)])
