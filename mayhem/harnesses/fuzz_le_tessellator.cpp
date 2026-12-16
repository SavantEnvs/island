// Fuzz le_tessellator: caller-supplied polylines triangulated by either back end (libtess2 or
// mapbox earcut), selected with the module's own option bits.
//
// Input layout: byte 0 = options (earcut / constrained Delaunay / reverse contours / winding rule);
// then repeated [count byte][count * (float x, float y)] polylines until the input is used up.
#include "fuzz_common.h"
#include "le_tessellator.h"
#include "glm/vec2.hpp"
#include <vector>

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	if ( size < 1 ) return -1;
	using T        = le_tessellator_api::le_tessellator_interface_t;
	auto const& ti = le_tessellator::le_tessellator_i;

	uint8_t  o       = data[ 0 ];
	uint64_t winding[] = { T::eWindingOdd, T::eWindingNonzero, T::eWindingPositive, T::eWindingNegative, T::eWindingAbsGeqTwo };
	uint64_t options = ( o & 7 ) | winding[ ( o >> 3 ) % 5 ];

	le_tessellator_o* t = ti.create();
	ti.set_options( t, options );

	size_t pos = 1;
	int    polylines = 0;
	while ( pos < size && polylines++ < 32 ) {
		size_t count = data[ pos++ ];
		size_t avail = ( size - pos ) / 8;
		if ( count > avail ) count = avail;
		std::vector<glm::vec2> pts( count );
		if ( count ) memcpy( pts.data(), data + pos, count * 8 );
		pos += count * 8;
		ti.add_polyline( t, pts.data(), count );
	}

	if ( ti.tessellate( t ) ) {
		le_tessellator_api::IndexType const* idx = nullptr;
		size_t                               ni  = 0;
		glm::vec2 const*                     v   = nullptr;
		size_t                               nv  = 0;
		ti.get_indices( t, &idx, &ni );
		ti.get_vertices( t, &v, &nv );
		volatile float acc = 0;
		for ( size_t i = 0; i < ni; i++ ) {
			if ( idx[ i ] < nv ) acc += v[ idx[ i ] ].x;
		}
	}
	ti.reset( t );
	ti.destroy( t );
	return 0;
}
