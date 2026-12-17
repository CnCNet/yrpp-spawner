#include <Utilities/Macro.h>
#include <Spawner/Spawner.h>
#include <StringTable.h>
#include <LoadProgressManager.h>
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

// The mode ends the session after this mission, so label Continue as Exit Game.
DEFINE_HOOK(0x6C9357, MissionEndDialog_SetExitGameText, 0x5)
{
	if (!Spawner::IsHardcoreModeEnabled() && !ScenarioClass::Instance->EndOfGame && Spawner::GetConfig()->CustomMissionID != 0)
		return 0;

	GET(HWND, hDialog, EBX);
	auto hContinueButton = GetDlgItem(hDialog, 1059);
	SendMessageA(hContinueButton, 1202, 0, (LPARAM)StringTable::LoadString("GUI:ExitGame"));

	return 0;
}

// Use the Exit Game tooltip for the mission results screen's Return button when saving and loading are disabled.
DEFINE_HOOK(0x605346, MissionEndDialog_SetExitGameTooltip, 0x5)
{
	enum { Continue = 0x0, ReturnExitGameTooltip = 0x604191 };

	return Spawner::IsDisableSaveLoadEnabled() || ScenarioClass::Instance->EndOfGame || Spawner::GetConfig()->CustomMissionID != 0
		? ReturnExitGameTooltip
		: Continue;
}
