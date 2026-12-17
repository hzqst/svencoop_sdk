#ifndef PLAYER_BANS_H
#define PLAYER_BANS_H

#include "Platform.h"
#include <list>
#include <string>

class CPlayerBanList
{
public:
	struct Ban
	{
		std::string authId;
		double expires;
		bool temporaryVote;

		bool IsPermanent() const { return expires == 0; }
		bool IsActive( double now ) const { return IsPermanent() || expires > now; }
	};

	bool Add( const char *authId, float seconds, bool fromVote, double now )
	{
		if ( !authId || !*authId )
			return false;

		const bool temporaryVote = fromVote && seconds > 0;
		const double expires = seconds > 0 ? now + seconds : 0;
		auto entry = Find( authId );
		if ( entry != m_Bans.end() )
		{
			// removeid acts on the whole ID, so a vote must not supersede a protected ban.
			if ( entry->IsActive( now ) && !entry->temporaryVote && temporaryVote )
				return false;
			if ( entry->IsPermanent() && seconds > 0 )
				return false;

			entry->expires = expires;
			entry->temporaryVote = temporaryVote;
			return true;
		}

		// The vote manager and player slots reuse their auth ID buffers.
		m_Bans.push_back( { authId, expires, temporaryVote } );
		return true;
	}

	void Remove( const char *authId )
	{
		auto entry = Find( authId );
		if ( entry != m_Bans.end() )
			m_Bans.erase( entry );
	}

	bool IsBanned( const char *authId, double now )
	{
		auto entry = Find( authId );
		if ( entry == m_Bans.end() )
			return false;
		if ( entry->IsActive( now ) )
			return true;

		m_Bans.erase( entry );
		return false;
	}

	void RemoveTemporaryVotes( double now, void ( *removeId )( const char * ) )
	{
		for ( auto it = m_Bans.begin(); it != m_Bans.end(); )
		{
			if ( !it->IsActive( now ) )
			{
				it = m_Bans.erase( it );
				continue;
			}

			if ( !it->temporaryVote )
			{
				++it;
				continue;
			}

			removeId( it->authId.c_str() );
			it = m_Bans.erase( it );
		}
	}

	const std::list<Ban> &Entries() const { return m_Bans; }
	void Clear() { m_Bans.clear(); }

private:
	std::list<Ban>::iterator Find( const char *authId )
	{
		for ( auto it = m_Bans.begin(); it != m_Bans.end(); ++it )
		{
			if ( !stricmp( it->authId.c_str(), authId ) )
				return it;
		}
		return m_Bans.end();
	}

	std::list<Ban> m_Bans;
};

#endif
