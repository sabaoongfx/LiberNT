import sys
from PIL import Image
n=int(sys.argv[1]); h=int(sys.argv[2]) if len(sys.argv)>2 else 730
w=1020; c=3 if n>4 else 2; s=.67 if n>4 else 1
o=Image.new('RGB',(int((w+6)*s)*c,int((h+8)*s)*((n+c-1)//c)))
for i in range(n): o.paste(Image.open('h%d.ppm'%i).crop((130,10,1150,10+h)).resize((int(w*s),int(h*s))),(i%c*int((w+6)*s),i//c*int((h+8)*s)))
o.save('h.png')
