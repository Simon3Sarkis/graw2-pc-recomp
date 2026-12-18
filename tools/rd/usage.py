# Run inside qrenderdoc. RD_IN, RD_OUT, RD_IDS (comma list of numeric resource ids): every event that uses each
# resource and how (ResourceUsage), with the action's name; plus each texture's / buffer's size.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']
ids = [s.strip() for s in os.environ['RD_IDS'].split(',')]
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None:
        raise RuntimeError('OpenCapture: %s' % st)
    names = {}
    def walk(l):
        for a in l:
            names[a.eventId] = a.GetName(ctl.GetStructuredFile())
            if a.children:
                walk(a.children)
    walk(ctl.GetRootActions())
    res = {}
    for t in ctl.GetTextures():
        res[str(int(t.resourceId))] = (t.resourceId, 'tex %dx%d fmt %s samples %d' % (t.width, t.height, t.format.Name(), t.msSamp))
    for b in ctl.GetBuffers():
        res[str(int(b.resourceId))] = (b.resourceId, 'buffer %d bytes' % b.length)
    for i in ids:
        if i not in res:
            w('resource', i, 'not found'); continue
        rid, desc = res[i]
        w('== resource', i, desc)
        for u in ctl.GetUsage(rid):
            w('  ev', u.eventId, str(u.usage).replace('ResourceUsage.', ''), names.get(u.eventId, '?')[:90])
    ctl.Shutdown(); cap.Shutdown()
except Exception as e:
    w('ERROR', repr(e))
log.close()
import sys; sys.exit(0)
