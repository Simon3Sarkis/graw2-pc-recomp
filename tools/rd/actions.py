# Run inside qrenderdoc. RD_IN, RD_OUT, RD_FROM, RD_TO, RD_MATCH (substring list, comma): the actions in that event
# range whose name contains one of the substrings, with their output targets.
import os
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; a0 = int(os.environ['RD_FROM']); a1 = int(os.environ['RD_TO'])
match = os.environ.get('RD_MATCH', 'Dispatch,Copy').split(',')
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
def walk(acts):
    for a in acts:
        if a.children: walk(a.children)
        if a0 <= a.eventId <= a1 and any(m in a.customName or m in str(a.flags) for m in match):
            w(a.eventId, a.customName, 'outs', [int(o) for o in a.outputs if int(o)], 'copy', int(a.copySource), '->', int(a.copyDestination))
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    walk(ctl.GetRootActions())
    ctl.Shutdown(); cap.Shutdown()
except Exception as e:
    w('ERROR', repr(e))
log.close()
import sys; sys.exit(0)
