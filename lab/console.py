# Read-only capture of the kernel's USB console on macOS. Usage: console.py OUTDIR SECONDS
import sys,glob,os,time,termios,select
out,limit=sys.argv[1],float(sys.argv[2]); os.makedirs(out,exist_ok=True)
log=open(out+'/console.log','a',buffering=1); raw=open(out+'/console.raw','ab',buffering=0)
t0=time.time(); fd=None; first=None; gone=None; buf=b''; n=0
def say(m): print(f'[{time.time()-t0:7.1f}] {m}',flush=True)
base=set(glob.glob('/dev/cu.usbmodem*'))
while time.time()-t0<limit:
    if fd is None:
        c=[p for p in glob.glob('/dev/cu.usbmodem*') if 'TB321FU' in p.upper() or p not in base]
        if not c:
            if gone and time.time()-gone>float(os.environ.get("GONE","12")): break
            time.sleep(.05); continue
        try:
            fd=os.open(c[0],os.O_RDONLY|os.O_NOCTTY|os.O_NONBLOCK); a=termios.tcgetattr(fd)
            a[0]=a[1]=a[3]=0; a[2]=termios.CS8|termios.CREAD|termios.CLOCAL|termios.HUPCL; a[6][termios.VMIN]=0; a[6][termios.VTIME]=0
            termios.tcsetattr(fd,termios.TCSANOW,a); say('console open '+c[0])
        except OSError as e: say(f'open failed {e}'); fd=None; time.sleep(.2); continue
    try:
        if not select.select([fd],[],[],.5)[0]:
            if not glob.glob('/dev/cu.usbmodem*'): raise OSError('port gone')
            continue
        d=os.read(fd,65536)
        if not d:
            if not glob.glob('/dev/cu.usbmodem*'): raise OSError('port gone')
            time.sleep(.02); continue
    except OSError as e: say(f'console closed: {e}'); os.close(fd); fd=None; gone=time.time(); continue
    first=first or time.time(); n+=len(d); raw.write(d); buf+=d
    *ls,buf=buf.split(b'\n')
    for l in ls: log.write(f'{time.time()-first:8.3f} '+l.decode(errors='replace').rstrip('\r')+'\n')
if buf: log.write(buf.decode(errors='replace')+'\n')
say(f'done, {n} bytes'); sys.exit(0 if n else 2)
