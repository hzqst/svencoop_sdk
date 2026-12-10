/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
#ifndef CUSTOMENTITY_H
#define CUSTOMENTITY_H

// Custom Entities

// Start/End Entity is encoded as 12 bits of entity index, and 4 bits of attachment (4:12)
#define BEAM_ENTITY_MASK			0x0FFF
#define BEAM_ATTACHMENT_MASK		0x0F
#define BEAM_ATTACHMENT_SHIFT	12
#define BEAM_PACKED_ATTACHMENT_MASK	0xF000

#define BEAMENT_ENTITY(x)		((x)&BEAM_ENTITY_MASK)
#define BEAMENT_ATTACHMENT(x)	(((x)>>BEAM_ATTACHMENT_SHIFT)&BEAM_ATTACHMENT_MASK)

// Beam types, encoded as a byte
#define BEAM_TYPE_MASK		0x0F
#define BEAM_FLAGS_MASK		0xF0

enum 
{
	BEAM_POINTS = 0,
	BEAM_ENTPOINT,
	BEAM_ENTS,
	BEAM_HOSE,
};

#define BEAM_FSINE		0x10
#define BEAM_FSOLID		0x20
#define BEAM_FSHADEIN	0x40
#define BEAM_FSHADEOUT	0x80

#endif	//CUSTOMENTITY_H
