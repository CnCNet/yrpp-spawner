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

#pragma once
#include "Spawner.Config.h"
#include <Ext/Event/Body.h>
#include <memory>

class Spawner
{
public:
#if defined(IS_HARDENED_VER) || defined(IS_CNCNET_YR_VER)
	static constexpr bool Enabled = true;
#else
	static bool Enabled;
#endif
	static bool Started;
	static bool DoSave;
	static bool LoadingSavedGame;
	static bool ResetCampaignGameSpeedOnResume;
	static int NextAutoSaveFrame;
	static int NextAutoSaveNumber;

private:
	static std::unique_ptr<SpawnerConfig> Config;

public:
	static SpawnerConfig* GetConfig()
	{
		return Config.get();
	}

	static void Init();
	static bool StartGame();
	static void AssignHouses();
	static void After_Main_Loop();
	static void RespondToSaveGame();

	static bool IsSpeedControlEnabled()
	{
		return *reinterpret_cast<const bool*>(0xA8EDDCu);
	}

	static bool IsDisableSaveLoadEnabled()
	{
		const auto pConfig = GetConfig();
		return Enabled && !pConfig->LoadSaveGame && (pConfig->DisableSaveLoad || IsHardcoreModeEnabled());
	}

	static bool IsHardcoreModeEnabled()
	{
		const auto pConfig = GetConfig();
		return Enabled && !pConfig->LoadSaveGame && pConfig->IsCampaign && pConfig->HardcoreMode;
	}

private:
	static bool StartScenario(const char* scenarioName);
	static bool LoadSavedGame(const char* scenarioName);

	static void InitNetwork();
	static bool Reconcile_Players();
	static void LoadSidesStuff();
};
