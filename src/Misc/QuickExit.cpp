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

#include <Main.h>
#include <Helpers/Macro.h>
#include <HouseClass.h>
#include <EventClass.h>

namespace
{
	enum class QuickExitState
	{
		None,
		WaitingForMultiplayerExit,
		ReadyToExit
	};

	QuickExitState ExitState = QuickExitState::None;
}

DEFINE_HOOK(0x77786B, MainWindowProc_HandleRageQuit, 0x5)
{
	if (Main::GetConfig()->QuickExit)
	{
		if (Game::IsActive && HouseClass::CurrentPlayer && SessionClass::IsMultiplayer() && !Game::ScoreStuffLoad)
		{
			ExitState = QuickExitState::WaitingForMultiplayerExit;

			EventClass::OutList.Add(EventClass(HouseClass::CurrentPlayer->ArrayIndex, EventType::Destruct));
			EventClass::OutList.Add(EventClass(HouseClass::CurrentPlayer->ArrayIndex, EventType::Exit));
		}
		else
		{
			ExitState = QuickExitState::ReadyToExit;
			Game::IsActive = false;
		}
	}

	return 0;
}

DEFINE_HOOK(0x623125, OwnerDrawLoop_HandleRageQuit, 0x5)
{
	enum { Continue = 0x0, CloseDialog = 0x623157 };

	return ExitState != QuickExitState::None
		? CloseDialog
		: Continue;
}

DEFINE_HOOK(0x6BE091, WinMain_AfterGameLoop_HandleQuickExit, 0x6)
{
	enum { ContinueShutdown = 0x0, ReturnFromWinMain = 0x6BE163 };

	if (!Main::GetConfig()->QuickExit)
		return ContinueShutdown;

	// Return through the game entry point so shutdown hooks can archive the debug log.
	R->EAX(0);
	return ReturnFromWinMain;
}

DEFINE_HOOK(0x686570, DoAbort_HandleQuickExit, 0x5)
{
	enum { ContinueAbort = 0x0, ReturnFromAbort = 0x6866F7 };

	if (!Main::GetConfig()->QuickExit)
		return ContinueAbort;

	// The multiplayer exit events have already had a chance to run.
	ExitState = QuickExitState::ReadyToExit;
	Game::IsActive = false;
	return ReturnFromAbort;
}

DEFINE_HOOK(0x48CEAF, MainGame_ReturnAfterQuickExit, 0x5)
{
	enum { ContinueShutdown = 0x0, ReturnFromMainGame = 0x48CFC6 };

	return ExitState == QuickExitState::ReadyToExit
		? ReturnFromMainGame
		: ContinueShutdown;
}

DEFINE_HOOK(0x48CDD8, MainGame_HandleQuickExitAfterInitialGameSelection, 0x8)
{
	enum { StartGame = 0x48CDE0, ReleaseMouse = 0x48CFB7, ReturnFromMainGame = 0x48CFC6 };

	if (ExitState == QuickExitState::ReadyToExit)
		return ReturnFromMainGame;

	GET(unsigned char, gameSelected, EAX);
	return gameSelected
		? StartGame
		: ReleaseMouse;
}

DEFINE_HOOK(0x48CFAF, MainGame_HandleQuickExitAfterNextGameSelection, 0x8)
{
	enum { StartGame = 0x48CDE5, ReleaseMouse = 0x48CFB7, ReturnFromMainGame = 0x48CFC6 };

	if (ExitState == QuickExitState::ReadyToExit)
		return ReturnFromMainGame;

	GET(unsigned char, gameSelected, EAX);
	return gameSelected
		? StartGame
		: ReleaseMouse;
}
