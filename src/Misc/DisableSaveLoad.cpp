#include <Utilities/Macro.h>
#include <Utilities/Debug.h>
#include <Spawner/Spawner.h>
#include <WWMessageBox.h>

// Match SaveGame's fastcall ABI so returning false also removes its stack argument.
static bool __fastcall RejectSaveGame(const char*, const wchar_t*, bool)
{
	Debug::Log("Save skipped because saving is disabled for this session.\n");
	return false;
}

static bool __fastcall RejectLoadGame(const char*)
{
	Debug::Log("Load skipped because loading is disabled for this session.\n");
	return false;
}

DEFINE_HOOK(0x6BD7CB, WinMain_InitDisableSaveLoad, 0x5)
{
	if (Spawner::IsDisableSaveLoadEnabled())
	{
		Patch::Apply_LJMP(0x67CEF0, GET_OFFSET(RejectSaveGame)); // Return false without entering the save routine.
		Patch::Apply_LJMP(0x67E440, GET_OFFSET(RejectLoadGame)); // Return false without entering the load routine.
		Patch::Apply_LJMP(0x55DBCD, 0x55DC99);                   // Skip the initial save, including the Phobos autosave hook.
		Patch::Apply_TYPED(0x83D560, { (DWORD)std::rand() });    // Invalidate the save game magic.
	}

	return 0;
}

// Offer Retry or Leave before Phobos can add a Load Game option.
DEFINE_HOOK(0x686089, DoLose_DisableSaveLoadRetryDialog, 0x7)
{
	if (!Spawner::IsDisableSaveLoadEnabled())
		return 0;

	enum { Restart = 0x6860F6, Leave = 0x6860EE };

	const auto result = WWMessageBox::Instance.Process(
		StringTable::TryFetchString("TXT_HARDCORE_FAILURE", StringTable::LoadString(GameStrings::TXT_TO_REPLAY)),
		StringTable::LoadString(GameStrings::GUI_RESTART),
		StringTable::LoadString(GameStrings::GUI_LEAVE)
	);

	return result == WWMessageBox::Result::OK
		? Restart
		: Leave;
}
