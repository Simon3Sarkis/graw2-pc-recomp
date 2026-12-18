# Run inside qrenderdoc. RD_IN, RD_OUT, RD_X (column), RD_ROWS (comma list of rows): after every action that
# writes a colour target, the value of output 0 at (x, row) for each row (rows past the target's height
# skipped). Finds the draw where one row starts to differ from its neighbours (render-scale seams).
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
x = int(os.environ['RD_X']); rows = [int(r) for r in os.environ['RD_ROWS'].split(',')]
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n')
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    texs = {t.resourceId: t for t in ctl.GetTextures()}
    acts = []
    def walk(l):
        for a in l:
            if a.children:
                walk(a.children)
            else:
                acts.append(a)
    walk(ctl.GetRootActions())
    for a in acts:
        o = a.outputs[0] if len(a.outputs) else rd.ResourceId.Null()
        if o == rd.ResourceId.Null() or o not in texs:
            continue
        t = texs[o]
        ctl.SetFrameEvent(a.eventId, True)
        vals = []
        for r in rows:
            if r >= t.height or x >= t.width:
                continue
            p = ctl.PickPixel(o, x, r, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
            vals.append('%d:%s' % (r, ','.join('%.3f' % v for v in p.floatValue[:3])))
        if vals:
            w(a.eventId, '%s %dx%d %s' % (o, t.width, t.height, t.format.Name()), a.customName or a.GetName(ctl.GetStructuredFile())[:40], '|', ' '.join(vals))
    ctl.Shutdown(); cap.Shutdown()
except Exception:
    import traceback; log.write(traceback.format_exc())
log.close(); os._exit(0)
