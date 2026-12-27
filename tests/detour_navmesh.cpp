// Standalone regression test
// c++ -std=c++11 -m32 tests/detour_navmesh.cpp dlls/nav/DetourNavMesh.cpp -o detour_navmesh
#ifdef NDEBUG
#error This test requires assertions.
#endif

#include "../dlls/nav/DetourNavMesh.h"
#include <cassert>

static_assert(sizeof(dtNavMeshParams) == 28, "mesh parameters");
static_assert(sizeof(dtPoly) == 32, "polygon stride");
static_assert(sizeof(dtNode) == 28, "node stride");
static_assert(sizeof(void*) != 4 || sizeof(dtMeshTile) == 60, "i386 tile stride");
static_assert(sizeof(void*) != 4 || sizeof(dtNavMesh) == 84, "i386 navmesh layout");
static_assert(sizeof(void*) != 4 || sizeof(dtNodePool) == 24, "i386 node pool layout");

static dtMeshTile tiles[3];
static dtMeshTile *buckets[2];
static unsigned short firstNode[2] = { 1, 2 };
static unsigned short nextNode[3] = { 2, 1, 0 };

// The SDK only declares the constructors and destructors. Bind the standalone
// test to a fixed set of tiles, hash buckets and node chains.
dtNavMesh::dtNavMesh()
	: m_params{}, m_orig{ 10, 0, 20 }, m_tileWidth(10), m_tileHeight(20), m_maxTiles(3),
	  m_tileLutSize(2), m_tileLutMask(1), m_posLookup(buckets), m_nextFree(nullptr),
	  m_tiles(tiles), m_saltBits(12), m_tileBits(8), m_polyBits(12)
{
}

dtNavMesh::~dtNavMesh() = default;

dtNodePool::dtNodePool(int maxNodes, int hashSize)
	: m_nodes(nullptr), m_first(firstNode), m_next(nextNode), m_maxNodes(maxNodes),
	  m_hashSize(hashSize), m_nodeCount(2)
{
}

dtNodePool::~dtNodePool() = default;

static void TestReferences(const dtNavMesh& mesh)
{
	const dtMeshTile *tile = nullptr;
	const dtPoly *poly = nullptr;
	assert(0 == mesh.getTileRef(nullptr));
	assert(0x300000u == mesh.getTileRef(&tiles[0]));
	assert(0x301000u == mesh.getTileRef(&tiles[1]));
	const dtPolyRef ref = mesh.getPolyRefBase(&tiles[1]) | 1;
	assert(DT_SUCCESS == mesh.getTileAndPolyByRef(ref, &tile, &poly));
	assert(&tiles[1] == tile && &tiles[1].polys[1] == poly);
	assert(DT_FAILURE == mesh.getTileAndPolyByRef(0, &tile, &poly));
	assert(DT_INVALID_STATE == mesh.getTileAndPolyByRef(0x201001u, &tile, &poly)); // stale salt
	assert(DT_INVALID_STATE == mesh.getTileAndPolyByRef(0x303001u, &tile, &poly)); // tile out of range
	assert(DT_INVALID_STATE == mesh.getTileAndPolyByRef(0x302001u, &tile, &poly)); // unloaded tile
	assert(DT_INVALID_STATE == mesh.getTileAndPolyByRef(0x301002u, &tile, &poly)); // polygon out of range
}

static void TestCoordinates(const dtNavMesh& mesh)
{
	const float pos[] = { 9, 0, 45 };
	int x, y;
	mesh.calcTileLoc(pos, &x, &y);
	assert(-1 == x && 1 == y);
	tiles[1].header->tileX = x;
	tiles[1].header->tileY = y;
	buckets[0] = &tiles[1];
	const dtMeshTile *result = nullptr;
	assert(0 == mesh.getTilesAt(x, y, &result, 0));
	assert(1 == mesh.getTilesAt(x, y, &result, 1));
	assert(&tiles[1] == result);
	assert(0 == mesh.getTilesAt(x + 2, y, &result, 1));
}

static void TestLinks(dtNavMesh& mesh, dtMeshTile& tile)
{
	dtLink links[4]{};
	tile.links = links;
	for (unsigned int i = 0; i < 3; ++i)
		links[i].next = i + 1;
	links[3].next = DT_NULL_LINK;
	dtPoly& ground = tile.polys[0];
	ground.areaAndType = 5; // Ground with a nonzero area ID.
	ground.neighbCnt = 3;
	ground.refs[0] = 0;
	ground.refs[1] = DT_EXT_LINK | 1;
	ground.refs[2] = 2;
	dtPoly& offMesh = tile.polys[1];
	offMesh.areaAndType = (DT_POLYTYPE_OFFMESH << 6) | 5;
	offMesh.neighbCnt = 1;
	offMesh.refs[0] = 1;
	mesh.connectIntLinks(&tile);
	assert(1 == tile.firstLink && 0 == ground.firstLink);
	assert(DT_NULL_LINK == offMesh.firstLink);
	assert(0x301001u == links[0].ref && 2 == links[0].edge);
	assert(0xff == links[0].internal && DT_NULL_LINK == links[0].next);

	// An external link to another tile must survive removing tile zero.
	tile.firstLink = 3;
	links[0].next = 1;
	links[1].ref = mesh.getTileRef(&tiles[0]);
	links[2].ref = mesh.getTileRef(&tiles[2]);
	links[2].next = DT_NULL_LINK;
	mesh.unconnectExtLinks(&tile, &tiles[0]);
	assert(2 == links[0].next && DT_NULL_LINK == links[2].next);
	assert(1 == tile.firstLink && 3 == links[1].next);
	tile.links = nullptr;
}

int main()
{
	dtNavMesh mesh;
	dtMeshHeader header{};
	dtPoly polys[2]{};
	header.polyCount = 2;
	tiles[0].salt = tiles[1].salt = tiles[2].salt = 3;
	tiles[1].header = &header;
	tiles[1].polys = polys;
	TestReferences(mesh);
	TestCoordinates(mesh);
	TestLinks(mesh, tiles[1]);
	assert(20 == mesh.getTileStateSize(&tiles[1]));

	dtNodePool pool(3, 2);
	pool.clear();
	assert(0xffff == firstNode[0] && 0xffff == firstNode[1]);
	assert(2 == nextNode[0] && 1 == nextNode[1] && 0 == nextNode[2]);
}
