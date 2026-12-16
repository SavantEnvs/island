// Fuzz le_bspline: NURBS evaluation over caller-supplied control points, weights and knot vectors
// (le_bspline_i.set_* + trace + get_vertices_for_polyline).
//
// le_bspline_trace documents its preconditions as asserts (le_bspline.cpp:69-111): resolution >= 2,
// 1 <= degree <= points-1, one weight per point (or none), and n + (degree+1)*(closed ? 2 : 1)
// knots (or none). The harness derives counts that satisfy them. A knot vector is non-decreasing
// by definition, and trace's span search relies on it (le_bspline.cpp:149,
// t >= knots[s] && t <= knots[s+1]); so the input encodes knots as finite non-negative steps
// (knot[i] = knot[i-1] + |step|) and inputs with a non-finite step or sum are rejected (-1).
// Points and weights come raw from the input.
//
// Input layout: [n_points][degree][flags: closed, weights?, knots?][resolution] then floats.
#include "fuzz_common.h"
#include "le_bspline.h"
#include "glm/vec2.hpp"
#include <cmath>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	if ( size < 4 ) return -1;
	size_t   n          = 2 + data[ 0 ] % 63;
	uint32_t degree     = 1 + data[ 1 ] % uint32_t( n - 1 );
	bool     closed     = data[ 2 ] & 1;
	bool     use_w      = data[ 2 ] & 2;
	bool     use_k      = data[ 2 ] & 4;
	size_t   resolution = 2 + data[ 3 ] % 255;
	size_t   pos        = 4;
	auto     next_f     = [ & ]() -> float {
        float f = 0;
        if ( pos + 4 <= size ) memcpy( &f, data + pos, 4 );
        pos += 4;
        return f;
	};

	std::vector<glm::vec2> pts( n );
	for ( auto& p : pts ) {
		float x = next_f();
		p       = glm::vec2( x, next_f() );
	}
	std::vector<float> w;
	if ( use_w ) {
		w.resize( n );
		for ( auto& v : w ) v = next_f();
	}
	std::vector<float> k;
	if ( use_k ) {
		k.resize( n + ( degree + 1 ) * ( closed ? 2 : 1 ) );
		float acc = next_f();
		for ( auto& v : k ) {
			if ( !std::isfinite( acc ) ) return -1;
			v = acc;
			float step = next_f();
			if ( !std::isfinite( step ) ) return -1;
			acc += std::fabs( step );
		}
	}

	auto const&   bi = le_bspline::le_bspline_i;
	le_bspline_o* b  = bi.create();
	bi.set_closed( b, closed );
	bi.set_degree( b, degree );
	bi.set_points( b, pts.data(), pts.size() );
	if ( use_w ) bi.set_weights( b, w.data(), w.size() );
	if ( use_k ) bi.set_knots( b, k.data(), k.size() );
	if ( bi.trace( b, resolution ) ) {
		glm::vec2 const* v  = nullptr;
		size_t           nv = 0;
		bi.get_vertices_for_polyline( b, &v, &nv );
		volatile float acc = 0;
		for ( size_t i = 0; i < nv; i++ ) acc += v[ i ].x + v[ i ].y;
	}
	bi.destroy( b );
	return 0;
}
