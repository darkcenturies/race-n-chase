"""Route the common rigid-body equations in a disposable source tree to Motion.cpp."""
from pathlib import Path


# Keep the C++ object layout, flags and matrix access local. Passing the three
# components explicitly also works when a native vector has extra alignment.
_BRIDGE = """\
static inline RncMotionVector motionRead(const CVector& v)
{
    RncMotionVector result = {v.x, v.y, v.z};
    return result;
}

static inline void motionWrite(CVector& v, RncMotionVector result)
{
    v.x = result.x;
    v.y = result.y;
    v.z = result.z;
}

static inline void motionMove(CVector& position, const CVector& speed, float dt)
{
    RncMotionVector p = motionRead(position);
    RncMotionIntegrate(&p, motionRead(speed), dt);
    motionWrite(position, p);
}

static inline CVector motionTurn(CVector& right, CVector& forward, CVector& up,
                                 const CVector& spin, float dt)
{
    RncMotionVector r = motionRead(right), f = motionRead(forward), u = motionRead(up), delta;
    RncMotionRotate(&r, &f, &u, motionRead(spin), dt, &delta);
    motionWrite(right, r);
    motionWrite(forward, f);
    motionWrite(up, u);
    return CVector(delta.x, delta.y, delta.z);
}

static inline void motionPush(CVector& target, const CVector& force, float mass)
{
    RncMotionVector speed = motionRead(target);
    RncMotionImpulse(&speed, motionRead(force), mass);
    motionWrite(target, speed);
}

static inline void motionTwist(CVector& target, const CVector& force, const CVector& point,
                               const CVector& centre, float inertia)
{
    RncMotionVector speed = motionRead(target);
    RncMotionTorque(&speed, motionRead(force), motionRead(point), motionRead(centre), inertia);
    motionWrite(target, speed);
}

static inline CVector motionPoint(const CVector& speed, const CVector& spin, const CVector& slide,
                                  const CVector& twist, const CVector& radius, int angularFirst)
{
    RncMotionVector v;
    RncMotionPointSpeed(&v, motionRead(speed), motionRead(spin), motionRead(slide),
                        motionRead(twist), motionRead(radius), angularFirst);
    return CVector(v.x, v.y, v.z);
}

static inline void motionFriction(CVector& speed, CVector& spin, CVector& slide, CVector& twist)
{
    RncMotionVector v = motionRead(speed), w = motionRead(spin);
    RncMotionVector dv = motionRead(slide), dw = motionRead(twist);
    RncMotionFriction(&v, &w, &dv, &dw);
    motionWrite(speed, v);
    motionWrite(spin, w);
    motionWrite(slide, dv);
    motionWrite(twist, dw);
}

"""


def _once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise ValueError(f"Unexpected Physical.cpp: expected one {old!r}")
    return text.replace(old, new)


def _classic(text: str, indent: str) -> str:
    text = _once(text, "GetMatrix().Translate(m_vecMoveSpeed * CTimer::GetTimeStep());",
                 "motionMove(GetMatrix().GetPosition(), m_vecMoveSpeed, CTimer::GetTimeStep());")
    rotation = ("\n" + indent).join([
        "CVector turnvec = m_vecTurnSpeed*CTimer::GetTimeStep();",
        "GetRight() += CrossProduct(turnvec, GetRight());",
        "GetForward() += CrossProduct(turnvec, GetForward());",
        "GetUp() += CrossProduct(turnvec, GetUp());",
    ])
    text = _once(text, rotation,
                 "motionTurn(GetRight(), GetForward(), GetUp(), m_vecTurnSpeed, CTimer::GetTimeStep());")
    for suffix in ("Speed", "Friction"):
        text = _once(text, f"m_vecMove{suffix} += CVector(jx, jy, jz)*(1.0f/m_fMass);",
                     f"motionPush(m_vecMove{suffix}, CVector(jx, jy, jz), m_fMass);")
        text = _once(text,
                     "CVector turnimpulse = CrossProduct(CVector(px, py, pz)-com, CVector(jx, jy, jz));\n"
                     f"\tm_vecTurn{suffix} += turnimpulse*(1.0f/m_fTurnMass);",
                     f"motionTwist(m_vecTurn{suffix}, CVector(jx, jy, jz), CVector(px, py, pz), com, m_fTurnMass);")
    return _once(text, "return m_vecMoveSpeed + m_vecMoveFriction + CrossProduct(m_vecTurnFriction + m_vecTurnSpeed, r);",
                 "return motionPoint(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction, r, 0);")


def _extended(text: str) -> str:
    text = _once(text, """\
        GetMatrix().tx += m_vecMoveSpeed.x * CTimer::GetTimeStep();
        GetMatrix().ty += m_vecMoveSpeed.y * CTimer::GetTimeStep();
        GetMatrix().tz += m_vecMoveSpeed.z * CTimer::GetTimeStep();""",
                 "        motionMove(GetMatrix().GetTranslate(), m_vecMoveSpeed, CTimer::GetTimeStep());")
    # Keep pivot correction after the basis update, using the same angular step.
    start = text.index("        CVector vecTurnSpeed = m_vecTurnSpeed * CTimer::GetTimeStep();")
    end = text.index("        GetMatrix().zz += vec.z;", start) + len("        GetMatrix().zz += vec.z;")
    text = text[:start] + """\
        const CVector vecTurnSpeed = motionTurn(GetMatrix().GetRight(), GetMatrix().GetForward(),
                                                 GetMatrix().GetUp(), m_vecTurnSpeed, CTimer::GetTimeStep());""" + text[end:]
    text = _once(text, "vec = CrossProduct(vecTurnSpeed, Multiply3x3(GetMatrix(), -m_vecCOM));",
                 "CVector vec = CrossProduct(vecTurnSpeed, Multiply3x3(GetMatrix(), -m_vecCOM));")
    for suffix in ("Speed", "Friction"):
        for combined in (False, True):
            force = "vecTempForce" if combined else "vecForce"
            inertia = "fTurnMass" if combined or suffix == "Friction" else "m_fTurnMass"
            pad = "        " if combined else "    "
            text = _once(text, f"\n{pad}{force} /= m_fMass;\n{pad}m_vecMove{suffix} += {force};",
                         f"\n{pad}motionPush(m_vecMove{suffix}, {force}, m_fMass);")
            text = _once(text, f"\n{pad}vecForce = CrossProduct(vecOffset - vecCOM, vecForce) / {inertia};\n"
                         f"{pad}m_vecTurn{suffix} += vecForce;",
                         f"\n{pad}motionTwist(m_vecTurn{suffix}, vecForce, vecOffset, vecCOM, {inertia});")
    return _once(text,
                 "return CrossProduct(m_vecTurnSpeed + m_vecTurnFriction, vecOffset - vecCOM) + m_vecMoveSpeed + m_vecMoveFriction;",
                 "return motionPoint(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction, vecOffset - vecCOM, 1);")


def patch(key: str, root: Path) -> None:
    if key not in {"iii", "vc", "openlcs", "sa"}:
        raise ValueError(f"Unsupported motion source: {key}")
    extended = key == "sa"
    path = root / ("src/Game/Core/Physical.cpp" if extended else "src/entities/Physical.cpp")
    raw = path.read_bytes()
    text = raw.decode("latin1").replace("\r\n", "\n")
    if '#include "Motion.h"' in text:
        if _BRIDGE not in text:
            raise ValueError("Incomplete motion bridge")
        return
    text = _once(text, '#include "Physical.h"', '#include "Physical.h"\n#include "Motion.h"')
    anchor = "void CPhysical::ApplyMoveForce(CVector vecForce)" if extended else "CVector\nCPhysical::GetSpeed(const CVector &r)"
    text = _once(text, anchor, _BRIDGE + anchor)
    text = _extended(text) if extended else _classic(text, "\t" if key == "iii" else "\t\t")
    gravity = "PHYSICAL_GRAVITY" if extended else "GRAVITY"
    acceleration = f"CTimer::GetTimeStep() * {gravity}" if extended else f"{gravity} * CTimer::GetTimeStep()"
    text = _once(text, f"m_vecMoveSpeed.z -= {acceleration};",
                 f"m_vecMoveSpeed.z = RncMotionGravity(m_vecMoveSpeed.z, {gravity}, CTimer::GetTimeStep());")
    friction = ("\n" + ("    " if extended else "\t")).join([
        "m_vecMoveSpeed += m_vecMoveFriction;",
        "m_vecTurnSpeed += m_vecTurnFriction;",
        "m_vecMoveFriction = CVector(0.0f, 0.0f, 0.0f);",
        "m_vecTurnFriction = CVector(0.0f, 0.0f, 0.0f);",
    ])
    text = _once(text, friction,
                 "motionFriction(m_vecMoveSpeed, m_vecTurnSpeed, m_vecMoveFriction, m_vecTurnFriction);")
    path.write_bytes(text.replace("\n", "\r\n" if b"\r\n" in raw else "\n").encode("latin1"))
