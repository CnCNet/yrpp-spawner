/**
*  yrpp-spawner
*
*  Copyright(C) 2027-present CnCNet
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

#include <Utilities/Macro.h>

// Tactical::Draw_Pixel_Effects only draws effects on water or cells with a
// nonzero Tiberium value. Check AltCellFlags::NoFog first and call
// Is_Shrouded only for cells that qualify for an effect.
//
// Adding one to the copy of CellClass::Overlay in EDI turns OVERLAY_NONE (-1)
// into zero, skipping Tiberium_Value. Mods can place resources on water, so
// keep the actual value in EDI for effect selection at 0x6D7AA2.
// Author: Belonit
DEFINE_PATCH(0x6D7A46,
	0xF6, 0x86, 0x2C, 0x01, 0x00, 0x00, 0x10, // test byte ptr [esi+12Ch], 10h (CellClass::AltFlags & AltCellFlags::NoFog)
	0x74, 0x11,                               // jz  .skipCell
	0x8B, 0x7E, 0x44,                         // mov edi, [esi+44h]            (CellClass::Overlay)
	0x83, 0xC7, 0x01,                         // add edi, 1
	0x75, 0x0E,                               // jnz .tiberiumValue

	// .checkWater: (0x6D7A57)
	0x83, 0xBE, 0xEC, 0x00, 0x00, 0x00, 0x02, // cmp dword ptr [esi+0ECh], 2   (CellClass::Land == LAND_WATER)
	0x74, 0x12,                               // je  .checkShroud

	// .skipCell: (0x6D7A60)
	0xE9, 0x53, 0x01, 0x00, 0x00,             // jmp 0x6D7BB8                  (next cell)

	// .tiberiumValue: (0x6D7A65)
	0x8B, 0xCE,                               // mov ecx, esi
	0xE8, 0xB4, 0xD5, 0xDA, 0xFF,             // call 0x485020                 (CellClass::Tiberium_Value)
	0x8B, 0xF8,                               // mov edi, eax
	0x85, 0xFF,                               // test edi, edi
	0x74, 0xE5,                               // jz  .checkWater

	// .checkShroud: (0x6D7A72)
	0x8B, 0xCE,                               // mov ecx, esi
	0xE8, 0xD7, 0xFE, 0xDA, 0xFF,             // call 0x487950                 (CellClass::Is_Shrouded)
	0x84, 0xC0,                               // test al, al
	0x75, 0xE3                                // jnz .skipCell
);
