// Included by Cam.cpp. Only the player's active camera advances these values.
namespace MilsimView {
static float aim, lean;

static bool LeanKey(char key)
{
	return CPad::GetPad(0)->GetChar(key);
}

static bool Aiming(CPlayerPed *ped)
{
	if (!ped || ped->bInVehicle || !ped->IsPedInControl() ||
	    ped->m_nMoveState == PEDMOVE_SPRINT || !CPad::GetPad(0)->GetTarget() ||
	    ped->GetWeapon()->m_eWeaponState == WEAPONSTATE_RELOADING)
		return false;
	const int weapon = Re3AlphaWeaponIconBase(ped->GetWeapon()->m_eWeaponType);
	return weapon >= WEAPONTYPE_COLT45 && weapon <= WEAPONTYPE_SNIPERRIFLE;
}

// Approach the target exponentially so the same amount of game time gives
// the same sight picture at 30, 60 or 120 rendered frames per second.
static void Step(CPlayerPed *ped, bool reset)
{
	if (reset || !ped || CPad::GetPad(0)->ArePlayerControlsDisabled()) {
		aim = lean = 0.0f;
		if (!ped || CPad::GetPad(0)->ArePlayerControlsDisabled())
			return;
	}
	const bool aiming = Aiming(ped);
	const float target = aiming ? 1.0f : 0.0f;
	const float side = aiming ? float(LeanKey('E')) - float(LeanKey('Q')) : 0.0f;
	const float dt = CTimer::GetTimeStepInSeconds();
	aim += (target - aim) * (1.0f - Pow(0.05f, dt / 0.16f));
	lean += (side - lean) * (1.0f - Pow(0.05f, dt / 0.20f));
	if (Abs(lean) < 0.001f) lean = 0.0f;
	if (Abs(aim - target) < 0.001f) aim = target;
}

static void Apply(CPlayerPed *ped, CVector& source, CVector& front, CVector& up)
{
	if (!aim && !lean) return;
	CVector right = CrossProduct(front, up);
	if (aim > 0.001f) {
		const float fatigue = 1.0f - Clamp(ped->m_fCurrentStamina / Max(1.0f, ped->m_fMaxStamina), 0.0f, 1.0f);
		const float amplitude = aim * (RncMilsimCrouched() ? 0.6f : 1.0f) * DEGTORAD(0.055f + 0.20f * fatigue);
		const float t = float(CTimer::GetTimeInMilliseconds()) * 0.001f;
		// Perturb the actual sight line without feeding sway back into mouse input.
		front += amplitude * (Sin(t * 2.45f) * up + 0.65f * Sin(t * 1.8f) * right);
		front.Normalise();
		right = CrossProduct(front, up);
		right.Normalise();
		up = CrossProduct(right, front);
	}
	if (!lean) return;
	const CVector limit = source + (lean < 0.0f ? -0.27f : 0.27f) * right - 0.035f * up;
	const CVector eye = source + Abs(lean) * (limit - source);
	// Test the whole lateral path as well as near-plane clearance. Never
	// carry a blocked displacement across frames or through a thin wall.
	if (!CWorld::GetIsLineOfSightClear(source, limit, true, true, false, true, true, false) ||
	    CWorld::TestSphereAgainstWorld(eye, 0.09f, ped, true, true, false, true, true, false)) {
		return;
	}
	source = eye;
	const float roll = DEGTORAD(7.0f) * lean;
	up = Cos(roll) * up + Sin(roll) * right;
}
}

float RncMilsimAimBlend()
{
	return RncMilsimEnabled() && TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON
		? MilsimView::aim : 0.0f;
}

bool RncMilsimLeanHeld()
{
	// Q/E remain weapon-cycle keys outside aimed view.
	const int mode = TheCamera.Cams[TheCamera.ActiveCam].Mode;
	return RncMilsimEnabled() && (mode == CCam::MODE_REAL_1ST_PERSON || mode == CCam::MODE_SNIPER) &&
		CPad::GetPad(0)->GetTarget() && (MilsimView::LeanKey('Q') || MilsimView::LeanKey('E'));
}
