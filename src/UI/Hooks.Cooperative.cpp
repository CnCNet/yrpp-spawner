#include <Spawner/Spawner.h>
#include <Utilities/Macro.h>

#include <CCINIClass.h>
#include <GameStrings.h>
#include <HouseClass.h>
#include <MPGameModeClass.h>
#include <OwnerDraw.h>
#include <ScenarioClass.h>
#include <SessionClass.h>
#include <StringTable.h>
#include <Surface.h>
#include <Unsorted.h>

#include <algorithm>
#include <cstring>
#include <windows.h>

namespace
{
	constexpr int SkirmishGameOptionsDialog = 181;
	constexpr int MultiplayerGameOptionsDialog = 3002;
	constexpr int BriefingLabel = 0x7F00;
	constexpr RECT BriefingBounds { 61, 45, 362, 310 }; // Dialog units from resource 268.

	bool IsSpawnerCooperativeMatch()
	{
		auto pGameMode = SessionClass::Instance.MPGameMode;
		return Spawner::Enabled && !SessionClass::IsCampaign() && pGameMode && pGameMode->IsCooperative();
	}

	bool GetCooperativeMissionSection(const SpawnerConfig& config, char* pBuffer, std::size_t bufferSize)
	{
		// MISSIONMD.INI uses uppercase map filenames for the stock co-op sections.
		constexpr char Extension[] = ".MAP";
		constexpr auto ExtensionLength = sizeof(Extension) - 1;
		if (bufferSize <= ExtensionLength || !config.GetMapNameFromMapID(pBuffer, bufferSize - ExtensionLength))
			return false;

		return strcat_s(pBuffer, bufferSize, Extension) == 0 && _strupr_s(pBuffer, bufferSize) == 0;
	}

	const wchar_t* LoadCooperativeBriefing()
	{
		const auto pConfig = Spawner::GetConfig();
		auto pINI = CCINIClass::LoadINIFile(pConfig->ReadMissionSection
			? SpawnerConfig::FileName
			: GameStrings::MISSIONMD_INI
		);

		char briefingKey[0x100] = "";
		char missionSection[sizeof(pConfig->MapID)];
		const bool hasMapBriefing = !pConfig->ReadMissionSection
			&& GetCooperativeMissionSection(*pConfig, missionSection, sizeof(missionSection))
			&& pINI->ReadString(missionSection, GameStrings::Briefing, "", briefingKey, sizeof(briefingKey)) > 0;

			if (!hasMapBriefing)
				pINI->ReadString(ScenarioClass::Instance->FileName, GameStrings::Briefing, "", briefingKey, sizeof(briefingKey));

		CCINIClass::UnloadINIFile(pINI);
		return StringTable::TryFetchString(briefingKey);
	}
}

// Make the sidebar button match its Diplomacy tooltip and the Tab shortcut.
DEFINE_HOOK(0x653905, RadarClass_AI_CooperativeDiplomacyButton, 0x5)
{
	enum { Continue = 0, ShowDiplomacy = 0x65393A };

	return IsSpawnerCooperativeMatch()
		? ShowDiplomacy
		: Continue;
}

// Use the stock alliance indicators, but lock the checkbox in co-op.
DEFINE_HOOK(0x657ECF, RadarClass_Diplomacy_ShowLockedCooperativeAlliance, 0x6)
{
	if (!IsSpawnerCooperativeMatch() || HouseClass::IsCurrentPlayerObserver())
		return 0;

	enum { InitializeAllianceCheckbox = 0x657EFB };
	GET(HWND, hAllianceCheckbox, EBP);
	Imports::EnableWindow(hAllianceCheckbox, FALSE);

	return InitializeAllianceCheckbox;
}

// Reject alliance commands from the locked diplomacy controls.
DEFINE_HOOK(0x65821E, RadarClass_Diplomacy_BlockCooperativeAllianceCommand, 0x7)
{
	enum { Continue = 0, IgnoreCommand = 0x658319 };
	return IsSpawnerCooperativeMatch()
		? IgnoreCommand
		: Continue;
}

// Create the same static label as dialog 268 before StandardWndProc registers the controls.
DEFINE_HOOK(0x4F11DC, GameOptionsDialog_AddCooperativeBriefingLabel, 0x5)
{
	if(!IsSpawnerCooperativeMatch())
		return 0;

	GET(UINT, message, EBX);
	GET(HWND, hDialog, ESI);
	GET(const WORD*, initData, EBP);

	auto bounds = BriefingBounds;
	const int optionsDialog = SessionClass::IsSkirmish() ? SkirmishGameOptionsDialog : MultiplayerGameOptionsDialog;
	const bool isOptionsDialogInit = message == WM_INITDIALOG && initData && *initData == optionsDialog;

	if (isOptionsDialogInit && !Imports::GetDlgItem(hDialog, BriefingLabel) && MapDialogRect(hDialog, &bounds))
	{
		// OwnerDraw centers these controls at 800x600 and above.
		// Apply the negative centering offset ourselves when the viewport is smaller.
		const auto& window = DSurface::WindowBounds;
		constexpr int LayoutWidth = 800;
		constexpr int LayoutHeight = 600;
		const int offsetX = (std::min(window.Width, LayoutWidth) - LayoutWidth) >> 1;
		const int offsetY = (std::min(window.Height, LayoutHeight) - LayoutHeight) >> 1;
		OffsetRect(&bounds, offsetX, offsetY);

		const auto hInstance = reinterpret_cast<HINSTANCE>(Imports::GetWindowLongA(hDialog, GWL_HINSTANCE));
		Imports::CreateWindowExA(0, "STATIC", GameStrings::GUI_BLANK, WS_CHILD | WS_VISIBLE | 0x20,
			bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
			hDialog, reinterpret_cast<HMENU>(BriefingLabel), hInstance, nullptr);
	}

	return 0;
}

// Set the text after the game's dialog initialization has installed its control handlers.
DEFINE_HOOK(0x4F11FA, GameOptionsDialog_SetCooperativeBriefingText, 0x6)
{
	if(!IsSpawnerCooperativeMatch())
		return 0;

	GET(UINT, messageOffset, EBX);
	GET(HWND, hDialog, ESI);

	if (messageOffset != WW_INITDIALOG - WM_HSCROLL)
		return 0;

	if (const auto hBriefing = Imports::GetDlgItem(hDialog, BriefingLabel))
	{
		const auto pBriefing = LoadCooperativeBriefing();
		Imports::SendMessageA(hBriefing, WW_SETTEXTW, 0, reinterpret_cast<LPARAM>(pBriefing));
	}

	return 0;
}
