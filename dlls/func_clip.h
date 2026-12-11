#ifndef FUNC_CLIP_H
#define FUNC_CLIP_H

class CFuncClip : public CBaseEntity
{
public:
	void Spawn( void );
	void Use( CBaseEntity *activator, CBaseEntity *caller, USE_TYPE useType, float value );
	void Touch( CBaseEntity *other );
	void EXPORT CallTouch( CBaseEntity *other ) { Touch( other ); }

private:
	void EnableClip( void );
	void DeActivate( void );

	bool m_bMonsterClip;
	bool m_bActive;
};

#endif
