"""Gera o guia a partir de MANUAL_LANTERNRIG.md. Requer reportlab."""
import math
import re
from pathlib import Path
from reportlab.pdfgen import canvas
from reportlab.lib.colors import HexColor
from reportlab.lib.pagesizes import A4
from reportlab.pdfbase import pdfmetrics as fonts
from reportlab.pdfbase.ttfonts import TTFont

root = Path(__file__).resolve().parents[1]
for name, file in [('R','AtkinsonHyperlegible-Regular'), ('B','AtkinsonHyperlegible-Bold'),
                   ('M','JetBrainsMono-SemiBold')]:
    fonts.registerFont(TTFont(name,str(root/'Assets'/'Fonts'/(file+'.ttf'))))

pages = (root/'MANUAL_LANTERNRIG.md').read_text(encoding='utf8').split('\n## ')[1:]
groups = [(0,'Primeiros passos'),(3,'Construção do timbre'),(8,'Tempo e espaço'),
          (14,'Repertório'),(18,'Ao vivo')]
assert len(pages)==22
W,H=A4
c=canvas.Canvas(str(root/'LanternRig_Manual_Oficial.pdf'),pagesize=A4,pageCompression=1,invariant=1)
c.setTitle('LanternRig | Guia do usuário')
c.setAuthor('LanternRig')
c.setViewerPreference('DisplayDocTitle','true')
ink='#0B1C20'
paper='#F7FAF8'
mint='#68E6B9'
gold='#FFCA80'
green='#096950'
gray='#435C5C'
soft='#C4DAD4'

def box(x,y,w,h,color,r=0):
    c.setFillColor(HexColor(color))
    c.roundRect(x,H-y-h,w,h,r,stroke=0,fill=1)

def text(x,y,s,size=12,font='R',color=ink,right=False):
    c.setFont(font,size)
    c.setFillColor(HexColor(color))
    width=fonts.stringWidth(s,font,size)
    assert (x-width>=0 if right else x+width<W),s
    (c.drawRightString if right else c.drawString)(x,H-y,s)

def lines(s,w,font,size):
    line=''
    for word in s.split():
        test=(line+' '+word).strip()
        if fonts.stringWidth(test,font,size)>w:
            yield line
            line=word
        else:
            line=test
    yield line

def para(x,y,s,w,size,leading,color,font='R'):
    for line in lines(s,w,font,size):
        text(x,y,line,size,font,color)
        y+=leading
    return y

def wave(y,amp,seed=0):
    c.saveState()
    for j in range(32):
        t=j/31
        c.setStrokeColor(HexColor(gold if j==31 else mint))
        c.setStrokeAlpha(.10+.67*t**3)
        c.setLineWidth(.65 if j<31 else 1.35)
        p=c.beginPath()
        for i in range(301):
            u=i/300
            a=math.exp(-((u-.33-.38*t)/.25)**2)
            v=amp*(a*math.sin(15*u+seed+t*4)*.85+.27*math.cos(9*u+t*5))
            (p.moveTo if not i else p.lineTo)(u*W,H-y-v)
        c.drawPath(p)
    c.restoreState()

# Percursos de leitura no cabeçalho de cada tarefa.
routes = {
    0: ['Guitarra','Hi-Z','Audio','Master','Fones'],
    1: ['V','CHAIN','V','BOARD'],
    2: ['Amp','Cab','Delay','Reverb','Saída'],
    4: ['OD','Amp','Cab','Solo Boost'],
    5: ['Amp','NAM','LOAD','NAM SETUP'],
    6: ['IR ALIGN','Preview','Apply','SAVE'],
    8: ['120 BPM','1/4 = 500 ms','1/8 = 250 ms'],
    11: ['Cena A   30%','Morph   3 s','Cena B   100%'],
    13: ['Banco','Preset','Cena','SAVE'],
    14: ['MIDI / +','Scene Morph','Apply','SAVE'],
    16: ['Measure OFF','Measure ON','Preview','Apply'],
    17: ['ASSIGN','Source','Target','Min / Max'],
    18: ['CALL','CABLE Input','CABLE Output','Reunião'],
    19: ['Backup','Atualização','Conferência']
}

routes = {(k if k < 11 else k+1): v for k,v in routes.items()}
routes[11] = ['Reverb','HEX','HEX +','SAVE']

def diagram(labels):
    width=(W-86-18*(len(labels)-1))/len(labels)
    box(43,165,W-86,1.2,'#48685F')
    for k,s in enumerate(labels):
        x=43+k*(width+18)
        end=k==len(labels)-1
        box(x,152,width,27,mint if end else '#203C3E',6)
        text(x+(width-fonts.stringWidth(s,'M',10))/2,169,s,10,'M',ink if end else paper)

def link(key,x,y,w,h):
    c.linkRect('',key,(x,H-y-h,x+w,H-y),relative=0,thickness=0)

def bookmark(key,title):
    c.bookmarkPage(key)
    c.addOutlineEntry(title,key)

def footer(n):
    box(42,788,W-84,1,'#D0E0DA')
    text(42,811,'LanternRig',12,'B')
    text(243,811,'VOLTAR AO ÍNDICE',9,'M',green)
    link('index',222,791,141,31)
    text(W-42,811,f'{n:02} / 24',10,'M',gray,True)

bookmark('cover','LanternRig')
box(0,0,W,H,ink)
text(43,65,'GUITARRA   /   WINDOWS',11,'M',mint)
text(W-43,65,'PT-BR',11,'M',soft,True)
box(43,87,W-86,.7,'#32534F')
text(37,225,'LanternRig',92,'B',paper)
text(44,279,'Guia do usuário',33,'R',mint)
wave(463,127)
text(44,670,'Do primeiro som ao palco',25,'B',paper)
para(45,701,'Monte a cadeia, compare timbres e prepare cada mudança de cena para tocar ao vivo.',395,15,21,soft)
box(44,761,179,38,mint,9)
text(61,785,'ABRIR ÍNDICE    +',12,'M')
link('index',44,761,179,38)
text(W-44,785,'22 CAPÍTULOS',10,'M',gold,True)
c.showPage()

bookmark('index','Índice')
box(0,0,W,H,paper)
box(0,0,W,121,ink)
text(42,41,'LANTERNRIG    /    GUIA DO USUÁRIO',10,'M',mint)
text(41,91,'Índice',38,'B',paper)
text(W-42,89,'CLIQUE PARA NAVEGAR',10,'M',soft,True)
y=133
for i,chapter in enumerate(pages):
    if i in dict(groups):
        y+=23
        text(42,y,dict(groups)[i].upper(),10,'M',green)
        y+=4
    y+=23
    title=chapter.splitlines()[0]
    text(43,y,title,13,'B')
    box(53+fonts.stringWidth(title,'B',13),y-4,463-fonts.stringWidth(title,'B',13),.55,'#CCDCD6')
    text(W-43,y,f'{i+3:02}',11,'M',green,True)
    link(str(i),40,y-16,W-80,22)
text(42,807,'LanternRig',12,'B')
text(W-42,807,'02 / 24',10,'M',gray,True)
c.showPage()

for i,chapter in enumerate(pages):
    parts=chapter.split('\n### ')
    title,lead=parts[0].strip().split('\n')
    parts[-1],note=parts[-1].split('\n> ')
    blocks=[p.strip().split('\n',1) for p in parts[1:]]
    assert len(blocks)==4
    group=next(s for start,s in reversed(groups) if i>=start)
    bookmark(str(i),title)
    box(0,0,W,H,paper)
    box(0,0,W,194,ink)
    text(42,36,f'{i+1:02}   /   '+group.upper(),10,'M',mint)
    text(W-43,36,'LANTERNRIG',10,'M',soft,True)
    text(41,82,title,31,'B',paper)
    bottom=para(43,111,lead,W-86,14,18,soft)
    assert bottom<=150,title
    if i in routes:
        diagram(routes[i])
    else:
        wave(171,19,i*.59)
    size=12.5
    def height(s):
        return len(list(lines(s,466,'R',size)))*size*1.28
    while sum(height(s) for _,s in blocks)>320:
        size-=.25
    assert size>=11
    gap=(454-sum(height(s) for _,s in blocks))/4
    y=232
    for j,(label,body) in enumerate(blocks):
        box(42,y-16,28,22,'#D7F2E7',5)
        text(49,y-1,f'{j+1:02}',10,'M',green)
        text(84,y,label,16,'B')
        y=para(84,y+21,body,466,size,size*1.28,gray)+gap-21
    box(42,690,W-84,83,ink,11)
    text(58,711,'NA PRÁTICA',9,'M',gold)
    end=para(58,730,note.strip(),W-116,11.6,14.5,paper)
    assert end<=779,title
    footer(i+3)
    c.showPage()
c.save()
