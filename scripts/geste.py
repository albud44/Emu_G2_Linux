"""Gestes et touches envoyes a l'execution en cours, par QMP (comme la fenetre).

    python3 scripts/geste.py swipe X1 Y1 X2 Y2 [MS]   glisse sur l'ecran 320x240
    python3 scripts/geste.py tap X Y
    python3 scripts/geste.py hold X Y [MS]            toucher tenu (1000 ms par defaut)
    python3 scripts/geste.py pinch X Y D1 D2 [MS]     deux doigts a X-D et X+D, D de D1 a D2
    python3 scripts/geste.py key QCODE                ex. down, ret, f12
"""
import json,socket,os,sys,time
HERE=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
run=os.path.realpath(os.path.join(HERE,'prive','runs','dernier'))
s=socket.socket(socket.AF_UNIX); s.connect(run+'/qmp.sock'); f=s.makefile('rw'); f.readline()
def c(n,**a):
    f.write(json.dumps({"execute":n,"arguments":a})+"\n"); f.flush()
    while True:
        r=json.loads(f.readline())
        if 'return' in r or 'error' in r: return r
c('qmp_capabilities')
def pos(x,y): return [{"type":"abs","data":{"axis":"x","value":int(x*0x7fff/319)}},{"type":"abs","data":{"axis":"y","value":int(y*0x7fff/239)}}]
def btn(d): return [{"type":"btn","data":{"down":d,"button":"left"}}]
a=sys.argv[1]
if a=='swipe':
    x1,y1,x2,y2=map(int,sys.argv[2:6]); ms=int(sys.argv[6]) if len(sys.argv)>6 else 300
    print(c('input-send-event',events=pos(x1,y1)+btn(True)))
    n=10
    for i in range(1,n+1):
        time.sleep(ms/1000/n); c('input-send-event',events=pos(x1+(x2-x1)*i/n,y1+(y2-y1)*i/n))
    time.sleep(0.05); print(c('input-send-event',events=btn(False)))
elif a=='tap':
    x,y=map(int,sys.argv[2:4]); c('input-send-event',events=pos(x,y)+btn(True)); time.sleep(0.12); print(c('input-send-event',events=btn(False)))
elif a=='hold':
    x,y=map(int,sys.argv[2:4]); ms=int(sys.argv[4]) if len(sys.argv)>4 else 1000
    c('input-send-event',events=pos(x,y)+btn(True)); time.sleep(ms/1000); print(c('input-send-event',events=btn(False)))
elif a=='pinch':
    x,y,d1,d2=map(int,sys.argv[2:6]); ms=int(sys.argv[6]) if len(sys.argv)>6 else 400
    def mtt(t,slot,ax='x',v=0):
        return {"type":"mtt","data":{"type":t,"slot":slot,"tracking-id":slot+1,"axis":ax,"value":v}}
    def doigts(d,debut=False):
        ev=[]
        for slot,px in ((0,x-d),(1,x+d)):
            if debut: ev.append(mtt("begin",slot))
            ev+=[mtt("data",slot,"x",int(px*0x7fff/319)),mtt("data",slot,"y",int(y*0x7fff/239))]
        return ev
    c('input-send-event',events=doigts(d1,True))
    n=10
    for i in range(1,n+1):
        time.sleep(ms/1000/n); c('input-send-event',events=doigts(d1+(d2-d1)*i/n))
    time.sleep(0.05); print(c('input-send-event',events=[mtt("end",0),mtt("end",1)]))
elif a=='key':
    k={"type":"key","data":{"down":True,"key":{"type":"qcode","data":sys.argv[2]}}}
    print(c('input-send-event',events=[k])); time.sleep(0.15); k["data"]["down"]=False; print(c('input-send-event',events=[k]))
