# Run inside qrenderdoc. RD_IN, RD_OUT, RD_ID (texture id, 8-bit RGBA), RD_EVENTS (two or more event ids): the
# per-row mean brightness of the texture after each event, written as one line per row that any event changed.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; tid = os.environ['RD_ID']
evs = [int(e) for e in os.environ['RD_EVENTS'].split(',')]
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    cols = []
    for ev in evs:
        ctl.SetFrameEvent(ev, True)
        t = [x for x in ctl.GetTextures() if str(int(x.resourceId)) == tid][0]
        d = ctl.GetTextureData(t.resourceId, rd.Subresource(0, 0, 0))
        W = t.width; H = t.height; rowb = W * 4
        means = []
        for r in range(H):
            row = d[r * rowb:(r + 1) * rowb]
            means.append((sum(row[0::4]) + sum(row[1::4]) + sum(row[2::4])) / (3.0 * W))
        cols.append(means)
    w('rows', len(cols[0]), 'events', evs)
    for r in range(len(cols[0])):
        vals = [c[r] for c in cols]
        if max(vals) - min(vals) > 0.01:
            w(r, ' '.join('%.2f' % v for v in vals))
    ctl.Shutdown(); cap.Shutdown()
except Exception as e:
    w('ERROR', repr(e))
log.close()
import sys; sys.exit(0)
