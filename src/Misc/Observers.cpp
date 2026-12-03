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

#include <Spawner/Spawner.h>
#include <Utilities/Macro.h>
#include <HouseClass.h>
#include <Unsorted.h>

#pragma region HouseClass is Observer

// Skip set spawn point for all observers
DEFINE_HOOK(0x5D69BF, MPGameMode__AssignStartingPositions_SetObserverSpawn, 0x5)
{
	return Spawner::Enabled
		? 0x5D69D1
		: 0;
}

// Skip score field for all observers
DEFINE_HOOK(0x5C98E5, MultiplayerScore__5C98A0_SkipObserverScore, 0x6)
{
	enum { Skip = 0x5C9A7E, Show = 0x5C98F1 };

	GET(HouseClass*, pHouse, EDI);
	return pHouse->IsInitiallyObserver()
		? Skip
		: Show;
}

// Reserve LightGrey for players who started as observers.
DEFINE_HOOK(0x65838B, RadarClass_Diplomacy_SetObserverColorScheme, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	enum { ContinueColorSelection = 0x658390 };
	GET(HouseClass*, pHouse, EBX);

	// The original comparison selects LightGrey when EAX matches the row's house.
	R->EAX(pHouse->IsInitiallyObserver() ? pHouse : nullptr);
	return ContinueColorSelection;
}

// Use correct flag icon in diplomacy menu for all observers
DEFINE_HOOK(0x658473, RadarClass__658330_SetObserverFlag, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	GET(HouseClass*, pHouse, EBX);
	if (pHouse->IsHumanPlayer && pHouse->Defeated && pHouse->IsInitiallyObserver())
		R->ECX(HouseTypeClass::TempObserverID);

	return 0x658485;
}

#pragma endregion HouseClass is Observer

#pragma region Curent player is Observer

// For initial observers, finish activation on the next animation tick.
// The game already holds the final frame in EDI, so no frame count is hardcoded here.
DEFINE_HOOK(0x653282, RadarClass_DrawIt_SkipInitialObserverActivation, 0x6)
{
	if (!Spawner::Enabled || !HouseClass::IsCurrentPlayerObserver())
		return 0;

	enum { CompleteActivation = 0x65328C };
	if (HouseClass::CurrentPlayer->IsInitiallyObserver())
		return CompleteActivation;

	return 0;
}

// Skip the RadarOn sound for initial observers while keeping the normal activation logic.
DEFINE_HOOK(0x656C1B, RadarClass_ChangeState_SkipInitialObserverActivationSound, 0x5)
{
	if (!Spawner::Enabled || !HouseClass::IsCurrentPlayerObserver())
		return 0;

	enum { SkipActivationSound = 0x656C37 };
	if (HouseClass::CurrentPlayer->IsInitiallyObserver())
		return SkipActivationSound;

	return 0;
}

DEFINE_HOOK(0x5533E0, LoadProgressMgr__Draw_SetBackground, 0x5)
{
	return Game::ObserverMode
		? 0x5533EF
		: 0;
}

DEFINE_HOOK(0x5539E4, LoadProgressMgr__Draw_LoadBriefing, 0x5)
{
	return Game::ObserverMode
		? 0x5539F3
		: 0;
}

DEFINE_HOOK(0x5536A0, LoadProgressMgr__Draw_CountryName, 0x5)
{
	return Game::ObserverMode
		? 0x5536AF
		: 0;
}

#pragma endregion Curent player is Observer

#pragma region Observer in Skirmish

// Use correct flag icon for observer on loading screen in skirmish
DEFINE_HOOK(0x6439F4, ProgressScreenClass__643720, 0x6)
{
	enum { AllowObserver = 0x643A04, NotAllowObserver = 0x643A18 };

	return !SessionClass::IsCampaign()
		? AllowObserver
		: NotAllowObserver;
}

// Use correct loading screen colors for observer in skirmish
DEFINE_HOOK(0x642B60, ProgressScreenClass__LoadTextColor3, 0x5)
{
	enum { AllowObserver = 0x642B6F, NotAllowObserver = 0x642B8B };

	return !SessionClass::IsCampaign()
		? AllowObserver
		: NotAllowObserver;
}

// Use correct observer player color on loading screen in skirmish
DEFINE_HOOK(0x642BC3, ProgressScreenClass__GetPlayerColorSchemes, 0x5)
{
	enum { AllowObserver = 0x642BCD, NotAllowObserver = 0x642BF3 };

	return !SessionClass::IsCampaign()
		? AllowObserver
		: NotAllowObserver;
}

// Enable observer sidebar in skirmish
DEFINE_HOOK(0x6A557A, SidebarClass__InitIO, 0x5)
{
	enum { AllowObserver = 0x6A558D, NotAllowObserver = 0x6A5830 };

	return !SessionClass::IsCampaign()
		? AllowObserver
		: NotAllowObserver;
}

#pragma endregion Curent player is Observer

#pragma region Show house on Observer sidebar
bool inline ShowHouseOnObserverSidebar(HouseClass* pHouse)
{
	if (pHouse->Type->MultiplayPassive)
		return false;

	const bool bShowAI = (Spawner::Enabled && Spawner::GetConfig()->Observer_ShowAIOnSidebar);
	if (!bShowAI && !pHouse->IsHumanPlayer)
		return false;

	if (pHouse->IsInitiallyObserver())
		return false;

	return true;
}

DEFINE_HOOK(0x6A55AB, SidebarClass__InitIO_ShowHouseOnObserverSidebar1, 0xA)
{
	enum { Draw = 0x6A55C8, DontDraw = 0x6A55CF };
	GET(HouseClass*, pHouse, EAX);

	return ShowHouseOnObserverSidebar(pHouse)
		? Draw
		: DontDraw;
}

DEFINE_HOOK(0x6A57E2, SidebarClass__InitIO_ShowHouseOnObserverSidebar2, 0xA)
{
	enum { Draw = 0x6A57FF, DontDraw = 0x6A580E };
	GET(HouseClass*, pHouse, EAX);

	return ShowHouseOnObserverSidebar(pHouse)
		? Draw
		: DontDraw;
}

// Don't set LightGrey ColorScheme for failed observers
DEFINE_JUMP(LJMP, 0x6A5694, 0x6A56AD); // SidebarClass::Init_IO
DEFINE_JUMP(LJMP, 0x6A9142, 0x6A915B); // SidebarClass::StripClass::AI, the compare
DEFINE_JUMP(LJMP, 0x6A91EE, 0x6A9208); // SidebarClass::StripClass::AI, the update

#pragma endregion Show house on Observer sidebar

// Set observer mode after game load
DEFINE_HOOK(0x67E720, LoadGame_After, 0x5)
{
	if (!Spawner::Enabled || SessionClass::IsCampaign())
		return 0;

	HouseClass* pCurrentPlayer = HouseClass::CurrentPlayer;
	if (pCurrentPlayer->Defeated)
	{
		if (pCurrentPlayer->IsInitiallyObserver())
			HouseClass::Observer = pCurrentPlayer;

		pCurrentPlayer->AcceptDefeat();
	}

	return 0;
}
