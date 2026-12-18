# Run inside qrenderdoc. RD_IN, RD_OUT, RD_ROWS: at the end of the frame, the row means of every 3840x2160 texture
# (R32 float or 8/10-bit RGBA) for those rows - to find the tile-end rows in resolved screen-sized textures.
import os, struct
import renderdoc as rd
inp = os.environ['RD_IN']; out = os.environ['RD_OUT']; rows = [int(r) for r in os.environ['RD_ROWS'].split(',')]
log = open(out, 'w')
def w(*a): log.write(' '.join(str(v) for v in a) + '\n'); log.flush()
try:
    cap = rd.OpenCaptureFile(); cap.OpenFile(inp, '', None)
    st, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    if ctl is None: raise RuntimeError('OpenCapture: %s' % st)
    last = ctl.GetRootActions()[-1].eventId
    ctl.SetFrameEvent(last, True)
    for t in ctl.GetTextures():
        if t.width != 3840 or t.height != 2160 or t.msSamp > 1: continue
        fmt = t.format.Name()
        d = ctl.GetTextureData(t.resourceId, rd.Subresource(0, 0, 0)); W = t.width
        if len(d) != W * t.height * 4: continue
        line = []
        for r in rows:
            row = d[r * W * 4:(r + 1) * W * 4]
            if fmt.startswith('R32'):
                v = struct.unpack('<%df' % W, row); line.append('%.6f' % (sum(v) / W))
            elif 'R10G10B10A2' in fmt:
                s = 0
                for (p,) in struct.iter_unpack('<I', row): s += (p & 1023) + ((p >> 10) & 1023) + ((p >> 20) & 1023)
                line.append('%.2f' % (s / (3.0 * W)))
            else:
                line.append('%.2f' % ((sum(row[0::4]) + sum(row[1::4]) + sum(row[2::4])) / (3.0 * W)))
        w(int(t.resourceId), fmt, ' '.join(line))
    ctl.Shutdown(); cap.Shutdown()
except Exception as e:
    w('ERROR', repr(e))
log.close()
import sys; sys.exit(0)
