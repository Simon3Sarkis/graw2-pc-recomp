# Run inside qrenderdoc. RD_IN, RD_OUT, RD_EVENT, RD_IDS (numeric texture ids), RD_ROWS (comma list): at that
# event, each texture's mean over the row (all columns) of every channel, for each row. Float and unorm 8/10 bit.
import os, struct
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; ev = int(os.environ['RD_EVENT'])
ids = [s.strip() for s in os.environ['RD_IDS'].split(',')]; rows = [int(r) for r in os.environ['RD_ROWS'].split(',')]
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    ctl.SetFrameEvent(ev, True)
    texs = {str(int(t.resourceId)): t for t in ctl.GetTextures()}
    for i in ids:
        t = texs[i]; fmt = t.format.Name()
        data = ctl.GetTextureData(t.resourceId, rd.Subresource(0, 0, 0))
        W = t.width; bpp = len(data) // (W * t.height)
        w('== tex', i, fmt, t.width, t.height, 'bpp', bpp, 'event', ev)
        for r in rows:
            if r >= t.height: continue
            row = data[r * W * bpp:(r + 1) * W * bpp]
            if fmt.startswith('R32') and bpp == 4:
                v = struct.unpack('<%df' % W, row); w(' row', r, 'mean %.6f' % (sum(v) / W))
            elif 'R10G10B10A2' in fmt:
                s = [0.0] * 4
                for (p,) in struct.iter_unpack('<I', row):
                    s[0] += p & 1023; s[1] += (p >> 10) & 1023; s[2] += (p >> 20) & 1023; s[3] += p >> 30
                w(' row', r, ' '.join('%.2f' % (c / W) for c in s))
            else:
                s = [sum(row[c::bpp]) / W for c in range(bpp)]
                w(' row', r, ' '.join('%.2f' % c for c in s))
    ctl.Shutdown(); cap.Shutdown()
except Exception as e:
    w('ERROR', repr(e))
log.close()
import sys; sys.exit(0)
