// Standalone regression test: c++ -std=c++11 -O2 tests/node_routes.cpp -o node_routes
#include "../dlls/node_routes.h"
#include <cassert>
#include <cstdlib>
#include <random>

using namespace NodeRoutes;

static void CheckRow( const short *row, int count, int source )
{
	const auto bytes = Encode( row, count, source );
	assert( !bytes.empty() );
	for ( int dest = 0; dest < count; ++dest )
		assert( row[dest] == Decode( bytes.data(), int(bytes.size()), count, source, dest ) );
}

static void CheckShortestPaths()
{
	const int count = 32;
	const int unreachable = 1000000;
	std::mt19937 random( 198 );
	for ( int trial = 0; trial < 20; ++trial )
	{
		Incoming links( count );
		for ( int i = 0; i < count * 4; ++i )
		{
			int from = random() % count;
			int to = random() % count;
			links[to].push_back( { from, float(random() % 10), unsigned(random() % 256) } );
		}

		for ( unsigned mask = 1; mask <= 128; mask <<= 1 )
		{
			int cost[count][count], distance[count][count];
			for ( int i = 0; i < count; ++i )
			{
				for ( int j = 0; j < count; ++j )
					cost[i][j] = i == j ? 0 : unreachable;
			}
			for ( int to = 0; to < count; ++to )
			{
				for ( const auto &edge : links[to] )
					if ( edge.mask & mask )
						cost[edge.from][to] = std::min( cost[edge.from][to], int(edge.weight) );
			}
			for ( int i = 0; i < count; ++i )
				std::copy( cost[i], cost[i] + count, distance[i] );
			for ( int k = 0; k < count; ++k )
				for ( int i = 0; i < count; ++i )
					for ( int j = 0; j < count; ++j )
						distance[i][j] = std::min( distance[i][j], distance[i][k] + distance[k][j] );

			short table[count * count];
			BuildTable( links, mask, table );
			for ( int from = 0; from < count; ++from )
			{
				CheckRow( table + from * count, count, from );
				for ( int to = 0; to < count; ++to )
				{
					if ( distance[from][to] == unreachable )
					{
						assert( from == table[from * count + to] );
						continue;
					}
					int sum = 0, at = from;
					for ( int hops = 0; at != to; ++hops )
					{
						assert( hops < count );
						int next = table[at * count + to];
						assert( next >= 0 && next < count && cost[at][next] < unreachable );
						sum += cost[at][next];
						at = next;
					}
					assert( distance[from][to] == sum );
				}
			}
		}
	}
}

static void CheckWideFrontier()
{
	// Even the last queued branch must be expanded to reach its predecessor.
	const int width = 160;
	const int count = 2 * width + 1;
	Incoming links( count );
	for ( int i = 1; i <= width; ++i )
	{
		links[0].push_back( { i, 1, 1 } );
		links[i].push_back( { i + width, 1, 1 } );
	}
	std::vector<short> table( count * count );
	BuildTable( links, 1, table.data() );
	for ( int i = 1; i <= width; ++i )
		assert( i == table[(i + width) * count] );
}

static void CheckLargeGraphs()
{
	const int count = 513;
	Incoming star( count );
	for ( int i = 1; i < count; ++i )
	{
		star[0].push_back( { i, 1, 1 } );
		star[i].push_back( { 0, 1, 1 } );
	}
	std::vector<short> table( count * count );
	BuildTable( star, 1, table.data() );
	for ( int i = 1; i < count; ++i )
		for ( int j = 1; j < count; ++j )
			assert( (i == j ? i : 0) == table[i * count + j] );
	assert( Encode( &table[256 * count], count, 256 ).empty() );

	Neighbors chain( count );
	for ( int i = 1; i < count; ++i )
	{
		int a = (i - 1) * 256 % count, b = i * 256 % count;
		chain[a].push_back( b );
		chain[b].push_back( a );
	}
	const auto number = Renumber( chain );
	Incoming sorted( count ), ring( count );
	for ( int i = 0; i < count; ++i )
	{
		for ( int j : chain[i] )
		{
			assert( std::abs( number[i] - number[j] ) == 1 );
			sorted[number[j]].push_back( { number[i], 1, 1 } );
		}
		ring[(i + 1) % count].push_back( { i, 1, 1 } );
	}
	for ( const auto *graph : { &sorted, &ring } )
	{
		BuildTable( *graph, 1, table.data() );
		for ( int i = 0; i < count; ++i )
			CheckRow( &table[i * count], count, i );
	}
}

int main()
{
	std::vector<short> row( 300, 299 );
	for ( int i = 0; i < 128; ++i )
		row[i] = i;
	CheckRow( row.data(), 300, 299 );
	for ( short offset : { -128, 127 } )
	{
		std::fill( row.begin(), row.end(), short(150 + offset) );
		CheckRow( row.data(), 300, 150 );
	}
	std::fill( row.begin(), row.end(), 278 );
	assert( Encode( row.data(), 300, 150 ).empty() );
	const signed char truncated[] = { 0 };
	assert( 3 == Decode( truncated, 1, 10, 3, 5 ) );
	CheckShortestPaths();
	CheckWideFrontier();
	CheckLargeGraphs();
}
