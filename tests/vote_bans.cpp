// Standalone test. Build with cl /EHsc /Icommon /Ipublic tests/vote_bans.cpp.
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "../dlls/player_bans.h"
#include <cassert>
#include <string>
#include <vector>

static std::vector<std::string> removed;

static void CaptureRemoval( const char *authId )
{
	removed.emplace_back( authId );
}

int main()
{
	CPlayerBanList bans;
	const double now = 100;

	// The vote manager reuses its target buffer between votes.
	char target[] = "vote1";
	assert( bans.Add( target, 60, true, now ) );
	target[4] = '2';
	assert( bans.Add( "admin", 60, false, now ) );
	assert( bans.Add( target, 60, true, now ) );
	assert( bans.Add( target, 120, true, now ) );
	assert( bans.Add( "automatic", 60, false, now ) );
	assert( bans.Add( "permanent", 0, true, now ) );

	// A vote and a protected ban can refer to the same engine ID in either order.
	assert( !bans.Add( "ADMIN", 60, true, now ) );
	assert( !bans.Add( "permanent", 60, true, now ) );
	assert( bans.Add( "promoted", 60, true, now ) );
	assert( bans.Add( "promoted", 120, false, now ) );
	assert( bans.Add( "manual", 60, true, now ) );
	bans.Remove( "manual" );
	assert( bans.Add( "expired", 1, true, now ) );
	assert( bans.Add( "expired_admin", 1, false, now ) );
	assert( bans.Add( "admin_permanent", 0, false, now ) );
	assert( !bans.Add( "admin_permanent", 30, true, now ) );

	bans.RemoveTemporaryVotes( now + 1, CaptureRemoval );
	bans.RemoveTemporaryVotes( now + 1, CaptureRemoval );
	assert( 2 == removed.size() );
	assert( "vote1" == removed[0] && "vote2" == removed[1] );
	assert( 5 == bans.Entries().size() );
	assert( bans.IsBanned( "admin_permanent", now + 3600 ) );
	assert( bans.IsBanned( "admin", now + 1 ) && bans.IsBanned( "automatic", now + 1 ) );
	assert( !bans.IsBanned( "admin", now + 60 ) );
	assert( bans.IsBanned( "promoted", now + 60 ) && bans.IsBanned( "permanent", now + 3600 ) );
	bans.Clear();
	assert( bans.Entries().empty() );
	return 0;
}
