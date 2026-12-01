#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Maintainer-only generator. Runtime and builds consume pre-generated PNGs.
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont, ImageColor
root=Path(__file__).resolve().parents[1]/'resources/menu'
output=root/'previews'; output.mkdir(exist_ok=True)
fontpath='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
font=lambda n: ImageFont.truetype(fontpath,n)
labels=['Files','Browser','Terminal','Editor','Store','Settings','Music','Images','Office','Monitor','Archive','Help']
icons=['#e2b866','#6eafde','#81bd8e','#b69ed9','#95b8d6','#a9c96d']
for file in sorted((root/'presets').glob('*.json')):
    cfg=json.loads(file.read_text()); w=cfg['window']; mode=cfg['layout']['mode']; c=cfg['colors']
    def color(key, default):
        try:return ImageColor.getrgb(c.get(key,default))[:3]
        except ValueError:return ImageColor.getrgb(default)
    bg=color('background','#252932');fg=color('text_normal','#e6e8ea');side=color('categories_background','#303642');edge=color('border','#64696e');accent=color('selected_background','#88ad69');sel=color('selected_text','#ffffff');btn=color('button_normal_background','#3a4148')
    im=Image.new('RGBA',(412,292));d=ImageDraw.Draw(im)
    def rr(b,r=5,fill=side,outline=None):d.rounded_rectangle(tuple(map(int,b)),r,fill=fill,outline=outline,width=1)
    def text(x,y,t,n=9,col=fg):d.text((int(x),int(y)),t,font=font(n),fill=col)
    def glyph(x,y,i,s=16):
        x,y=int(x),int(y); co=icons[i%len(icons)];rr((x,y,x+s,y+s),4,co)
        if s<12:return
        if i%6==0:d.rectangle((x+3,y+6,x+s-3,y+s-4),outline='#6d502d',width=1);d.line((x+3,y+5,x+7,y+5),fill='#6d502d',width=2)
        elif i%6==1:d.ellipse((x+3,y+3,x+s-3,y+s-3),outline='#164767',width=1);d.line((x+3,y+s//2,x+s-3,y+s//2),fill='#164767')
        elif i%6==2:d.rectangle((x+3,y+4,x+s-3,y+s-4),outline='#274b3a');d.line((x+5,y+7,x+8,y+9,x+5,y+11),fill='#274b3a')
        elif i%6==3:d.rectangle((x+5,y+3,x+s-4,y+s-3),outline='#59406b');d.line((x+7,y+7,x+s-6,y+7),fill='#59406b')
        else:d.ellipse((x+4,y+4,x+s-4,y+s-4),outline='#35485a',width=2)
    def search(x,y,ww):rr((x,y,x+ww,y+20),5,side,edge);d.ellipse((x+7,y+6,x+13,y+12),outline=fg);d.line((x+12,y+11,x+15,y+14),fill=fg);text(x+21,y+4,'Search applications…',9)
    ratio=w['width']/w['height']; ww=min(388,int(268*ratio)); hh=min(268,int(388/ratio)); x=(412-ww)//2;y=(292-hh)//2; X=x+ww;Y=y+hh
    rr((x,y,X,Y),9,bg,edge)
    if mode=='cascade':
        ww=145;x=45;y=26;X=x+ww;Y=266;im=Image.new('RGBA',(412,292));d=ImageDraw.Draw(im);rr((x,y,X,Y),6,bg,edge)
        for j,t in enumerate(['Accessories','Development','Graphics','Internet','Office','Settings','System','Utilities']):
            yy=y+8+j*23
            if j==3:rr((x+4,yy-2,X-4,yy+19),4,accent)
            glyph(x+9,yy,j,15);text(x+30,yy+2,t,10,sel if j==3 else fg);text(X-15,yy+1,'›',12,sel if j==3 else fg)
        rr((X+2,y+75,X+145,y+177),6,bg,edge)
        for j,t in enumerate(['Web browser','Email','Network tools','Downloads']):glyph(X+9,y+82+j*23,j+1,15);text(X+29,y+84+j*23,t,10)
        text(x+10,Y-20,'Run     Log out',10)
    elif mode=='panorama':
        # Three-column reference: app labels beside icons, profile/search/clock/places.
        sw=int(ww*.16); rw=int(ww*.20); left=x+sw; right=X-rw
        d.rectangle((x+1,y+1,left,Y-1),fill=side);d.rectangle((right,y+1,X-1,Y-1),fill=side)
        text(x+5,y+7,'Luvarek',11)
        for j,t in enumerate(['Favorites','Utilities','Games','Graphics','Internet','Multimedia','Office','System','Desktop','Flatpak']):
            yy=y+27+j*10
            if yy+10>Y-4:break
            if j==0:d.rectangle((x+3,yy-1,left-3,yy+10),fill=accent)
            glyph(x+5,yy,j,9);text(x+17,yy,t,7,sel if j==0 else fg)
        cw=(right-left-12)/3
        for j,t in enumerate(labels[:9]):
            xx=left+5+(j%3)*cw;yy=y+22+(j//3)*22
            glyph(xx,yy,j,12);text(xx+15,yy+2,t,7)
        rr((right+4,y+5,X-4,y+25),4,side,edge);d.ellipse((right+9,y+11,right+15,y+17),outline=fg);d.line((right+14,y+16,right+18,y+19),fill=fg);text(right+21,y+10,'Search',7)
        cx=right+rw//2;cy=y+43
        d.ellipse((cx-12,cy-12,cx+12,cy+12),fill=accent);d.ellipse((cx-4,cy-7,cx+4,cy+1),fill=fg);d.rounded_rectangle((cx-7,cy+2,cx+7,cy+8),3,fill=fg)
        d.text((cx,y+59),'User',font=font(8),fill=fg,anchor='mt')
        for j in range(3):glyph(cx-18+j*14,y+73,j,9)
        d.line((right+5,y+88,X-5,y+88),fill=edge)
        d.text((cx,y+96),'20:11',font=font(13),fill=fg,anchor='mt');d.text((cx,y+113),'Sunday 25 Oct',font=font(7),fill=fg,anchor='mt')
        d.line((right+5,y+126,X-5,y+126),fill=edge);text(right+5,y+131,'Places',8)
        for j,t in enumerate(['Home','Downloads','Documents']):
            yy=y+145+j*12
            if yy+10>Y:break
            glyph(right+5,yy,j,9);text(right+18,yy,t,7)
    elif mode in ('win11','luvarek-outline'):
        search(x+12,y+10,ww-24);top=y+38
        if mode=='luvarek-outline':
            for j,t in enumerate(['Favorites','Desktop','System']):
                cw=(ww-26)//3;xx=x+9+j*cw;rr((xx,top,xx+cw-4,top+20),4,accent if j==0 else side);text(xx+5,top+5,t,9,sel if j==0 else fg)
            top+=30;cols=4;rows=2
        else:text(x+12,top,'Pinned',12);text(X-63,top,'All apps ›',9);top+=24;cols=5;rows=3
        cw=(ww-24)/cols;ch=min(42,(Y-top-77)/rows)
        for j in range(cols*rows):
            xx=x+12+(j%cols)*cw;yy=top+(j//cols)*ch;glyph(xx+cw/2-9,yy,j,18);t=labels[j%len(labels)];d.text((int(xx+cw/2),int(yy+20)),t,font=font(8),fill=fg,anchor='mt')
        yy=Y-67;text(x+12,yy,'Recommended',10)
        for j,t in enumerate(['Files','Settings']):glyph(x+14+j*(ww//2),yy+16,j,15);text(x+33+j*(ww//2),yy+18,t,9)
        rr((x+5,Y-27,X-5,Y-5),4,side);text(x+12,Y-21,'User',10);text(X-65,Y-21,'⚙   ⏻',10)
    else:
        top=y+10;bottom=Y-31
        if w.get('search_bar_position')!='bottom':search(x+9,top,ww-18);top+=27
        else:search(x+9,Y-53,ww-18);bottom-=24
        if not w.get('hide_header'):text(x+10,top,'L U V A R E K',11);top+=20
        windows=mode=='windows';sw=min(89,ww//3)
        if windows:
            for j,t in enumerate(['All','Favorites','Internet','Office']):
                cw=(ww-18)//4;xx=x+9+j*cw;glyph(xx+cw//2-7,top,j,14);text(xx+3,top+16,t,8)
            top+=31;left=x+10
        else:
            rr((x+8,top,x+sw,bottom),4,side);left=x+sw+8
            for j,t in enumerate(['All','Accessories','Graphics','Internet','Office','System','Settings']):
                yy=top+5+j*20
                if yy+18>bottom:break
                if j==0:rr((x+10,yy-2,x+sw-2,yy+16),4,accent)
                glyph(x+13,yy,j,12);text(x+29,yy+1,t,8,sel if j==0 else fg)
        right=X-9
        if mode=='panorama-grid' and not w.get('hide_places'):
            right=X-76;rr((right+5,top,X-8,bottom),4,side)
            for j,t in enumerate(['Home','Desktop','Documents','Downloads','Pictures']):
                yy=top+8+j*22;glyph(right+9,yy,j,12);text(right+24,yy+1,t,8)
        text(left,top+2,'Applications',10);top+=20
        if mode=='compact':
            for j,t in enumerate(labels):
                yy=top+j*21
                if yy+18>bottom:break
                glyph(left+2,yy,j,14);text(left+22,yy+2,t,10)
        else:
            cols=max(2,(right-left)//48);cw=(right-left)/cols
            for j in range(16):
                yy=top+(j//cols)*40
                if yy+36>bottom:break
                xx=left+(j%cols)*cw;glyph(xx+cw/2-9,yy,j,18);d.text((int(xx+cw/2),yy+21),labels[j%len(labels)],font=font(8),fill=fg,anchor='mt')
        text(x+10,Y-21,'Run    Refresh',9);text(X-48,Y-21,'Log out',9)
    im.save(output/(file.stem+'.png'),optimize=True)
