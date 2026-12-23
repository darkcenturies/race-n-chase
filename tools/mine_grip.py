"""One physical palm/rim contract for the authored IFP and native attachment."""
import numpy as np

ARMS = {'Supperarml', 'Slowerarml', 'SLhand', 'Supperarmr', 'Slowerarmr', 'SRhand'}
PALMS = np.array([[.080, .037, .024], [.080, .037, -.024]])
RIMS = np.array([[0., .216, -.075], [0., -.216, -.075]])
# Hands point forward; the mine's raised face and fuse point up.
WRIST = np.array([[0., 0., 1.], [1., 0., 0.], [0., 1., 0.]])
MINE = np.array([[0., 1., 0.], [-1., 0., 0.], [0., 0., 1.]])
OFFSET = np.eye(4)
OFFSET[:3, :3] = WRIST.T @ MINE
OFFSET[:3, 3] = PALMS[0] - OFFSET[:3, :3] @ RIMS[0]


def native_header():
    def vector(values):
        return 'CVector(' + ', '.join(f'{v:.6f}f' for v in values) + ')'
    lines = ['#pragma once', '// Generated from tools/mine_grip.py; also used to author the IFP.',
             'inline void Gta2kMineHandOffset(CMatrix& offset) {', '    offset.SetUnity();']
    for index, axis in enumerate(('Right', 'Forward', 'Up', 'Position')):
        lines.append(f'    offset.Get{axis}() = {vector(OFFSET[:3, index])};')
    return '\n'.join(lines + ['}', ''])
