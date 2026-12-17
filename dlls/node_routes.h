#pragma once

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <queue>
#include <utility>
#include <vector>

namespace NodeRoutes
{
using Neighbors = std::vector<std::vector<int>>;

// Reverse Cuthill-McKee on the undirected graph. Keep each component contiguous.
inline std::vector<int> Renumber( Neighbors &neighbors )
{
	const int count = int(neighbors.size());
	for ( auto &list : neighbors )
	{
		std::sort( list.begin(), list.end() );
		list.erase( std::unique( list.begin(), list.end() ), list.end() );
	}
	auto lowerDegree = [&]( int a, int b ) {
		if ( neighbors[a].size() != neighbors[b].size() )
			return neighbors[a].size() < neighbors[b].size();
		return a < b;
	};
	std::vector<int> roots;
	for ( int i = 0; i < count; ++i )
	{
		roots.push_back( i );
		std::sort( neighbors[i].begin(), neighbors[i].end(), lowerDegree );
	}
	std::sort( roots.begin(), roots.end(), lowerDegree );

	std::vector<int> order, number( count, -1 );
	for ( int root : roots )
	{
		if ( number[root] != -1 )
			continue;
		const int start = int(order.size());
		order.push_back( root );
		number[root] = start;
		for ( int i = start; i < int(order.size()); ++i )
		{
			for ( int next : neighbors[order[i]] )
			{
				if ( number[next] == -1 )
				{
					number[next] = int(order.size());
					order.push_back( next );
				}
			}
		}
		for ( int i = start; i < int(order.size()); ++i )
			number[order[i]] = start + int(order.size()) - 1 - i;
	}
	return number;
}

struct Edge
{
	int from;
	float weight;
	unsigned mask;
};
using Incoming = std::vector<std::vector<Edge>>;
using Entry = std::pair<double, int>;
using Queue = std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>>;

// One reverse Dijkstra per destination. Each next hop points to an already
// settled node in the same tree, even for directed links with zero cost.
inline void BuildTable( const Incoming &links, unsigned mask, short *table )
{
	const int count = int(links.size());
	std::vector<double> distance( count );
	for ( int dest = 0; dest < count; ++dest )
	{
		for ( int from = 0; from < count; ++from )
			table[from * count + dest] = short(from);
		std::fill( distance.begin(), distance.end(), -1.0 );
		distance[dest] = 0;
		Queue queue;
		queue.emplace( 0, dest );
		while ( !queue.empty() )
		{
			const Entry entry = queue.top();
			queue.pop();
			const int next = entry.second;
			if ( entry.first > distance[next] )
				continue;
			for ( const Edge &edge : links[next] )
			{
				if ( !(edge.mask & mask) )
					continue;
				const double cost = entry.first + edge.weight;
				if ( distance[edge.from] < 0 || cost < distance[edge.from] )
				{
					distance[edge.from] = cost;
					table[edge.from * count + dest] = short(next);
					queue.emplace( cost, edge.from );
				}
			}
		}
	}
}

using Bytes = std::vector<signed char>;

// v16 encodes a run of direct destinations as -length, or a repeated
// next hop as (length - 1, signed offset). An empty result means no fit.
inline Bytes Encode( const short *row, int count, int source )
{
	Bytes bytes;
	for ( int i = 0; i < count; )
	{
		int end = i + 1;
		if ( row[i] == i )
		{
			while ( end < count && end - i < SCHAR_MAX && row[end] == end )
				++end;
			bytes.push_back( static_cast<signed char>( i - end ) );
		}
		else
		{
			int offset = row[i] - source;
			if ( offset < SCHAR_MIN )
				offset += count;
			else if ( offset > SCHAR_MAX )
				offset -= count;
			if ( offset < SCHAR_MIN || offset > SCHAR_MAX )
				return {};
			while ( end < count && end - i <= SCHAR_MAX && row[end] == row[i] )
				++end;
			bytes.push_back( static_cast<signed char>( end - i - 1 ) );
			bytes.push_back( static_cast<signed char>( offset ) );
		}
		i = end;
	}
	return bytes;
}

inline int Decode( const signed char *bytes, int size, int count, int source, int dest )
{
	int remaining = dest;
	for ( int i = 0; i < size; )
	{
		const int code = bytes[i++];
		if ( code < 0 )
		{
			if ( remaining < -code )
				return dest;
			remaining += code;
		}
		else
		{
			if ( i == size )
				return source;
			const int offset = bytes[i++];
			if ( remaining <= code )
			{
				int next = source + offset;
				if ( next < 0 ) next += count;
				else if ( next >= count ) next -= count;
				return next >= 0 && next < count ? next : source;
			}
			remaining -= code + 1;
		}
	}
	return source;
}
}
