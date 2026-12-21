/**
*  yrpp-spawner
*
*  Copyright(C) 2022-present CnCNet
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program.If not, see <http://www.gnu.org/licenses/>.
*/

// Multiplayer desync fixes for missing CellClass::RecalcAttributes calls.
//
// CellClass::RecalcAttributes derives LandType/Passability from
// a cell's iso tile and overlay. Several game code paths clear overlays
// (crates, flags, veinholes, bridges) without calling RecalcAttributes,
// leaving LandType stale. This diverges between players when an aircraft
// passes over the cell(s) which later leads to pathfinding differences.

#include <Utilities/Macro.h>
#include <Utilities/Debug.h>
#include <CellClass.h>
#include <EventClass.h>
#include <FootClass.h>
#include <MapClass.h>
#include <TechnoClass.h>

#include <intrin.h>

// CellClass::RecalcAttributes takes a cell level; -1 means "recalc but keep the
// current level unchanged" (see CellClass.h).
static constexpr int KeepCellLevel = -1;

// CellClass::OverlayTypeIndex sentinel meaning "no overlay present on this cell".
static constexpr int NoOverlay = -1;

// ============================================================
// Aircraft shadow desync fix
// ============================================================
// AircraftClass::Draw_It temporarily calls Set_Height(0) before drawing the
// shadow, which triggers MapClass::Place_Down and Pick_Up, which call
// RecalcAttributes. This only runs for players who can see the aircraft,
// causing LandType to diverge based on fog-of-war state.
// Fix: no-op all three Set_Height calls during shadow drawing.
// 0x5F4300 = ObjectClass::Record_The_Kill_House (empty body, safe NOP target).
DEFINE_JUMP(CALL6, 0x4147D5, 0x5F4300); // Set_Height bridge path
DEFINE_JUMP(CALL6, 0x4147F3, 0x5F4300); // Set_Height non-bridge path
DEFINE_JUMP(CALL6, 0x4148AB, 0x5F4300); // Set_Height restore

// ============================================================
// Crate removal RecalcAttributes
// ============================================================

// Single-player crate removal path.
DEFINE_HOOK(0x4A1BEF, CrateClass_Get_Crate_RecalcAttributes, 0x6)
{
	GET(CellClass*, pCell, EBX);
	pCell->RecalcAttributes(KeepCellLevel);
	return 0;
}

// Multiplayer crate removal path.
DEFINE_HOOK(0x56C1DA, MapClass_Remove_Crate_RecalcAttributes, 0x6)
{
	GET(CellClass*, pCell, EBX);
	pCell->RecalcAttributes(KeepCellLevel);
	return 0;
}

// ============================================================
// Flag removal RecalcAttributes
// ============================================================

// HouseClass::Flag_Remove: clears the flag home cell overlay without RecalcAttributes.
// Unused, but kept for correctness should such a mode be used.
DEFINE_HOOK(0x4FBF3C, HouseClass_Flag_Remove_RecalcAttributes, 0x5)
{
	GET(CellClass*, pCell, EAX);
	pCell->RecalcAttributes(KeepCellLevel);
	return 0;
}

// ============================================================
// Veinhole constructor RecalcAttributes
// ============================================================

// VeinholeMonsterClass constructor directly writes SlopeIndex, IsoTileTypeIndex,
// Height, and Level for a 3x3 cell grid without calling RecalcAttributes.
// Hook after the last per-cell write (Level) each iteration to fix all 9 cells.
DEFINE_HOOK(0x74C775, VeinholeMonster_Constructor_RecalcAttributes, 0x6)
{
	GET(CellClass*, pCell, EAX);
	pCell->Level = (char)R->DL(); // write Level-1 before RecalcAttributes
	pCell->RecalcAttributes(KeepCellLevel);
	MapClass::Instance.ResetZones(pCell->MapCoords);
	MapClass::Instance.RecalculateSubZones(pCell->MapCoords);
	return 0x74C77B;
}

// ============================================================
// Bridge RecalcAttributes helpers
// ============================================================

// Called when a bridge section overlay is fully removed (OverlayTypeIndex = -1).
static void BridgeCellDestroyed(CellClass* pCell)
{
	pCell->RecalcAttributes(KeepCellLevel);
	MapClass::Instance.ResetZones(pCell->MapCoords);
	MapClass::Instance.RecalculateSubZones(pCell->MapCoords);
}

// Called when a bridge cell's damage state changes (OverlayData only, overlay
// type index still valid).
static void BridgeCellDamaged(CellClass* pCell)
{
	pCell->RecalcAttributes(KeepCellLevel);
	MapClass::Instance.RecalculateZones(pCell->MapCoords);
	MapClass::Instance.RecalculateSubZones(pCell->MapCoords);
}

// ============================================================
// Bridge hooks - Group A: ESI = CellClass*, OverlayTypeIndex = -1 (7 bytes)
// ============================================================

DEFINE_HOOK(0x56EFF2, MapBridge_56EF50_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x56EFF9;
}

DEFINE_HOOK(0x56F392, MapBridge_56F2F0_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x56F399;
}

DEFINE_HOOK(0x56F956, MapBridge_Destroy_56F8B0_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x56F95D;
}

DEFINE_HOOK(0x56FD26, MapBridge_56FCC0_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x56FD2D;
}

DEFINE_HOOK(0x5721C2, MapBridge_572100_RecalcCell_A, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x5721C9;
}

DEFINE_HOOK(0x5724E2, MapBridge_572480_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x5724E9;
}

DEFINE_HOOK(0x572882, MapBridge_572820_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x572889;
}

DEFINE_HOOK(0x572E46, MapBridge_572DE0_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x572E4D;
}

DEFINE_HOOK(0x573216, MapBridge_5731B0_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x57321D;
}

DEFINE_HOOK(0x57779F, MapBridge_577740_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x5777A6;
}

DEFINE_HOOK(0x5778BB, MapBridge_577860_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x5778C2;
}

// ============================================================
// Bridge hooks - Group B: EAX = CellClass*, OverlayData change (7 bytes)
// ============================================================

DEFINE_HOOK(0x56F712, MapBridge_56F690_Damaged_EAX_F1, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x56F719;
}

DEFINE_HOOK(0x56F71B, MapBridge_56F690_Damaged_EAX_E1, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xE;
	BridgeCellDamaged(pCell);
	return 0x56F722;
}

DEFINE_HOOK(0x56F822, MapBridge_56F7A0_Damaged_EAX_F2, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x56F829;
}

DEFINE_HOOK(0x56F82B, MapBridge_56F7A0_Damaged_EAX_D2, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xD;
	BridgeCellDamaged(pCell);
	return 0x56F832;
}

DEFINE_HOOK(0x572C02, MapBridge_572BC0_Damaged_EAX_F3, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x572C09;
}

DEFINE_HOOK(0x572C0B, MapBridge_572BC0_Damaged_EAX_E3, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xE;
	BridgeCellDamaged(pCell);
	return 0x572C12;
}

DEFINE_HOOK(0x572D12, MapBridge_572CD0_Damaged_EAX_F4, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x572D19;
}

DEFINE_HOOK(0x572D1B, MapBridge_572CD0_Damaged_EAX_D4, 0x7)
{
	GET(CellClass*, pCell, EAX);
	pCell->OverlayData = 0xD;
	BridgeCellDamaged(pCell);
	return 0x572D22;
}

// ============================================================
// Bridge hooks - Group C: ESI = CellClass*, OverlayData change (7 bytes)
// ============================================================

DEFINE_HOOK(0x572101, MapBridge_572100_Damaged_ESI, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x572108;
}

DEFINE_HOOK(0x5777FC, MapBridge_577740_Damaged_ESI, 0x7)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayData = 0xF;
	BridgeCellDamaged(pCell);
	return 0x577803;
}

// ============================================================
// Bridge hooks - Group D: EBP = CellClass*, OverlayTypeIndex = -1 (7 bytes)
// ============================================================

// VeinholeMonsterClass area bridge cell clear (0x74CBEE).
DEFINE_HOOK(0x74CBEE, VeinholeArea_Bridge_RecalcCell, 0x7)
{
	GET(CellClass*, pCell, EBP);
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x74CBF5;
}

// ============================================================
// Bridge hooks - Group E: ESI = CellClass*, OverlayData + OverlayTypeIndex (10 bytes)
// ============================================================

DEFINE_HOOK(0x576721, MapBridge_576200_RecalcCell, 0xA)
{
	GET(CellClass*, pCell, ESI);
	pCell->OverlayData = 0;
	pCell->OverlayTypeIndex = NoOverlay;
	BridgeCellDestroyed(pCell);
	return 0x57672B;
}

// Fix a desync with invisible objects
// see 1) on https://modenc2.markjfox.net/Reconnection_Error
DEFINE_HOOK(0x70F1E3, TechnoClass_DrawBehind_InvisibleDesyncFix, 0x8)
{
	enum { CreateBehindAnim = 0x70F1EB, SkipBehindAnim = 0x70F659 };

	GET(VisualType, visual, EAX);
	GET(TechnoClass*, pThis, ESI);

	if (visual != VisualType::Normal) // original gate: only proceed when visually normal
		return SkipBehindAnim;

	if (pThis->GetTechnoType()->Invisible) // desync fix: owner-dependent VISUAL_NORMAL
		return SkipBehindAnim;

	return CreateBehindAnim;
}

// Fixes a desync caused by a check for shrouding at a specific cell
// Sets Session.MPGameMode->SkipCheatCheck() to true
// TODO: Remove when Phobos Release is greater than 0.4.0.2
// as that has a better fix for this.
DEFINE_PATCH(0x5C0E30, 0xB0, 0x01)

// ============================================================
// SSE FP-state (MXCSR) desync fix - renderer/GPU driver
// ============================================================
// On some machines the GPU driver corrupts the game thread's SSE control
// register (MXCSR). Confirmed with Intel D3D9-on-D3D12 UMD (igd9trinity32.dll):
// cnc-ddraw creates its D3D9 device synchronously on the game thread inside
// IDirectDraw::SetDisplayMode, and the driver's CreateDevice returns with
// MXCSR rounding control flipped from round-to-nearest (0x1F80) to
// round-toward-zero (0x7FA0).
//
// The vanilla game is pure x87 and immune, but everything compiled with SSE
// (this spawner, Phobos, Ares) then computes differently from every other
// player: '100%' parses as 0.99999994f instead of 1.0f, that lands in
// Ground.Cost -> movement speed -> desync as soon as a unit moves.
//
// Fixed:
//  1. right after SetDisplayMode returns - kills the observed corruption at
//     the source, before any INI parsing
//  2. at Spawner::StartGame
//  3. at the start of every logic frame - covers mid-game corruption

namespace FPStateGuard
{
	static constexpr unsigned int DangerMask = 0xE040;
	static constexpr unsigned int DefaultMxcsr = 0x1F80;

	void Repair(const char* pSite)
	{
		const unsigned int mxcsr = _mm_getcsr();
		if ((mxcsr & DangerMask) == 0)
			return;

		_mm_setcsr(DefaultMxcsr);

		static int logged = 0;
		if (logged < 10)
		{
			++logged;
			Debug::Log("Repaired corrupted SSE FP state at %s: MXCSR %04X -> %04X (GPU driver bug, see cnc-ddraw#453)\n",
				pSite, mxcsr & 0xFFFF, DefaultMxcsr);
		}
	}
}

DEFINE_HOOK(0x4A4420, SetVideoMode_RepairFPState, 0x9)
{
	FPStateGuard::Repair("SetDisplayMode");
	return 0;
}

DEFINE_HOOK(0x55B4E1, LogicClass_Update_RepairFPState, 0x5)
{
	FPStateGuard::Repair("LogicFrameBegin");
	return 0;
}

// The sync check is skipped for the first 256 frames of a game, but the game sets that to the current
// frame + 256. After loading a save from frame F, no desync is detected until frame 2F + 256.
// Make it 256 frames from the load.
DEFINE_PATCH(0x647849,
	0xB8, 0x00, 0x01, 0x00, 0x00, // mov  eax, 100h
	0x90                          // nop
);

// ============================================================
// MegaMission compression drops Follow and PlanningState
// ============================================================
// Add_Compressed_Events (0x64B660) sends a MegaMission that matches the previous one as just its
// Whom, and receivers copy the rest from the previous event. The match only checks Mission, Target
// and Destination, so Follow and PlanningState are copied too, while the sender executes its own
// full event. A planned order sent right after an ordinary one to the same cell then reaches the
// other players as an ordinary order, and they desync when the unit follows its route.
// Start a new run when Follow or PlanningState differ too. Only the sender changes, so older
// builds still read it.
DEFINE_HOOK(0x64B79E, Add_Compressed_Events_CompareMegaMissionFollow, 0x5)
{
	enum { NewRun = 0x64B856 };

	// The loop saves the previous event on the stack before advancing OutList.
	REF_STACK(const EventClass, previousEvent, 0x34);

	const auto& current = EventClass::OutList.First().MegaMission;
	const auto& previous = previousEvent.MegaMission;

	if (memcmp(&current.Follow, &previous.Follow, sizeof(TargetClass)) != 0
		|| current.PlanningState != previous.PlanningState)
	{
		return NewRun;
	}

	return 0;
}

// ============================================================
// A player's command count stops working after 65535 commands
// ============================================================
// Each packet says how many orders its sender has sent so far. The game remembers the highest of
// these numbers and won't run a frame until it has received that many orders from the player.
// The number is only 16 bits, so after 65535 it starts again from 0. Every number after that is
// lower than the remembered 65535, so the remembered number stops going up, while the count of
// orders received keeps going up. The game then always thinks it has everything and stops waiting
// for that player. Each machine runs the frame with whatever orders it has by then: where a packet
// of a big order was lost and resent, the frame runs without it and the late orders are thrown
// away, while machines that got it in time run them, so the games no longer match. The number is
// turned back into the full count here, so a machine missing a packet waits for it again.
// Only the receiver changes, so it also works with players on older builds.
DEFINE_HOOK(0x64A3F9, ProcessReceivePacket_UnwrapCommandCount, 0x9)
{
	enum { CountKept = 0x64A409 };

	// Queue_AI_Multiplayer's record of the sending player (their[], 0xAFA358).
	struct TheirSync
	{
		int Frame;
		int CommandsSent;
		int CommandsReceived;
	};

	GET(TheirSync*, pTheir, EBP);
	GET(const EventClass*, pEvent, EDI);

	const int held = pTheir->CommandsSent;
	const unsigned short count = pEvent->FrameInfo.CommandCount;

	// The count only goes up, and by far less than 32768 between packets: a small step forward from
	// the held count is new, anything else is an older packet arriving late.
	const unsigned short ahead = static_cast<unsigned short>(count - static_cast<unsigned short>(held));
	const int sent = ahead < 0x8000
		? held + ahead
		: held - static_cast<unsigned short>(static_cast<unsigned short>(held) - count);

	if (sent > held)
		pTheir->CommandsSent = sent;

	return CountKept;
}
