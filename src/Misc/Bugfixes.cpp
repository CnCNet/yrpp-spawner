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

#include <Utilities/Macro.h>
#include <EventClass.h>
#include <OwnerDraw.h>
#include <ProgressScreenClass.h>
#include <SessionClass.h>
#include <Unsorted.h>
#include <WWMouseClass.h>

// skip error "А mouse is required for playing Yurts Revenge" - remove the GetSystemMetrics check
DEFINE_JUMP(LJMP, 0x6BD8A4, 0x6BD8C2); // WinMain

// Prevents accidental exit when pressing the spacebar while waiting
// Remove focus from the Leave Game button in the player waiting window
DEFINE_HOOK(0x648CCC, WaitForPlayers_RemoveFocusFromLeaveGameBtn, 0x6)
{
	Imports::SetFocus(0);

	return 0;
}

// A patch to prevent framerate drops when a player spams the 'type select' key
// Skip call GScreenClass::FlagToRedraw(1)
DEFINE_JUMP(LJMP, 0x732CED, 0x732CF9); // End_Type_Select_Command

DEFINE_HOOK(0x649851, WaitForPlayers_OnlineOptimizations, 0x5)
{
	Sleep(3); // Sleep yields the remaining CPU cycle time to any other processes

	return 0x6488B0;
}

// Open campaign briefing when pressing Tab
DEFINE_HOOK(0x55E08F, KeyboardProcess_PressTab, 0x5)
{
	Game::SpecialDialog = SessionClass::IsCampaign() ? 9 : 8;

	return 0x55E099;
}

// Allow Tab presses while input is locked, preserving the normal Escape press/release events.
DEFINE_HOOK(0x54F21F, WWKeyboardClass_PutKeyMessage_AllowLockedTab, 0xA)
{
	enum { QueueKey = 0x54F229, IgnoreKey = 0x54F2D7 };
	GET(unsigned short, key, ESI);
	GET_STACK(bool, release, STACK_OFFSET(0xC, 0x8));

	if (key == VK_ESCAPE || (key == VK_TAB && !release))
		return QueueKey;

	return IgnoreKey;
}

// Ignore Escape releases in locked gameplay input; movies still need them to skip playback.
DEFINE_HOOK(0x55DEED, KeyboardProcess_IgnoreLockedEscapeRelease, 0x5)
{
	if (!Unsorted::UserInputLocked)
		return 0;

	enum { IgnoreKey = 0x55E155 };
	GET(const int*, pKey, EBP);

	const bool isEscapeRelease = (*pKey & 0xFF) == VK_ESCAPE && (*pKey & static_cast<int>(WWKey::Release)) != 0;
	if (isEscapeRelease)
		return IgnoreKey;

	return 0;
}

// Do_Blit's 50ms wait guards the cursor restore after the primary-surface blit, but that restore
// (0x7B92D0) and the draw before it (0x7B90C0) are both no-ops unless IsCaptured(). Loading screens
// pass mouse_captured = true while the mouse is uncaptured, so vanilla sleeps 40+ times per scenario
// load guarding nothing - about two seconds. When captured, this is the vanilla path unchanged.
DEFINE_HOOK(0x4F4B8E, GScreenClass_DoBlit_SkipUncapturedCursorWait, 0x8)
{
	// Do_Blit already tested WWMouse for null at 0x4F4B8A.
	if (WWMouseClass::Instance->IsCaptured())
		Sleep(50);

	return 0x4F4B96;
}

// A player's loading progress as another reports it can only go up. Reports at 100% are sent reliably,
// the ones before unreliably, so a 99% one that arrives after the 100% (reordered on the way) set the
// player back to 99% for good: the loading screen waited for it until it timed out and dropped that
// player, who had gone on into the game with everyone else - a game that split at frame 0.
// 0x48DAA3 is in Network_Call_Back's NET_PROGRESS_REPORT case, where it loads the reported percent;
// ESI is the sender's index in Players, as ProgressScreenClass::Init (0x642A60) zeroes them.
DEFINE_HOOK(0x48DAA3, NetworkCallBack_ProgressNeverBack, 0x6)
{
	enum { Skip = 0x48DAD3 };

	GET(int, index, ESI);
	const int percent = SessionClass::GlobalReceivePacket.Progress.Percent;
	const auto progressScreen = &ProgressScreenClass::Instance;

	if (index >= 0 && index < 8 && progressScreen->MainProgress * 0.01 * percent < progressScreen->PlayerProgresses[index])
		return Skip;

	return 0;
}

// Skip Empty events before Ares can turn type 0 into index -1 and crash
// by jumping through an entry outside the event dispatch table.
DEFINE_HOOK(0x4C6CC8, EventClass_Execute_SkipEmpty, 0x5)
{
	enum { Continue = 0x0, FinishEvent = 0x4C8109 };
	GET(const EventClass*, pEvent, ESI);

	return pEvent->Type == EventType::Empty
		? FinishEvent
		: Continue;
}

// Modern Windows ButtonWndProc updates BST_PUSHED and invalidates on BM_SETSTATE
// without sending WM_DRAWITEM(ODA_SELECT) when OwnerDraw::DefaultHandler swallows WM_PAINT.
DEFINE_HOOK(0x61379A, OwnerDrawButton_SyncPressedState, 0xA)
{
	if (R->EBX<UINT>() != BM_SETSTATE)
		return 0;

	GET(OwnerDrawDialogElement*, pWinData, EBP);
	auto& itemState = pWinData->AsButton().DrawItemState();
	const int wantSelected = R->Stack<WPARAM>(0x110) ? ODS_SELECTED : 0;
	if ((itemState & ODS_SELECTED) == wantSelected)
		return 0;

	itemState = (itemState & ~ODS_SELECTED) | wantSelected;
	if (!pWinData->SkipDraw)
	{
		GET_STACK(HWND, hButton, 0x108);
		InvalidateRect(hButton, nullptr, FALSE);
		UpdateWindow(hButton);
	}

	return 0;
}
