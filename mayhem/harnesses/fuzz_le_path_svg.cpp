// Fuzz le_path: the simplified-SVG path-string parser (le_path_i.add_from_simplified_svg), then the
// geometry passes the parsed path feeds: flatten/trace/resample, polyline queries, offset outlines
// and thick-contour tessellation.
//
// Input layout: byte 0 selects the post-processing pass and stroke options, bytes 1..4 a float
// parameter (tolerance / resolution / interval); the rest is the SVG path string.
#include "fuzz_common.h"
#include "le_path.h"
#include <cmath>
#include "glm/vec2.hpp"
#include <vector>

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	if ( size < 5 ) return -1;
	uint8_t mode = data[ 0 ];
	float   param;
	memcpy( &param, data + 1, 4 );
	std::string svg( reinterpret_cast<char const*>( data + 5 ), size - 5 );

	auto const& pi = le_path::le_path_i;
	le_path_o*  p  = pi.create();
	pi.add_from_simplified_svg( p, svg.c_str() );

	// Keep the pass parameter in a range the API documents as meaningful (pixel tolerances,
	// sample counts); unbounded values only make the pass allocate without limit.
	float fparam = std::isfinite( param ) ? std::fmod( std::fabs( param ), 64.f ) : 1.f;
	if ( fparam < 0.01f ) fparam = 0.01f;

	switch ( mode & 3 ) {
	case 0: pi.flatten( p, fparam ); break;
	case 1: pi.trace( p, 1 + size_t( fparam ) * 4 ); break;
	case 2: pi.resample( p, fparam ); break;
	case 3:
		if ( mode & 4 ) pi.hobby( p );
		pi.flatten( p, 0.25f );
		break;
	}

	size_t num_polylines = pi.get_num_polylines( p );
	for ( size_t i = 0; i < num_polylines && i < 64; i++ ) {
		size_t n = 0;
		pi.get_vertices_for_polyline( p, i, nullptr, &n );
		std::vector<float2> v( n + 1 );
		pi.get_vertices_for_polyline( p, i, v.data(), &n );
		size_t nt = 0;
		pi.get_tangents_for_polyline( p, i, nullptr, &nt );
		std::vector<float2> t( nt + 1 );
		pi.get_tangents_for_polyline( p, i, t.data(), &nt );
		float d = 0;
		pi.get_polyline_distance( p, i, &d );
		float2 r;
		pi.get_polyline_at_pos_interpolated( p, i, 0.5f, &r );
		pi.get_polyline_tangent_at_pos_interpolated( p, i, 0.25f, &r );
	}
	float total = 0;
	pi.get_polylines_total_distance( p, &total );

	size_t num_contours = pi.get_num_contours( p );
	for ( size_t c = 0; c < num_contours && c < 16; c++ ) {
		size_t nl = 0, nr = 0;
		pi.generate_offset_outline_for_contour( p, c, 4.f, 0.5f, nullptr, &nl, nullptr, &nr );
		std::vector<float2> l( nl + 1 ), r( nr + 1 );
		pi.generate_offset_outline_for_contour( p, c, 4.f, 0.5f, l.data(), &nl, r.data(), &nr );

		le_path_api::stroke_attribute_t sa{};
		sa.tolerance      = 0.5f;
		sa.width          = 3.f;
		sa.line_join_type = le_path_api::stroke_attribute_t::LineJoinType( ( mode >> 3 ) % 3 );
		sa.line_cap_type  = le_path_api::stroke_attribute_t::LineCapType( ( mode >> 5 ) % 3 );
		size_t nv         = 0;
		pi.tessellate_thick_contour( p, c, &sa, nullptr, &nv );
		std::vector<float2> tv( nv + 1 );
		pi.tessellate_thick_contour( p, c, &sa, tv.data(), &nv );
	}

	pi.destroy( p );
	return 0;
}
