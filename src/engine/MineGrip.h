#pragma once
// Generated from tools/mine_grip.py; also used to author the IFP.
inline void Gta2kMineHandOffset(CMatrix& offset) {
    offset.SetUnity();
    offset.GetRight() = CVector(-1.000000f, 0.000000f, 0.000000f);
    offset.GetForward() = CVector(0.000000f, 0.000000f, 1.000000f);
    offset.GetUp() = CVector(0.000000f, 1.000000f, 0.000000f);
    offset.GetPosition() = CVector(0.080000f, 0.112000f, -0.192000f);
}
