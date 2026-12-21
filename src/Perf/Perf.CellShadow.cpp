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

// Tactical::GetOcclusion (0x6D8700, TacticalClass::GetOcclusion): the shroud edge shape of a cell,
// from the shroud bits of the cell and its eight neighbours. Units call it for a ring of cells
// around themselves whenever they move or change height, so hovering jumpjets call it hundreds of
// times a frame each. The original makes nine out-of-line MapClass::operator[] calls and rebuilds
// each neighbour coordinate through the stack; this does the same lookups inline.
//
// Exactness: the same cells are looked up in the same order through MapClass::GetCellAt, which, like
// operator[] (0x5657A0), stamps the coordinates of a cell outside the map into InvalidCell. The
// caller's CellStruct is read again for every neighbour, as the original does, since it can be
// InvalidCell's own MapCoords. The result is the same sign-extended int.

#include <CellClass.h>
#include <MapClass.h>
#include <TacticalClass.h>

#include <Utilities/Macro.h>

#include <type_traits>

namespace
{
	// Shroud shape frame for each combination of uncovered neighbours (0x7F4194).
	const signed char* const ShadowFrames = reinterpret_cast<const signed char*>(0x7F4194);

	struct Neighbour
	{
		short X, Y;
		int Bit;
	};

	// In the original's lookup order.
	constexpr Neighbour Neighbours[] = {
		{ -1, -1, 0x40 }, { 0, -1, 0x80 }, { 1, -1, 0x01 },
		{ -1, 0, 0x20 }, { 1, 0, 0x02 },
		{ -1, 1, 0x10 }, { 0, 1, 0x08 }, { 1, 1, 0x04 },
	};

	template <typename Flags>
	__forceinline int ShadowOf(const volatile CellStruct& cell, Flags CellClass::* field,
		std::type_identity_t<Flags> covered, std::type_identity_t<Flags> seen)
	{
		const Flags centre = MapClass::Instance.GetCellAt(CellStruct { cell.X, cell.Y })->*field;
		if (!(centre & seen))
			return (centre & covered) ? -1 : -2;

		int index = 0;
		for (auto const& neighbour : Neighbours)
		{
			const CellStruct at { static_cast<short>(cell.X + neighbour.X), static_cast<short>(cell.Y + neighbour.Y) };
			if (!(MapClass::Instance.GetCellAt(at)->*field & seen))
				index |= neighbour.Bit;
		}

		return ShadowFrames[index];
	}
}

class TacticalClassPerf final : public TacticalClass
{
	static __forceinline int ComputeShroudFrame(const volatile CellStruct& cell)
	{
		return ShadowOf(cell, &CellClass::AltFlags, AltCellFlags::Clear, AltCellFlags::Mapped);
	}

	static __forceinline int ComputeFogFrame(const volatile CellStruct& cell)
	{
		return ShadowOf(cell, &CellClass::Flags, CellFlags::CenterRevealed | CellFlags::EdgeRevealed, CellFlags::EdgeRevealed);
	}

public:
	// The original callers pass a flag on the stack, so both fixed-mode entries keep that slot.
	int GetShroudFrame(const volatile CellStruct& cell, bool useShroudFrame = false) const
	{
		return ComputeShroudFrame(cell);
	}

	int GetFogFrame(const volatile CellStruct& cell, bool useShroudFrame = true) const
	{
		return ComputeFogFrame(cell);
	}

	int GetOcclusion(const volatile CellStruct& cell, bool useShroudFrame) const
	{
		if (!useShroudFrame) [[likely]]
			return ComputeShroudFrame(cell);

		return ComputeFogFrame(cell);
	}
};

// Keep the original entry point available for callers in other DLLs.
DEFINE_FUNCTION_JUMP(LJMP, 0x6D8700, TacticalClassPerf::GetOcclusion);

// The original shroud callers pass false.
DEFINE_FUNCTION_JUMP(CALL, 0x480202, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A98FD, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A99F5, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9A8B, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9D09, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4AA08E, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4AA14A, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4AA1E1, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x567F27, TacticalClassPerf::GetShroudFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x578232, TacticalClassPerf::GetShroudFrame);

// The original fog callers pass true.
DEFINE_FUNCTION_JUMP(CALL, 0x48023E, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9935, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9B32, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9BC8, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9D41, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9E16, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9EDA, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4A9F75, TacticalClassPerf::GetFogFrame);
DEFINE_FUNCTION_JUMP(CALL, 0x4ACD0B, TacticalClassPerf::GetFogFrame);
