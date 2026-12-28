"""shots.py OUT.png NAME...: pictures build/shots/NAME.ppm in one sheet, twice the size"""
import sys; from PIL import Image
n=sys.argv[2:]; c=min(3,len(n)); r=(len(n)+c-1)//c; s=Image.new('RGB',(c*486,r*366))
for i,x in enumerate(n): s.paste(Image.open(__import__('os').path.dirname(__import__('os').path.dirname(__import__('os').path.abspath(__file__)))+'/build/shots/%s.ppm'%x).resize((480,360),Image.LANCZOS),(i%c*486,i//c*366))
s.save(sys.argv[1])
