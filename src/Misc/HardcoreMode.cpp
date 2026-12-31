#include <Utilities/Macro.h>
#include <Spawner/Spawner.h>
#include <StringTable.h>
#include <LoadProgressManager.h>
#include <OwnerDraw.h>
#include <PCX.h>

// Finish a Hardcore session after one mission without campaign progression or credits.
DEFINE_HOOK(0x6BD7CB, WinMain_InitHardcoreMode, 0x5)
{
	if (Spawner::IsHardcoreModeEnabled())
		Patch::Apply_LJMP(0x6859AB, 0x685B2D); // End Do_Win after scores and mission movies, before campaign progression, finale and credits.

	return 0;
}

static std::wstring HardcoreModeText { };
// Show the mode logo on the loading screen, or its name if no logo is provided.
DEFINE_HOOK(0x553076, LoadProgressManager_Draw_HardcoreModeIndicator, 0x5)
{
	if (!Spawner::IsHardcoreModeEnabled())
		return 0;

	if (HardcoreModeText.empty())
		HardcoreModeText = StringTable::TryFetchString("TXT_HARDCORE_MODE", L"HardCore");

	GET(LoadProgressManager*, pLoadProgressManager, EBP);
	LEA_STACK(RectangleStruct*, pBounds, STACK_OFFSET(0x1268, -0x1204));

	const auto pSurface = pLoadProgressManager->ProgressSurface;
	const auto& titleBar = pLoadProgressManager->TitleBarRect;
	const int right = titleBar.X + titleBar.Width;

	if (auto pLogoPCX = PCX::Instance.LoadSurface("hardcorelogo.pcx"))
	{
		const Point2D position { right - pLogoPCX->Width, titleBar.Y };
		PCX::Instance.BlitToSurfaceClipped(position, *pBounds, pSurface, pLogoPCX);
	}
	else if (auto pLogoSHP = FileSystem::LoadSHPFile("hardcorelogo.shp"))
	{
		Point2D position { right - pLogoSHP->Width, titleBar.Y };
		pSurface->DrawSHP(FileSystem::PALETTE_PAL, pLogoSHP, 0, &position, pBounds, BlitterFlags::bf_400, 0, 0, ZGradient::Ground, 1000, 0, nullptr, 0, 0, 0);
	}
	else
	{
		const auto textDimensions = Drawing::GetTextDimensions(HardcoreModeText.c_str(), { 0, 0 }, 0, 10, 10);
		Point2D position
		{
			right - (textDimensions.X + textDimensions.Width),
			titleBar.Y - textDimensions.Y
		};
		pSurface->DrawText(HardcoreModeText.c_str(), &position, COLOR_RED);
	}

	return 0;
}

// Draw the mode name in the upper-right corner of the bottom bar.
DEFINE_HOOK(0x6D0E20, TabClass_Draw_HardcoreModeText, 0x6)
{
	if (!Spawner::IsHardcoreModeEnabled() || HardcoreModeText.empty())
		return 0;

	const auto& bounds = **reinterpret_cast<const RectangleStruct* const*>(0xB0FC58u);
	const auto textDimensions = Drawing::GetTextDimensions(HardcoreModeText.c_str(), { 0, 0 }, 0, 40 - 1, 8);
	const Point2D position {
		bounds.X + bounds.Width - (textDimensions.X + textDimensions.Width),
		bounds.Y - textDimensions.Y
	};
	DSurface::Temp->DrawText(HardcoreModeText.c_str(), position.X, position.Y, COLOR_WHITE);

	return 0;
}

// Show the mission score even if the map skips it; session ending is handled in Do_Win.
DEFINE_HOOK(0x68A1BD, ScenarioClass_ReadMapINI_HardcoreModeScore, 0x6)
{
	GET(ScenarioClass*, pScenario, ESI);

	if (Spawner::GetConfig()->CustomMissionID != 0)
		pScenario->EndOfGame = true;
	else if (!Spawner::IsHardcoreModeEnabled())
		return 0;

	pScenario->SkipScore = false;

	return 0x68A1DB;
}

namespace
{
	constexpr int CampaignScoreDialog = 259;
	constexpr int ContinueButton = 1059;
	constexpr int ExitGameButton = 1006;
	constexpr int MultiplayerScoreContinueButton = 1745;

	bool ScoreScreenExitRequested = false;

	bool ShouldReplaceContinueWithExit()
	{
		return ScenarioClass::Instance->EndOfGame || Spawner::IsHardcoreModeEnabled();
	}
}

// Create the extra Exit Game button before UI::StandardWndProc registers and positions it.
DEFINE_HOOK(0x6C9006, StandaloneScoreDialog_AddExitButton, 0x6)
{
	GET(UINT, message, ESI);
	GET(HWND, hDialog, EBX);
	GET(const WORD*, initData, EAX);

	if (message != WM_INITDIALOG || !initData || *initData != CampaignScoreDialog)
		return 0;

	ScoreScreenExitRequested = false;

	if (ShouldReplaceContinueWithExit() || GetDlgItem(hDialog, ExitGameButton))
		return 0;

	const auto hContinue = GetDlgItem(hDialog, ContinueButton);
	if (!hContinue)
		return 0;

	// OwnerDraw::PositionSingleDialogButton assigns the final x, y, width and height.
	const auto hInstance = reinterpret_cast<HINSTANCE>(GetWindowLongA(hDialog, GWL_HINSTANCE));
	const auto hExit = CreateWindowExA(0, "BUTTON", "GUI:ExitGame",
		WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
		0, 0, 0, 0, hDialog,
		reinterpret_cast<HMENU>(ExitGameButton), hInstance, nullptr);

	if (hExit)
	{
		SendMessageA(hExit, WM_SETFONT, SendMessageA(hContinue, WM_GETFONT, 0, 0), FALSE);
		SetWindowPos(hExit, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}

	return 0;
}

// Share the native Continue button's OwnerDraw::IsSpecialControl classification.
DEFINE_HOOK(0x609A83, OwnerDraw_MissionScoreExitButtonRole, 0x5)
{
	if (R->ESI<int>() == CampaignScoreDialog && R->EAX<int>() == ExitGameButton)
		R->EAX(ContinueButton);

	return 0;
}

// Snap the extra Exit Game button onto the exact FrontEndButtonBackgroundRect SHP row grid.
DEFINE_HOOK(0x60B3E7, OwnerDraw_PositionMissionScoreExitButton, 0x6)
{
	GET(HWND, button, EDI);
	if (GetDlgCtrlID(button) != ExitGameButton)
		return 0;

	const auto pDialog = OwnerDraw::Dialogs.try_get(GetParent(button));
	if (!pDialog || pDialog->DialogID != CampaignScoreDialog)
		return 0;

	const auto firstSidebarRow = *reinterpret_cast<const RectangleStruct* const*>(0xB0FC24);
	if (!firstSidebarRow)
		return 0;


	R->EAX(firstSidebarRow->Y);//Top slot (FrontEndButtonBackgroundRect->Y)
	//R->EAX(std::max(firstSidebarRow->Y, R->EAX<int>() - 2 * firstSidebarRow->Height));//Third slot from bottom

	return 0;
}

// Record whether the player closed the campaign score screen via the extra Exit Game button.
DEFINE_HOOK(0x6C9041, StandaloneScoreDialog_HandleExitCommand, 0x5)
{
	enum { CloseDialog = 0x6C904C, Unhandled = 0x6C93E1 };

	GET(WPARAM, wParam, EDI);
	const WORD controlID = LOWORD(wParam);

	if (controlID == ContinueButton)
	{
		ScoreScreenExitRequested = false;
		return CloseDialog;
	}

	if (controlID == ExitGameButton && HIWORD(wParam) == BN_CLICKED && !ShouldReplaceContinueWithExit())
	{
		ScoreScreenExitRequested = true;
		return CloseDialog;
	}

	return Unhandled;
}

// End the campaign session immediately after the score dialog if the extra Exit Game button was clicked.
DEFINE_HOOK(0x68596B, DoWin_ExitAfterScoreScreen, 0x6)
{
	enum { Continue = 0x0, EndSession = 0x685B2D };

	if (!ScoreScreenExitRequested)
		return Continue;

	ScoreScreenExitRequested = false;
	return EndSession;
}

// The mode ends the session after this mission, so label Continue as Exit Game.
DEFINE_HOOK(0x6C9357, MissionEndDialog_SetExitGameText, 0x5)
{
	if (!ShouldReplaceContinueWithExit())
		return 0;

	GET(HWND, hDialog, EBX);
	auto hContinueButton = GetDlgItem(hDialog, ContinueButton);
	SendMessageA(hContinueButton, 1202, 0, (LPARAM)StringTable::LoadString("GUI:ExitGame"));

	return 0;
}

// Use the Exit Game tooltip for the extra Exit button, and for Continue when it exits the session.
DEFINE_HOOK(0x60533A, MissionEndDialog_SetExitGameTooltip, 0x5)
{
	enum { Continue = 0x0, ReturnExitGameTooltip = 0x604190 };

	GET(int, dlgCtrlID, EAX);

	return dlgCtrlID == ExitGameButton || (dlgCtrlID == ContinueButton && ShouldReplaceContinueWithExit())
		? ReturnExitGameTooltip
		: Continue;
}

DEFINE_HOOK(0x5C9B70, MPScoreDialog_SetExitGameText, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	GET(HWND, hDialog, ESI);
	if (const auto hContinueButton = GetDlgItem(hDialog, MultiplayerScoreContinueButton))
		SendMessageA(hContinueButton, WW_SETTEXTW, 0, (LPARAM)StringTable::LoadString("GUI:ExitGame"));

	return 0;
}

DEFINE_HOOK(0x605F2E, MPScoreDialog_SetExitGameTooltip, 0x5)
{
	enum { Continue = 0x0, ReturnExitGameTooltip = 0x604190 };

	if (!Spawner::Enabled)
		return Continue;

	GET(int, dlgCtrlID, EAX);

	return dlgCtrlID == MultiplayerScoreContinueButton
		? ReturnExitGameTooltip
		: Continue;
}
