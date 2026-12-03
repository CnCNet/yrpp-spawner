/**
*  yrpp-spawner
*
*  Copyright(C) 2026-present CnCNet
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

#include "Spawner.h"
#include <Utilities/Debug.h>
#include <Utilities/Macro.h>

#include <HouseClass.h>
#include <ScenarioClass.h>

#include <algorithm>
#include <optional>
#include <span>
#include <vector>

DEFINE_HOOK(0x6BD7CB, WinMain_InitStartingPositionPatches, 0x5)
{
	if (Spawner::Enabled)
	{
		// Let observers use a camera start without reserving it for their house.
		Patch::Apply_LJMP(0x5D69BF, 0x5D69D1); // MPGameModeClass::AssignStartingPositionsToHouse

		// Skip negative starting points before using them as waypoint indices.
		Patch::Apply_RAW(0x5D6C18, { // MPGameModeClass::StartingPositionsToHouseBaseCells
			0x83, 0xFE, 0x00, // cmp esi, 0
			0x7C, 0x19        // jl 0x5D6C36
		});
	}

	return 0;
}

#pragma region Cooperative

namespace
{
	struct CooperativeStartRanges
	{
		int PlayerStarts;
		int TotalStarts;
		int FreePlayerStarts = 0;
		int FreeEnemyStarts = 0;
	};

	bool IsActiveHumanPlayer(const HouseClass* pPlayer)
	{
		return pPlayer && pPlayer->IsHumanPlayer && pPlayer->StartingPoint != -1;
	}

	bool IsActiveAIHouse(const HouseClass* pHouse)
	{
		return pHouse && !pHouse->IsHumanPlayer && !pHouse->Type->MultiplayPassive;
	}

	HouseClass* GetHouseAtFixedStart(const ScenarioClass* pScenario, int start)
	{
		const auto pHouse = HouseClass::Array.GetItemOrDefault(pScenario->HouseIndices[start]);
		return pHouse && pHouse->StartingPoint == start && !pHouse->Type->MultiplayPassive
			? pHouse
			: nullptr;
	}

	void ApplyFixedCooperativeStartAlliances(int waypointCount)
	{
		const auto pScenario = ScenarioClass::Instance;
		const int playerStarts = pScenario->NumCoopHumanStartSpots;
		const int maxStartingPoints = std::ssize(pScenario->HouseIndices);
		const int totalStarts = std::min(waypointCount, maxStartingPoints);
		if (playerStarts < 0 || playerStarts > totalStarts)
			return;

		for (int first = 0; first < totalStarts; ++first)
		{
			const auto pFirst = GetHouseAtFixedStart(pScenario, first);
			if (!pFirst)
				continue;

			for (int second = first + 1; second < totalStarts; ++second)
			{
				const auto pSecond = GetHouseAtFixedStart(pScenario, second);
				if (!pSecond)
					continue;

				if ((first < playerStarts) == (second < playerStarts))
				{
					pFirst->Allies.Add(pSecond);
					pSecond->Allies.Add(pFirst);
				}
				else
				{
					pFirst->Allies.Remove(pSecond);
					pSecond->Allies.Remove(pFirst);
				}
			}
		}
	}

	bool HaveOppositeCooperativeStarts(const HouseClass* pFirst, const HouseClass* pSecond)
	{
		const auto pScenario = ScenarioClass::Instance;
		const auto& houseIndices = pScenario->HouseIndices;
		const auto first = std::find(std::begin(houseIndices), std::end(houseIndices), pFirst->ArrayIndex);
		const auto second = std::find(std::begin(houseIndices), std::end(houseIndices), pSecond->ArrayIndex);
		if (first == std::end(houseIndices) || second == std::end(houseIndices))
			return false;

		const int playerStarts = pScenario->NumCoopHumanStartSpots;
		return (first - std::begin(houseIndices) < playerStarts)
			!= (second - std::begin(houseIndices) < playerStarts);
	}

	bool HasActiveHumanPlayer()
	{
		for (const auto pPlayer : HouseClass::Array)
		{
			if (IsActiveHumanPlayer(pPlayer))
				return true;
		}

		return false;
	}

	bool HasActiveHumanAlly(const HouseClass* pHouse)
	{
		for (const auto pPlayer : HouseClass::Array)
		{
			if (IsActiveHumanPlayer(pPlayer) && pHouse->IsMutualAlly(pPlayer))
				return true;
		}

		return false;
	}

	bool HasOpponentInEnemyRange(const HouseClass* pHouse, const CooperativeStartRanges& ranges)
	{
		const auto pScenario = ScenarioClass::Instance;
		for (int i = ranges.PlayerStarts; i < ranges.TotalStarts; ++i)
		{
			const auto pOwner = HouseClass::Array.GetItemOrDefault(pScenario->HouseIndices[i]);
			if (IsActiveAIHouse(pOwner) && !pHouse->IsMutualAlly(pOwner))
				return true;
		}

		return false;
	}

	struct AIStartTeam
	{
		const HouseClass* Representative;
		int Unassigned = 0;
		bool HasPlayerStart = false;
		bool HasEnemyStart = false;

		bool FitsPlayerRange(int freeStarts) const
		{
			return !HasEnemyStart && Unassigned <= freeStarts;
		}

		bool FitsEnemyRange(int freeStarts) const
		{
			return !HasPlayerStart && Unassigned <= freeStarts;
		}
	};

	bool CanPlaceAITeams(std::span<const AIStartTeam> teams, int freePlayerStarts, int freeEnemyStarts)
	{
		if (teams.empty())
			return true;

		const auto& team = teams.front();
		const auto remaining = teams.subspan(1);

		// Its assigned starts are already reflected in the free counts.
		if (!team.Unassigned)
			return CanPlaceAITeams(remaining, freePlayerStarts, freeEnemyStarts);

		const bool canPlaceTeamInEnemyRange = team.FitsEnemyRange(freeEnemyStarts) && CanPlaceAITeams(remaining, freePlayerStarts, freeEnemyStarts - team.Unassigned);
		if (canPlaceTeamInEnemyRange)
			return true;

		const bool canPlaceTeamInPlayerRange = team.FitsPlayerRange(freePlayerStarts) && CanPlaceAITeams(remaining, freePlayerStarts - team.Unassigned, freeEnemyStarts);
		if (canPlaceTeamInPlayerRange)
			return true;

		return false;
	}

	// Reserve room for every team before assigning another house.
	std::optional<bool> TryChooseStartRangeForAITeams(const HouseClass* pHouse, const ScenarioClass* pScenario, const CooperativeStartRanges& ranges)
	{
		AIStartTeam allies { pHouse };
		std::vector<AIStartTeam> otherTeams;
		int totalUnassigned = 0;

		for (const auto pMember : HouseClass::Array)
		{
			if (!IsActiveAIHouse(pMember))
				continue;

			auto* pTeam = &allies;
			if (!pHouse->IsMutualAlly(pMember))
			{
				auto team = std::find_if(otherTeams.begin(), otherTeams.end(),
				[pMember](const AIStartTeam& team)
					{
						return pMember->IsMutualAlly(team.Representative);
					}
				);

				if (team == otherTeams.end())
					pTeam = &otherTeams.emplace_back(AIStartTeam { pMember });
				else
					pTeam = &*team;
			}

			// Use the existing per-house rules for overlapping alliances.
			for (const auto pOther : HouseClass::Array)
			{
				if (IsActiveAIHouse(pOther)
					&& pMember->IsMutualAlly(pOther) != pTeam->Representative->IsMutualAlly(pOther))
					return std::nullopt;
			}

			bool hasPlayerStart = false;
			bool hasEnemyStart = false;
			for (int i = 0; i < ranges.TotalStarts; ++i)
			{
				if (pScenario->HouseIndices[i] != pMember->ArrayIndex)
					continue;

				if (i < ranges.PlayerStarts)
					hasPlayerStart = true;
				else
					hasEnemyStart = true;
			}

			const bool isUnassigned = !hasPlayerStart && !hasEnemyStart;
			pTeam->HasPlayerStart |= hasPlayerStart;
			pTeam->HasEnemyStart |= hasEnemyStart;
			pTeam->Unassigned += isUnassigned;
			totalUnassigned += isUnassigned;
		}

		const int freePlayerStarts = ranges.FreePlayerStarts;
		const int freeEnemyStarts = ranges.FreeEnemyStarts;
		if (otherTeams.empty() || totalUnassigned > freePlayerStarts + freeEnemyStarts)
			return std::nullopt;

		const bool alliesFitEnemyRange = allies.FitsEnemyRange(freeEnemyStarts);
		const bool alliesFitPlayerRange = allies.FitsPlayerRange(freePlayerStarts);

		// In a two-team match, keep the teams on opposite sides whenever possible.
		if (otherTeams.size() == 1)
		{
			const auto& opponents = otherTeams.front();
			if (alliesFitEnemyRange && opponents.FitsPlayerRange(freePlayerStarts))
				return false;
			if (alliesFitPlayerRange && opponents.FitsEnemyRange(freeEnemyStarts))
				return true;
		}

		const bool canUseEnemyRange = alliesFitEnemyRange
			&& CanPlaceAITeams(otherTeams, freePlayerStarts, freeEnemyStarts - allies.Unassigned);
		const bool canUsePlayerRange = alliesFitPlayerRange
			&& CanPlaceAITeams(otherTeams, freePlayerStarts - allies.Unassigned, freeEnemyStarts);

		if (canUseEnemyRange && canUsePlayerRange)
			return HasOpponentInEnemyRange(pHouse, ranges);
		if (canUseEnemyRange || canUsePlayerRange)
			return canUsePlayerRange;

		return std::nullopt;
	}

	// A team's assigned starts anchor its remaining members to the same range.
	bool ShouldUsePlayerStartRangeForAITeam(const HouseClass* pHouse, const CooperativeStartRanges& ranges)
	{
		const auto pScenario = ScenarioClass::Instance;
		const auto usePlayerStarts = TryChooseStartRangeForAITeams(pHouse, pScenario, ranges);
		if (usePlayerStarts.has_value())
			return *usePlayerStarts;

		int alliedPlayerStarts = 0;
		int alliedEnemyStarts = 0;
		for (int i = 0; i < ranges.TotalStarts; ++i)
		{
			const int ownerIndex = pScenario->HouseIndices[i];
			const auto pOwner = HouseClass::Array.GetItemOrDefault(ownerIndex);
			if (!IsActiveAIHouse(pOwner) || !pHouse->IsMutualAlly(pOwner))
				continue;

			if (i < ranges.PlayerStarts)
				++alliedPlayerStarts;
			else
				++alliedEnemyStarts;
		}

		if (alliedPlayerStarts || alliedEnemyStarts)
			return alliedPlayerStarts > alliedEnemyStarts;

		if (HasOpponentInEnemyRange(pHouse, ranges))
			return true;

		// With no team assigned to either side yet, fit the whole team into the enemy range if possible.
		int teamSize = 0;
		for (const auto pOther : HouseClass::Array)
		{
			if (IsActiveAIHouse(pOther) && pHouse->IsMutualAlly(pOther))
				++teamSize;
		}

		return teamSize > ranges.FreeEnemyStarts && teamSize <= ranges.FreePlayerStarts;
	}

	bool ShouldUsePlayerStartRange(int houseIndex, const CooperativeStartRanges& ranges)
	{
		const auto pHouse = HouseClass::Array.GetItem(houseIndex);
		if (pHouse->IsHumanPlayer || HasActiveHumanAlly(pHouse))
			return true;

		if (HasActiveHumanPlayer())
			return false;

		return ShouldUsePlayerStartRangeForAITeam(pHouse, ranges);
	}

	bool SelectPlayerStartRange(int houseIndex, int waypointCount, const BYTE* pOccupied)
	{
		const auto pScenario = ScenarioClass::Instance;
		const int playerStarts = pScenario->NumCoopHumanStartSpots;
		const int maxStartingPoints = std::ssize(pScenario->HouseIndices);
		if (playerStarts < 0 || playerStarts > waypointCount || waypointCount > maxStartingPoints)
		{
			Debug::FatalErrorAndExit("Invalid co-op start ranges: %d player starts for %d available waypoints.\n",
				playerStarts, waypointCount);

			return false;
		}

		// Use all waypoints built by the game, including any it added.
		CooperativeStartRanges ranges { playerStarts, waypointCount };
		for (int i = 0; i < ranges.TotalStarts; ++i)
		{
			if (pOccupied[i])
				continue;

			if (i < ranges.PlayerStarts)
				++ranges.FreePlayerStarts;
			else
				++ranges.FreeEnemyStarts;
		}

		// The original search assumes there is a free waypoint in the selected range.
		if (ranges.FreePlayerStarts && ranges.FreeEnemyStarts)
			return ShouldUsePlayerStartRange(houseIndex, ranges);

		if (ranges.FreePlayerStarts || ranges.FreeEnemyStarts)
			return ranges.FreePlayerStarts != 0;

		Debug::FatalErrorAndExit("No free co-op starting waypoint for house %d.\n", houseIndex);
		return false;
	}
}

// Choose the original human or AI search in the waypoint-index path.
DEFINE_HOOK(0x5C2D23, MPCooperative_AssignStartingPositionIndex_SelectRange, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	enum { SearchHumanStarts = 0x5C2D55, SearchAIStarts = 0x5C2D90 };
	GET_STACK(int, houseIndex, STACK_OFFSET(0x10, 0x4));
	GET_STACK(const DynamicVectorClass<CellStruct>*, pWaypoints, STACK_OFFSET(0x10, 0x8));
	GET(const BYTE*, pOccupied, EDI);

	return SelectPlayerStartRange(houseIndex, pWaypoints->Count, pOccupied)
		? SearchHumanStarts
		: SearchAIStarts;
}

// Choose the original human or AI search in the starting-cell path.
DEFINE_HOOK(0x5C2E02, MPCooperative_AssignStartingPositionCell_SelectRange, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	enum { SearchHumanStarts = 0x5C2E39, SearchAIStarts = 0x5C2E9D };
	GET_STACK(int, houseIndex, STACK_OFFSET(0xC, 0x8));
	GET(const DynamicVectorClass<CellStruct>*, pWaypoints, EDX);
	GET(const BYTE*, pOccupied, ESI);

	return SelectPlayerStartRange(houseIndex, pWaypoints->Count, pOccupied)
		? SearchHumanStarts
		: SearchAIStarts;
}

// Apply the fixed teams before the game looks for starts for the remaining houses.
DEFINE_HOOK(0x5C2F04, MPCooperative_AssignBaseCells_AllyFixedStarts, 0x6)
{
	if (!Spawner::Enabled)
		return 0;

	LEA_STACK(const DynamicVectorClass<CellStruct>*, pWaypoints, STACK_OFFSET(0x2C, -0x18));
	ApplyFixedCooperativeStartAlliances(pWaypoints->Count);
	return 0;
}

// Keep AI teammates and opposing AI apart during the stock alliance pass.
DEFINE_HOOK(0x5C343C, MPCooperative_AllyTeams_SkipOpposingAI, 0x6)
{
	if (!Spawner::Enabled)
		return 0;

	enum { Continue = 0x0, NextHouse = 0x5C34A0 };
	GET(const HouseClass*, pFirst, EDI);
	GET(const HouseClass*, pSecond, ESI);
	return HaveOppositeCooperativeStarts(pFirst, pSecond)
		? NextHouse
		: Continue;
}

// Keep fixed teams after the game adds its usual co-op alliances.
DEFINE_HOOK(0x5C34D7, MPCooperative_AllyTeams_KeepFixedStarts, 0x5)
{
	if (!Spawner::Enabled)
		return 0;

	ApplyFixedCooperativeStartAlliances(std::ssize(ScenarioClass::Instance->HouseIndices));
	return 0;
}

// Skip observers so they do not take a starting position in co-op.
DEFINE_HOOK(0x5C2F53, MPCooperative_AssignBaseCells_SkipObserver, 0x6)
{
	if (!Spawner::Enabled)
		return 0;

	enum { Continue = 0x0, NextHouse = 0x5C3078 };
	GET(const HouseClass*, pHouse, EDI);

	// StartingPoint is set to -1 for observers before starts are assigned.
	return pHouse->IsHumanPlayer && pHouse->StartingPoint == -1
		? NextHouse
		: Continue;
}

#pragma endregion Cooperative
