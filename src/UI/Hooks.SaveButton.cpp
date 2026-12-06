#include <Spawner/Spawner.h>
#include <Utilities/Macro.h>
#include <Unsorted.h>
#include <StringTable.h>
#include <OwnerDraw.h>
#include <windows.h>

enum GameOptionsControlID
{
	GameControlsButton = 1313,
	LoadGameButton = 1310,
	SaveGameButton = 1311,
	DeleteGameButton = 1312,
	AbortMissionButton = 1314,
	ResumeMissionButton = 1670
};

// Create the button before StandardWndProc registers and formats the controls.
DEFINE_HOOK(0x4F11D6, MultiplayerGameOptionsDialog_AddSaveButton, 0x6)
{
	enum { MultiplayerGameOptionsDialog = 3002 };

	if (!Spawner::Enabled || !Spawner::GetConfig()->ShowMPSaveGameButton)
		return 0;

	GET(UINT, message, EBX);
	GET(HWND, hDialog, ESI);
	GET(const WORD*, initData, EBP);

	if (message != WM_INITDIALOG || !initData || *initData != MultiplayerGameOptionsDialog)
		return 0;

	const auto hExistingSave = Imports::GetDlgItem(hDialog, SaveGameButton);
	if (hExistingSave)
		return 0;

	const auto hControls = Imports::GetDlgItem(hDialog, GameControlsButton);
	const auto hAbort = Imports::GetDlgItem(hDialog, AbortMissionButton);
	if (!hControls || !hAbort)
		return 0;

	RECT controlsRect;
	RECT abortRect;
	const auto hasControlsRect = Imports::GetWindowRect(hControls, &controlsRect);
	const auto hasAbortRect = Imports::GetWindowRect(hAbort, &abortRect);
	if (!hasControlsRect || !hasAbortRect)
		return 0;

	const int buttonStepY = abortRect.top - controlsRect.top;
	const int width = abortRect.right - abortRect.left;
	const int height = abortRect.bottom - abortRect.top;
	POINT abortPosition { abortRect.left, abortRect.top };

	// Use the game's coordinate conversion so DirectDraw wrappers can handle their virtual screen coordinates.
	if (!Imports::ScreenToClient(hDialog, &abortPosition))
		return 0;

	const auto hInstance = reinterpret_cast<HINSTANCE>(Imports::GetWindowLongA(hDialog, GWL_HINSTANCE));
	const auto hSave = Imports::CreateWindowExA(0, "BUTTON", "GUI:SaveGame",
		WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
		abortPosition.x, abortPosition.y, width, height, hDialog,
		reinterpret_cast<HMENU>(SaveGameButton), hInstance, nullptr);

	if (!hSave)
		return 0;

	const auto font = Imports::SendMessageA(hAbort, WM_GETFONT, 0, 0);
	Imports::SendMessageA(hSave, WM_SETFONT, font, FALSE);

	// Place the save button after game controls in the child window order.
	Imports::SetWindowPos(hSave, hControls, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	Imports::SetWindowPos(hAbort, nullptr, abortPosition.x, abortPosition.y + buttonStepY,
		0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

	return 0;
}

DEFINE_HOOK(0x609299, UI_IsStaticAndOrOwnerDraw_MultiplayerGameOptionsDialog, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	enum { RetTrue = 0x609693 };
	GET(int, dlgCtrlID, EAX);

	if (dlgCtrlID == SaveGameButton)
		return RetTrue;

	return 0;
}

// The description lookup of dialog 3002 has no entry for the save button, so the bottom text
// area stays empty. Reuse the description of the single-player save button for it.
DEFINE_HOOK(0x6050CD, MultiplayerGameOptionsDialog_SaveButtonDescription, 0x5)
{
	// Case 181, control 1311: pop edi, load "STT:IGSingleOptButtonSave", pop esi/ecx, return.
	enum { ReturnSinglePlayerSaveDescription = 0x605088 };

	if (!Spawner::Enabled)
		return 0;

	GET(int, dlgCtrlID, EAX);

	if (dlgCtrlID == SaveGameButton)
		return ReturnSinglePlayerSaveDescription;

	return 0;
}

// Disable the save, load, and delete controls in the pause menu.
DEFINE_HOOK(0x4F1834, GameOptionsDialog_DisableSaveLoadButtons, 0x7)
{
	if (!Spawner::IsDisableSaveLoadEnabled())
		return 0;

	GET(HWND, hDialog, EBP);

	if (const auto hLoadButton = Imports::GetDlgItem(hDialog, LoadGameButton))
	{
		Imports::SendMessageA(hLoadButton, WW_SETTEXTW, 0, (LPARAM)StringTable::TryFetchString("GUI:CantLoad", L"Cannot Load"));
		Imports::EnableWindow(hLoadButton, FALSE);
	}

	if (const auto hSaveButton = Imports::GetDlgItem(hDialog, SaveGameButton))
	{
		Imports::SendMessageA(hSaveButton, WW_SETTEXTW, 0, (LPARAM)StringTable::TryFetchString("GUI:CantSave", L"Cannot Save"));
		Imports::EnableWindow(hSaveButton, FALSE);
	}

	if (const auto hDeleteButton = Imports::GetDlgItem(hDialog, DeleteGameButton))
	{
		Imports::SendMessageA(hDeleteButton, WW_SETTEXTW, 0, (LPARAM)StringTable::TryFetchString("GUI:CantDel", L"Cannot Delete"));
		Imports::EnableWindow(hDeleteButton, FALSE);
	}

	return 0;
}
