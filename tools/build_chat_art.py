#!/usr/bin/env python3
"""Build native reaction sprites from the editable vector master.

Uses the existing RGB555 palette, transparent coverage and short RLE runs.
The build consumes the committed header; Inkscape/Pillow/numpy are authoring
dependencies only. No drawing, portrait or interface palette is changed.
"""
from pathlib import Path
import hashlib,json,re,subprocess,tempfile
import numpy as np
from PIL import Image

root=Path(__file__).resolve().parents[1];out=root/'assets/ui';out.mkdir(exist_ok=True)
defs='''<defs>
<radialGradient id="heart" cx=".35" cy=".2" r=".85"><stop stop-color="#ffd0e6"/><stop offset=".38" stop-color="#ff80bc"/><stop offset=".8" stop-color="#fb348b"/><stop offset="1" stop-color="#d72b79"/></radialGradient>
<linearGradient id="hand" x1="0" y1="0" x2=".8" y2="1"><stop stop-color="#fff0a1"/><stop offset=".45" stop-color="#ffc943"/><stop offset="1" stop-color="#f49a17"/></linearGradient>
<linearGradient id="whiteHand" x1="0" y1="0" x2=".8" y2="1"><stop stop-color="#ffffff"/><stop offset=".52" stop-color="#f5fbff"/><stop offset="1" stop-color="#95d6f2"/></linearGradient>
<linearGradient id="haha" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#e9ffff"/><stop offset=".3" stop-color="#7be3ff"/><stop offset=".66" stop-color="#21caff"/><stop offset="1" stop-color="#0098ec"/></linearGradient>
</defs>'''
heart='''<path d="M12 21C10.5 19.5 2.5 14.2 2.1 8.5C1.6 2.5 8 1.4 12 5.4C16 1.3 22.3 2.7 21.9 8.5C21.4 14 13.8 19.6 12 21Z" fill="url(#heart)" stroke="#ee4c93" stroke-width=".35"/>
<ellipse cx="7" cy="6.3" rx="3.2" ry="1.35" transform="rotate(-23 7 6.3)" fill="#ffffff" opacity=".4"/>'''
def hand(white=False,down=False):
    fill='whiteHand' if white else 'hand';edge='#80bcd6' if white else '#df941b'
    shine='#ffffff' if white else '#fff1a7';crease='#9acfe7' if white else '#e99a21'
    body=f'''<g stroke-linejoin="round" stroke-linecap="round">
<path d="M6.2 11.6L9.2 10.2Q10.8 7.1 11.6 3.3Q12 1.1 13.4 1.8Q15.5 2.7 14.9 5.2L14 9.3L19.6 9.2Q22 9.5 21.5 11.7Q23.1 13.5 21.1 15Q22 16.8 20 17.9Q20.5 20.2 17.7 20.7L10.2 20.5L6 18.8Z" fill="url(#{fill})" stroke="{edge}" stroke-width=".45"/>
<path d="M15.2 12L20.7 12M15.1 15L20.4 15M14.6 17.8L19.5 17.8" fill="none" stroke="{crease}" stroke-width=".6"/>
<path d="M12.7 3.3L12.7 6.4M9.3 12.3L8.4 16.8" fill="none" stroke="{shine}" stroke-width=".8"/>
<rect x="2" y="10.5" width="5.1" height="9.5" rx="1.3" fill="url(#{fill})" stroke="{edge}" stroke-width=".45"/>
</g>'''
    return '<g transform="translate(0 24) scale(1 -1)">'+body+'</g>' if down else body
letters='''<path d="M3 3Q3 1.6 4.5 2Q5.3 2.1 5.3 3.2V5.4H8.1V3.2Q8.1 1.5 9.6 2Q10.4 2.2 10.4 3.2L10.3 10Q10.2 11 8.9 11Q8 10.8 8.1 9.8V7.5H5.3V9.8Q5.1 11.5 3.5 10.7Z"/>
<path fill-rule="evenodd" d="M12 10L14.7 3Q15.4 1.4 16.8 2Q17.8 1.8 18.3 3L21 10Q21.2 11 19.6 11L18.3 8.7H15L14.3 10.8Q12.2 11.6 12 10ZM15.8 6.5H17.7L16.8 4.2Z"/>'''
haha='<g fill="url(#haha)" stroke="#1cb3ed" stroke-width=".3">'+letters+'<g transform="translate(0 11)">'+letters+'</g></g>'
middle='''<g stroke-linejoin="round" stroke-linecap="round">
<path d="M10.3 11V3Q10.3 1 11.9 1Q13.5 1 13.5 3V10.7Q14.1 9.5 15.3 9.8Q16.5 10 16.5 11.3Q17.2 10.3 18.2 11Q19.1 11.5 19.1 13.1V16.4Q19.1 18.6 17.3 20V22H9V20.1Q6.2 19.1 5.5 16.3L4.9 13.7Q4.5 12.2 5.8 11.7Q7.1 11.1 8 13L8.5 14.1V11.5Q8.5 9.7 9.5 9.9Q10.3 10 10.3 11Z" fill="url(#hand)" stroke="#df941b" stroke-width=".45"/>
<path d="M10.3 11V14M13.5 10.7V13.6M16.5 11.3V14M8.5 14.1Q10.6 13.9 11 15.5Q11.1 17 9.3 17.2M12.6 17.7L16 17.7" fill="none" stroke="#e99a21" stroke-width=".65"/>
<path d="M11.4 3V9.6M6.2 13L7.1 15.5M10 20.5H15.8" fill="none" stroke="#fff1a7" stroke-width=".8"/>
</g>'''
symbols=[heart,hand(),hand(down=True),haha,hand(white=True),hand(white=True,down=True),middle]
symbol_names=['heart','thumbs-up','thumbs-down','haha','white-thumbs-up','white-thumbs-down','middle-finger']
source=f'<svg xmlns="http://www.w3.org/2000/svg" width="{24*len(symbols)}" height="24" viewBox="0 0 {24*len(symbols)} 24">'+defs+''.join(f'<g transform="translate({i*24} 0)">{body}</g>' for i,body in enumerate(symbols))+'</svg>\n'
(out/'chat-reactions.svg').write_text(source)
colors=np.zeros((256,3),dtype=np.int32);colors[:]=[220,244,237]
colors[1:17]=[[255,255,255],[20,24,36],[45,95,225],[242,135,36],[239,207,58],[142,75,202],[214,66,85],[50,155,110],[165,174,193],[100,66,44],[245,142,181],[60,190,208],[31,51,122],[138,185,248],[237,214,181],[88,91,111]]
for index,color in {24:[185,222,241],25:[40,77,76],26:[248,255,251],27:[20,125,148],28:[83,118,111],29:[193,222,241],30:[45,140,223],31:[255,255,255],32:[159,197,190],33:[222,231,232],34:[157,206,229],35:[177,206,201],0:[98,168,200],80:[178,224,245],81:[111,187,223],82:[74,130,162],83:[46,101,136],112:[230,232,236]}.items():colors[index]=color
for i in range(8):colors[64+i]=[21+i*7,126+i*5,183+i*5];colors[72+i]=[31+i*7,140+i*5,195+i*5]
for i in range(15):colors[113+i]=[255-i*18//14,255-i*8//14,255-i*12//14]
palette=(root/'include/mii_photo_palette.hpp').read_text()
slots=list(map(int,re.search(r'PaletteSlots\[\]=\{([^}]*)',palette)[1].split(',')))
rgb=list(map(int,re.search(r'PaletteRGB\[\]=\{([^}]*)',palette)[1].split(',')))
colors[slots]=np.array(rgb).reshape((-1,3));colors=(colors>>3)*255//31
data=[];sprites=[]
with tempfile.TemporaryDirectory() as temp:
    raw=Path(temp)/'sheet.png'
    subprocess.run(['inkscape',str(out/'chat-reactions.svg'),'--export-width='+str(96*len(symbols)),'--export-background-opacity=0','--export-filename='+str(raw)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    sheet=Image.open(raw).convert('RGBA')
    for size in (18,24):
        preview=Image.new('RGBA',(size*len(symbols),size))
        for i in range(len(symbols)):
            image=sheet.crop((i*96,0,(i+1)*96,96)).resize((size,size),Image.Resampling.LANCZOS)
            pixels=np.asarray(image);distance=((pixels[:,:,:3].astype(np.int32)[:,:,None,:]-colors[None,None,1:,:])**2).sum(axis=3)
            indexed=distance.argmin(axis=2).astype(np.uint8)+1;indexed[pixels[:,:,3]<128]=0
            pixels_out=np.zeros((size,size,4),dtype=np.uint8);pixels_out[:,:,:3]=colors[indexed];pixels_out[:,:,3]=np.where(indexed,255,0)
            preview.paste(Image.fromarray(pixels_out),(i*size,0))
            flat=indexed.reshape(-1);start=len(data);at=0
            while at<len(flat):
                count=1
                while at+count<len(flat) and count<255 and flat[at+count]==flat[at]:count+=1
                data.extend([count,int(flat[at])]);at+=count
            sprites.append((start,len(data)-start,size))
        preview.save(out/f'chat-reactions-{size}.png')
header='// Generated by tools/build_chat_art.py; transparent RGB555-native vector sprites.\n#pragma once\n#include <cstdint>\nnamespace gp::chatart {\nstruct Sprite {uint16_t offset,length;uint8_t size;};\ninline constexpr uint8_t Pill=209,PillEdge=83,Focus=83,Blue=30;\ninline constexpr unsigned SpritesPerSize='+str(len(symbols))+';\ninline constexpr Sprite Sprites[]={'+','.join('{%d,%d,%d}'%s for s in sprites)+'};\ninline constexpr uint8_t Runs[]={\n'
header+='\n'.join(','.join(map(str,data[i:i+32]))+',' for i in range(0,len(data),32))+'\n};\n}\n'
(root/'include/chat_art.hpp').write_text(header)
(out/'chat-reactions-manifest.json').write_text(json.dumps({'sizes':[18,24],'symbols':symbol_names,'rle_bytes':len(data),'alpha_cutoff':128,'background_matte':False,'new_palette_slots':False,'svg_sha256':hashlib.sha256(source.encode()).hexdigest()},indent=2)+'\n')
print('Built reaction art:',len(data),'RLE bytes')
