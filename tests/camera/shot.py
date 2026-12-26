# shot.py front|rear|macro OUT-ON-THE-TABLET [register=value ...] - one raw picture; the camera is switched off again afterwards
import sys, json, time; sys.path.insert(0, __file__.rsplit('/', 1)[0])
from cam import *
name, out = sys.argv[1:3]; cam = CAMERAS[name]; W, H = cam['size']; stride = W * 10 // 8 + 15 & ~15; extra = [[int(x, 16) for x in a.split('=')] for a in sys.argv[3:]]
rows = {int(k): v for k, v in json.load(open(sys.path[0] + '/../../private-camera/' + cam['file'] + '.json')).items()}
b = Bench(); supplies(b); clocks(b); s = control(b); c = s if cam['bus'] else bus0(b); m, a = cam['line'], cam['addr']
power(b, s, cam); r = c.read(m, a, cam['ident'], 2); print('sensor', r if isinstance(r, str) else r.hex())
for l in cam['lists']: load(c, m, a, rows[l], b)
for reg, v in extra: c.write(m, a, [reg >> 8, reg & 255, v])
iova = b.m(stride * H + 4096).go('memory')[0]; network(b); receiver_clocks(b, cam['phy']); phy_on(b, cam['phy'], cam['lanes'], settle(cam['link']))
receive(b, cam['phy'], cam['lanes'], 0x2b, stride, H, iova)
load(c, m, a, rows[cam['on']], b); time.sleep(1.2)
show(b, 'path', CSID + 0xec, CSID + 0x8c, CSID + 0x9c, CSID + 0x240, CSID + 0x244, CSID + 0x248); show(b, 'writer', VFE + 0x20, VFE + 0x268, VFE + 0x270, VFE + 0x478)
load(c, m, a, rows[cam['off']], b); time.sleep(.15); b.w(VFE + 0x400, 0).w(CSID + 0x500, 0).f().go('stop'); print(b.get(out, 0, stride * H)); power(b, s, cam, 0)
print('size', W, H, stride, cam['order'])
