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
#include <SessionClass.h>
#include <Unsorted.h>

DEFINE_HOOK(0x4E20BA, GameControlsDialog__Init_SetGameSpeedAvailability, 0x5)
{
	enum { AllowControlSpeed = 0x4E211A, ForbidControlSpeed = 0x4E20C3 };

	if (!Spawner::Enabled)
		return 0;

	if (Spawner::GetConfig()->DisableGameSpeed)
		return ForbidControlSpeed;

	const auto pCurrentPlayer = HouseClass::CurrentPlayer;
	if (Game::ObserverMode || (pCurrentPlayer && pCurrentPlayer->IsObserver()))
	{
		// Allow skirmish observers to control game speed.
		if (SessionClass::IsSkirmish())
			return AllowControlSpeed;

		// Defeated humans may control the speed once no human is still playing.
		if (SessionClass::IsMultiplayer())
		{
			bool bIsAllHumanDefeated = true;
			for (const auto pHouse : HouseClass::Array)
			{
				if (pHouse && pHouse->IsHumanPlayer && !pHouse->Defeated)
				{
					bIsAllHumanDefeated = false;
					break;
				}
			}

			if (bIsAllHumanDefeated)
				return AllowControlSpeed;
		}
	}

	return 0;
}

// SessionClass::Resume (0x69BAB0) normally stashes GameSpeed into a static
// backup (0x83ED20) restored by SessionClass::Pause (0x69BB40), and resets
// GameSpeed to 2 (30 FPS) for Campaign (Phobos replaces 2 at 0x69BAE7).
// When launched via the spawner, skip the Pause backup so in-game speed
// adjustments and Phobos defaults survive mission transitions/restarts, and
// skip the Campaign reset when SpeedControl is enabled unless a default
// campaign speed reset is pending.
DEFINE_HOOK(0x69BACE, SessionClass_Resume_PreserveCampaignGameSpeed, 0x5)
{
	enum { ResetSpeed = 0x69BAE7, SkipSpeedReset = 0x69BAF1 };

	if (!Spawner::Enabled)
		return 0;

	if (!SessionClass::IsCampaign())
		return SkipSpeedReset;

	const bool resetPending = Spawner::ResetCampaignGameSpeedOnResume;
	Spawner::ResetCampaignGameSpeedOnResume = false;

	if (Spawner::IsSpeedControlEnabled() && !resetPending)
		return SkipSpeedReset;

	return ResetSpeed;
}
