"""Rank the floats yawscan.py tracked (DIR/track.npz) by the moves of tests/input/yaw_scan.txt, with no assumption
that a stick move turns the camera in proportion (the console's stick has a response curve).
yawfit.py DIR
yaw:   A->B, C->D, F->G, H->I, I->J still; B->C and D->E one sign (D->E the bigger), E->F and G->H the other; H ~ A.
pitch: A->B moves, F->G the other way, H->I as A->B; the yaw steps (B->C, D->E, E->F, G->H) still."""
import sys, os
import numpy as np
d = np.load(os.path.join(sys.argv[1], 'track.npz'))
A, V = d['addrs'], d['values'].astype(np.float64)
D = np.diff(V, axis=0)  # AB BC CD DE EF FG GH HI IJ
ok = np.all(np.isfinite(V), axis=0) & np.all(np.abs(V) < 1e5, axis=0)
mag = np.abs(D).max(0) + 1e-9
def still(steps, tol=0.03):
    return np.all(np.abs(D[steps]) < tol * mag, axis=0)
s = np.sign(D[3])
yaw = ok & still([0, 2, 5, 7, 8]) & (np.sign(D[1]) == s) & (np.sign(D[4]) == -s) & (np.sign(D[6]) == -s) & \
      (np.abs(D[3]) > np.abs(D[1])) & (np.abs(V[7] - V[0]) < 0.1 * mag) & (np.abs(D[3]) > 0.05)
p = np.sign(D[0])
pitch = ok & still([1, 3, 4, 6, 2, 8]) & (np.abs(D[0]) > 0.02) & (np.sign(D[5]) == -p) & (np.sign(D[7]) == p)
for name, m in (('yaw', yaw), ('pitch', pitch)):
    idx = np.nonzero(m)[0]
    print(f'{name}: {len(idx)}')
    for i in idx[:80]:
        print(f'  {int(A[i]):08X} ' + ' '.join(f'{x:9.4f}' for x in V[:, i]))
