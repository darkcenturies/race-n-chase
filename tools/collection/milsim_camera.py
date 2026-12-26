"""Bind the opt-in camera to Extended's first-person mode and native aim IK."""
from pathlib import Path

from tools.collection.prepare_re3 import replace_once


def _write(path, code):
    newline = "\r\n" if b"\r\n" in path.read_bytes() else "\n"
    path.write_text('#include "RncMilsim.h"\n#include "RncMilsimCamera.h"\n' + code,
                    encoding="latin-1", newline=newline)


def _control(path):
    code = path.read_text("latin-1")
    # Use the stock mode selector with temporary zoom values. Existing saves
    # retain their third-person preferences when the mod is disabled.
    code = replace_once(code, "\tCamControl();", """\tconst bool lockView = RncMilsimEnabled() && m_bLookingAtPlayer &&
		WhoIsInControlOfTheCamera == CAMCONTROL_GAME && !m_WideScreenOn &&
		!CReplay::IsPlayingBack() && !CCutsceneMgr::IsCutsceneProcessing() &&
		PLAYER && PLAYER->m_rwObject && PLAYER->m_pFrames[PED_HEAD] &&
		!PLAYER->DyingOrDead() && PLAYER->GetPedState() != PED_ARRESTED &&
		(Cams[ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON || !CPad::GetPad(0)->ArePlayerControlsDisabled()) &&
		(pTargetEntity == PLAYER || (pTargetEntity && pTargetEntity->IsVehicle() &&
		 !((CVehicle*)pTargetEntity)->IsTrain() && ((CVehicle*)pTargetEntity)->pDriver == PLAYER));
	const auto savedPedZoom = PedZoomIndicator;
	const auto savedCarZoom = CarZoomIndicator;
	if (lockView) {
		PedZoomIndicator = CarZoomIndicator = CAM_ZOOM_REAL_1ST_PERSON;
		m_bCycleCamModeUp = m_bCycleCamModeDown = false;
		if (m_bRestoreByJumpCut && (m_iModeToGoTo == CCam::MODE_FOLLOWPED ||
		    m_iModeToGoTo == CCam::MODE_CAM_ON_A_STRING))
			m_iModeToGoTo = CCam::MODE_REAL_1ST_PERSON;
	}
	CamControl();
	if (lockView) {
		PedZoomIndicator = savedPedZoom;
		CarZoomIndicator = savedCarZoom;
	}""")
    code = replace_once(code,
        "if(CPad::GetPad(0)->CycleCameraModeDownJustDown() && !CReplay::IsPlayingBack() &&",
        "if(!RncMilsimEnabled() && CPad::GetPad(0)->CycleCameraModeDownJustDown() && !CReplay::IsPlayingBack() &&")
    code = replace_once(code, "(CollectionFeatures::IiiBeta() ? CAM_ZOOM_TOPDOWN : CAM_ZOOM_REAL_1ST_PERSON)",
                        "(CollectionFeatures::IiiBeta() && !RncMilsimEnabled() ? CAM_ZOOM_TOPDOWN : CAM_ZOOM_REAL_1ST_PERSON)")
    code = replace_once(code, "if(m_bLookingAtPlayer && pTargetEntity->IsPed() && !m_WideScreenOn && !Cams[0].Using3rdPersonMouseCam()",
        "if(!RncMilsimEnabled() && m_bLookingAtPlayer && pTargetEntity->IsPed() && !m_WideScreenOn && !Cams[0].Using3rdPersonMouseCam()")
    # The original always re-enters first person and resets the camera,
    # including recoil and reference registration, on every rendered frame.
    code = replace_once(code, "&& ReqMode != Cams[ActiveCam].Mode || ReqMode == CCam::MODE_REAL_1ST_PERSON){",
        "&& ReqMode != Cams[ActiveCam].Mode ||\n\t\t   (ReqMode == CCam::MODE_REAL_1ST_PERSON && (cameraChanged || !RncMilsimEnabled()))){")
    code = replace_once(code, "float rot = Asin(clampedFrontZ);",
        """float rot = Asin(clampedFrontZ);
	if (RncMilsimEnabled() && Cams[ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON)
		return -rot;""")
    _write(path, code)


def _camera(path):
    code = path.read_text("latin-1")
    code = replace_once(code, 'void\nCCam::Process_Rocket(',
        '#include "AlphaWeaponHost.h"\n#include "RncMilsimAnimations.h"\n#include "RncMilsimCamera.inc"\n\nvoid\nCCam::Process_Rocket(')
    # Enter the scope without throwing away the player's vertical aim.
    for name in ("Rocket", "Sniper"):
        start = code.index(f"CCam::Process_{name}(")
        end = code.index("\nvoid\nCCam::", start)
        part = code[start:end]
        part = replace_once(part, "Alpha = 0.0f;\n\t\tm_fInitialPlayerOrientation",
            """Alpha = RncMilsimEnabled() ? Asin(Clamp(Front.z, -1.0f, 1.0f)) : 0.0f;
		m_fInitialPlayerOrientation""")
        if name == "Sniper":
            part = replace_once(part, "\tGetVectorsReadyForRW();",
                """\tGetVectorsReadyForRW();
	if (RncMilsimEnabled() && CamTargetEntity == FindPlayerPed()) {
		MilsimView::Step(FindPlayerPed(), false);
		MilsimView::Apply(FindPlayerPed(), Source, Front, Up);
	}""")
        code = code[:start] + part + code[end:]

    start = code.index("CCam::Process_Real_1st_Person(")
    end = code.index("void CCam::LimitAngleBeta", start)
    part = code[start:end]
    part = replace_once(part, "if (!ped || !ped->GetClump())",
                        "if (!ped || !ped->m_rwObject || !ped->m_pFrames[PED_HEAD])")
    part = replace_once(part, "FOV = FrontEndMenuManager.m_PrefsFOV_FP;", """FOV = FrontEndMenuManager.m_PrefsFOV_FP;
	const bool milsim = RncMilsimEnabled() && ped == FindPlayerPed() &&
		this == &TheCamera.Cams[TheCamera.ActiveCam];
	if (milsim) {
		static bool driving;
		if (driving != (vehicle != nullptr)) ResetStatics = true;
		driving = vehicle != nullptr;
		MilsimView::Step(vehicle ? nullptr : ped, ResetStatics);
		if (ResetStatics) {
			Beta = vehicle ? -HALFPI : ped->m_fRotationCur - HALFPI;
			Alpha = !vehicle && TheCamera.m_bUseTransitionBeta ? Asin(Clamp(Front.z, -1.0f, 1.0f)) : 0.0f;
			stepsLeftToChangeBetaByInput = vehicle ? 35.0f : 0.0f;
			m_bFixed1stPersonCamInVeh = false;
		}
		FOV += (55.0f - FOV) * MilsimView::aim;
	}""")
    # Unlike logical pad state, these deltas are consumed once per render.
    for axis in "XY":
        part = replace_once(part, f"float Mouse{axis} = CPad::GetPad(0)->GetMouse{axis}();",
            f"float Mouse{axis} = milsim ? CPad::GetPad(0)->GetMouse{axis}ThisFrame() : CPad::GetPad(0)->GetMouse{axis}();")
    part = replace_once(part, "LookLeftRight = -2.5f*MouseX;", "LookLeftRight = (milsim ? m_fMultiHori : -2.5f) * MouseX;")
    part = replace_once(part, "LookUpDown = 4.0f*MouseY;", "LookUpDown = (milsim ? m_fMultiVert : 4.0f) * MouseY;")
    part = replace_once(part, "float Heading = Front.Heading();",
        "float Heading = milsim ? CGeneral::LimitRadianAngle(Beta + HALFPI) : Front.Heading();")
    part = replace_once(part, "Source += 0.12f * TheCamera.GetUp();",
        """if (milsim && !vehicle) {
		// Track the animated head without inheriting the last frame's camera roll.
		Source.z += 0.10f;
		Source += 0.06f * ped->GetForward();
	} else
		Source += 0.12f * TheCamera.GetUp();""")
    part = replace_once(part, "\t\tfloat waterLevel;",
        """\t\tif (milsim && !cinematicAction)
			MilsimView::Apply(ped, Source, Front, Up);
		float waterLevel;""")
    _write(path, code[:start] + part + code[end:])


def _player(path):
    code = path.read_text("latin-1")
    code = replace_once(code, "if (!CollectionFeatures::IiiBeta()) return false;",
                        "if (RncMilsimEnabled() || !CollectionFeatures::IiiBeta()) return false;")
    code = replace_once(code, "#ifdef EX_AIMING // Aiming\n\t\tif (!CollectionFeatures::IiiBeta()) {",
        "#ifdef EX_AIMING // Aiming\n\t\tif (RncMilsimEnabled() || !CollectionFeatures::IiiBeta()) {")
    code = replace_once(code, "#ifdef EX_CONTROL // Autoaim\n\tif (!FrontEndMenuManager.m_PrefsAutoaim)",
        """#ifdef EX_CONTROL // Autoaim
	if (RncMilsimEnabled() && TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_REAL_1ST_PERSON &&
	    weaponInfo->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT) {
		if (m_pPointGunAt) ClearWeaponTarget();
		m_bHasLockOnTarget = false;
		m_fFPSMoveHeading = TheCamera.Find3rdPersonQuickAimPitch();
		return;
	}
	if (!FrontEndMenuManager.m_PrefsAutoaim)""")
    code = replace_once(code, "\tif (CDarkel::FrenzyOnGoing())\n\t\tgoto switchDetectDone;",
        "\tif (CDarkel::FrenzyOnGoing() || RncMilsimLeanHeld())\n\t\tgoto switchDetectDone;")
    _write(path, code)


def _hud(path):
    code = path.read_text("latin-1")
    code = replace_once(code, "\t\tif ( DrawCrossHair ", """\t\tif (RncMilsimEnabled() && Mode == CCam::MODE_REAL_1ST_PERSON && !FindPlayerPed()->bInVehicle) {
			DrawCrossHairPC = false;
			const int gun = Re3AlphaWeaponIconBase(WeaponType);
			if (gun >= WEAPONTYPE_COLT45 && gun <= WEAPONTYPE_M16 &&
			    FindPlayerPed()->IsPedInControl() && !CPad::GetPad(0)->ArePlayerControlsDisabled() &&
			    FindPlayerPed()->m_nMoveState != PEDMOVE_SPRINT &&
			    FindPlayerPed()->GetWeapon()->m_eWeaponState != WEAPONSTATE_RELOADING) {
				// The engine's off-centre third-person crosshair misses the optics axis.
				const float x = SCREEN_WIDTH * 0.5f, y = SCREEN_HEIGHT * 0.5f;
				const float radius = Max(1.0f, SCREEN_HEIGHT * (0.002f - 0.001f * RncMilsimAimBlend()));
				const float edge = radius + 1.0f;
				CSprite2d::DrawRect(CRect(x-edge, y-edge, x+edge, y+edge), CRGBA(0,0,0,170));
				CSprite2d::DrawRect(CRect(x-radius, y-radius, x+radius, y+radius), CRGBA(255,255,255,235));
			}
		}

		if ( DrawCrossHair """)
    _write(path, code)


def apply(engine: Path):
    src = engine / "src"
    for name in ("RncMilsimCamera.h", "RncMilsimCamera.inc"):
        (src / "core" / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    _control(src / "core/Camera.cpp")
    _camera(src / "core/Cam.cpp")
    _player(src / "peds/PlayerPed.cpp")
    _hud(src / "renderer/Hud.cpp")
