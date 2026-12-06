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
#include <OwnerDraw.h>
#include <Unsorted.h>

namespace
{
	enum class QuickExitState
	{
		None,
		MultiplayerExitRequested,
		WaitingForMultiplayerExit,
		ReadyToExit,
		ReturningThroughWinMain
	};

	constexpr int CampaignScoreDialog = 259;
	constexpr int MultiplayerScoreDialog = 264;

	QuickExitState ExitState = QuickExitState::None;

	void MarkReadyToExit()
	{
		ExitState = QuickExitState::ReadyToExit;
		Game::IsActive = false;
	}
}

DEFINE_HOOK(0x77786B, MainWindowProc_HandleRageQuit, 0x5)
{
	if (!Main::GetConfig()->QuickExit || ExitState != QuickExitState::None)
		return 0;

	if (Game::IsActive && SessionClass::IsMultiplayer() && !Game::ScoreStuffLoad)
	{
		ExitState = QuickExitState::MultiplayerExitRequested;
		return 0;
	}

	MarkReadyToExit();
	return 0;
}

// A close request can arrive during scenario setup, before the local house has an index.
DEFINE_HOOK(0x55DDA0, MainLoop_AfterRender_QueueQuickExit, 0x5)
{
	if (ExitState != QuickExitState::MultiplayerExitRequested || Unsorted::ScenarioInit)
		return 0;

	const auto pPlayer = HouseClass::CurrentPlayer;
	if (!pPlayer || pPlayer->ArrayIndex < 0)
	{
		MarkReadyToExit();
		return 0;
	}

	if (EventClass::OutList.Count > EventClass::MAX_EVENTS - 2)
		return 0;

	const int playerIndex = pPlayer->ArrayIndex;
	EventClass::OutList.Add(EventClass(playerIndex, EventType::Destruct));
	EventClass::OutList.Add(EventClass(playerIndex, EventType::Exit));
	ExitState = QuickExitState::WaitingForMultiplayerExit;
	return 0;
}

DEFINE_HOOK(0x623125, OwnerDrawLoop_HandleRageQuit, 0x5)
{
	enum { Continue = 0x0, CloseDialog = 0x623157 };

	return ExitState != QuickExitState::None
		? CloseDialog
		: Continue;
}

// Score dialogs pump the callback loop and close when their result is set.
DEFINE_HOOK(0x60D417, ScoreDialog_CloseOnQuickExit, 0x6)
{
	if (ExitState != QuickExitState::ReadyToExit)
		return 0;

	GET(HWND, hDialog, ESI);
	const auto pDialog = OwnerDraw::Dialogs.try_get(hDialog);
	if (pDialog && (pDialog->DialogID == CampaignScoreDialog || pDialog->DialogID == MultiplayerScoreDialog))
	{
		enum { ContinueResult = 1 };
		REF_STACK(int, result, STACK_OFFSET(0x8, -0x4));
		result = ContinueResult;
	}

	return 0;
}

// Skip the closing animation so End_Dialog can destroy the campaign score window immediately.
DEFINE_HOOK(0x60810C, OwnerDraw_SkipCampaignScoreCloseAnimation, 0x6)
{
	if (ExitState != QuickExitState::ReadyToExit)
		return 0;

	enum { SkipAnimation = 0x6080CB };
	GET(HWND, hDialog, EBP);
	const auto pDialog = OwnerDraw::Dialogs.try_get(hDialog);
	if (pDialog && pDialog->DialogID == CampaignScoreDialog)
		return SkipAnimation;

	return 0;
}

// Leave the fullscreen playback loops through their normal cleanup paths.
DEFINE_HOOK(0x432CB8, BinkMoviePlayer_Play_StopOnQuickExit, 0x6)
{
	enum { ContinuePlayback = 0x0, StopPlayback = 0x432E27 };

	return ExitState == QuickExitState::ReadyToExit
		? StopPlayback
		: ContinuePlayback;
}

DEFINE_HOOK(0x759A7C, VQAClass_PlayVQA_StopOnQuickExit, 0x5)
{
	enum { ContinuePlayback = 0x0, StopPlayback = 0x759BA3 };

	return ExitState == QuickExitState::ReadyToExit
		? StopPlayback
		: ContinuePlayback;
}

// Cancel scenario startup after the intro or briefing movie has cleaned up.
DEFINE_HOOK_AGAIN(0x683DBB, StartScenario_CancelAfterMovieOnQuickExit, 0x5)
DEFINE_HOOK(0x683CF7, StartScenario_CancelAfterMovieOnQuickExit, 0x6)
{
	enum { ContinueStartup = 0x0, CancelStartup = 0x683D2A };

	return ExitState == QuickExitState::ReadyToExit
		? CancelStartup
		: ContinueStartup;
}

// Leave the campaign session after closing the score dialog or canceling scenario startup.
DEFINE_HOOK_AGAIN(0x685C5D, DoWin_EndCampaignOnQuickExit, 0x5)
DEFINE_HOOK(0x685965, DoWin_EndCampaignOnQuickExit, 0x6)
{
	enum { ContinueCampaign = 0x0, EndSession = 0x685B2D };

	return ExitState == QuickExitState::ReadyToExit
		? EndSession
		: ContinueCampaign;
}

DEFINE_HOOK(0x6BE091, WinMain_AfterGameLoop_HandleQuickExit, 0x6)
{
	enum { ContinueShutdown = 0x0, ReturnFromWinMain = 0x6BE163 };

	if (!Main::GetConfig()->QuickExit)
		return ContinueShutdown;

	// Normal completion may arrive with ExitState == None.
	ExitState = QuickExitState::ReturningThroughWinMain;

	// Return through the game entry point so shutdown hooks can archive the debug log.
	R->EAX(0);
	return ReturnFromWinMain;
}

// Ares archives the log in the entry point before calling the game's CRT exit.
DEFINE_HOOK(0x7CBDDC, CRTExit_SkipCleanupAfterQuickExit, 0x8)
{
	if (ExitState != QuickExitState::ReturningThroughWinMain)
		return 0;

	GET_STACK(UINT, exitCode, STACK_OFFSET(0x0, 0x4));
	ExitProcess(exitCode);
}

DEFINE_HOOK(0x686570, DoAbort_HandleQuickExit, 0x5)
{
	enum { ContinueAbort = 0x0, ReturnFromAbort = 0x6866F7 };

	if (!Main::GetConfig()->QuickExit)
		return ContinueAbort;

	// The multiplayer exit events have already had a chance to run.
	MarkReadyToExit();
	return ReturnFromAbort;
}

DEFINE_HOOK(0x48CEAA, MainGame_SkipUIReloadOnQuickExit, 0x5)
{
	enum { ContinueShutdown = 0x48CEAF, ReturnFromMainGame = 0x48CFC6 };

	if (ExitState == QuickExitState::ReadyToExit)
		return ReturnFromMainGame;

	// Execute the displaced relative call from its original target.
	Game::ReloadUIResources();
	return ContinueShutdown;
}

DEFINE_HOOK(0x48CDD8, MainGame_HandleQuickExitAfterInitialGameSelection, 0x8)
{
	enum { StartGame = 0x48CDE0, ReleaseMouse = 0x48CFB7, ReturnFromMainGame = 0x48CFC6 };

	if (ExitState == QuickExitState::ReadyToExit)
		return ReturnFromMainGame;

	GET(unsigned char, gameSelected, EAX);
	if (!gameSelected && ExitState == QuickExitState::MultiplayerExitRequested)
	{
		MarkReadyToExit();
		return ReturnFromMainGame;
	}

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
	if (!gameSelected && ExitState == QuickExitState::MultiplayerExitRequested)
	{
		MarkReadyToExit();
		return ReturnFromMainGame;
	}

	return gameSelected
		? StartGame
		: ReleaseMouse;
}
