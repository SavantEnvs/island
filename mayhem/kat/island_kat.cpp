// island_kat — known-answer probe for mayhem/test.sh. Drives the same module APIs the fuzz
// harnesses use (le_path SVG parsing + flattening, le_tessellator, le_parameter_store JSON
// round-trip, le_2d encoder arcs) on fixed inputs and prints computed values, one "name value"
// line per check; test.sh compares them with the expected answers.
#include "le_core.h"
#include "le_api_loader.h"
#include "le_path.h"
#include "le_tessellator.h"
#include "le_parameter_store.h"
#include "le_2d.h"
#include "le_bspline.h"
#include "glm/vec2.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <unistd.h>

void register_le_2d_encoder_api( void* api );
extern "C" void le_module_register_le_2d( void* api ) { register_le_2d_encoder_api( api ); }
extern "C" void le_module_unregister_le_2d( void* ) {}

int main() {
	static auto ml = LE_MODULE_GET_API_STATIC( le_module_loader );
	(void)ml;

	// le_path: parse a 10x10 square with an absolute and relative mix, flatten, measure.
	{
		auto const& pi = le_path::le_path_i;
		le_path_o*  p  = pi.create();
		pi.add_from_simplified_svg( p, "M 0 0 L 10 0 l 0 10 L 0 10 Z M 20 20 Q 30 20 30 30" );
		pi.flatten( p, 0.25f );
		printf( "path_contours %zu\n", pi.get_num_contours( p ) );
		printf( "path_polylines %zu\n", pi.get_num_polylines( p ) );
		size_t n = 0;
		pi.get_vertices_for_polyline( p, 0, nullptr, &n );
		printf( "path_poly0_vertices %zu\n", n );
		float d = 0;
		pi.get_polyline_distance( p, 0, &d );
		printf( "path_poly0_distance %.3f\n", d );
		std::vector<float2> v( n );
		pi.get_vertices_for_polyline( p, 0, v.data(), &n );
		printf( "path_poly0_v2 %.1f %.1f\n", v.size() > 2 ? v[ 2 ].x : -1.f, v.size() > 2 ? v[ 2 ].y : -1.f );
		pi.destroy( p );
	}

	// le_tessellator: a square triangulates into 2 triangles with both back ends.
	for ( uint64_t opt : { uint64_t( 0 ), uint64_t( le_tessellator_api::le_tessellator_interface_t::bitUseEarcutTessellator ) } ) {
		auto const&      ti  = le_tessellator::le_tessellator_i;
		le_tessellator_o* t  = ti.create();
		glm::vec2        sq[] = { { 0, 0 }, { 4, 0 }, { 4, 4 }, { 0, 4 } };
		ti.set_options( t, opt );
		ti.add_polyline( t, sq, 4 );
		bool ok = ti.tessellate( t );
		le_tessellator_api::IndexType const* idx = nullptr;
		size_t                               ni  = 0;
		ti.get_indices( t, &idx, &ni );
		printf( "tess_%s %d %zu\n", opt ? "earcut" : "libtess", ok, ni );
		ti.destroy( t );
	}

	// le_parameter_store: load a JSON parameter file and read the typed values back.
	{
		char const* tmp  = getenv( "TMPDIR" );
		std::string path = std::string( tmp && *tmp ? tmp : "/tmp" ) + "/island_kat_" + std::to_string( getpid() ) + ".json";
		FILE*       f    = fopen( path.c_str(), "wb" );
		fputs( "{\"speed\":{\"type\":\"Float\",\"value\":\"2.5\",\"min_value\":\"0\",\"max_value\":\"10\"},"
		       "\"count\":{\"type\":\"U32\",\"value\":\"7\",\"min_value\":\"0\",\"max_value\":\"100\"},"
		       "\"on\":{\"type\":\"Bool\",\"value\":\"true\"}}",
		       f );
		fclose( f );
		auto const&          si = le_parameter_store::le_parameter_store_i;
		auto const&          pi = le_parameter_store::le_parameter_i;
		le_parameter_store_o* s = si.create();
		bool                 ok = si.load_from_file( s, path.c_str() );
		le_parameter_o*      ps = si.get_parameter( s, "speed" );
		le_parameter_o*      pc = si.get_parameter( s, "count" );
		le_parameter_o*      pb = si.get_parameter( s, "on" );
		printf( "param_load %d\n", ok );
		printf( "param_speed %.2f\n", ps && pi.as_float( ps ) ? *pi.as_float( ps ) : -1.f );
		printf( "param_count %d\n", pc && pi.as_u32( pc ) ? int( *pi.as_u32( pc ) ) : -1 );
		printf( "param_on %d\n", pb && pi.as_bool( pb ) ? int( *pi.as_bool( pb ) ) : -1 );
		si.destroy( s );
		unlink( path.c_str() );
	}

	// le_2d encoder: a NaN arc sweep must terminate and leave a single path marker.
	{
		auto const&      ei = le_2d::le_2d_encoder_i;
		le_2d_encoder_o* e  = ei.create();
		ei.path_begin( e, true );
		ei.path_arc( e, glm::vec2( 5, 5 ), glm::vec2( 0, 0 ), 0.0, 0.0 / 0.0, 0.0, 0.0f );
		uint32_t a = ei.path_end( e, true );
		ei.path_begin( e, true );
		ei.path_circle( e, glm::vec2( 0, 0 ), 10.f, 0.1f );
		uint32_t b = ei.path_end( e, true );
		printf( "enc_nan_arc_segments %u\n", a );
		printf( "enc_circle_segments %u\n", b );
		ei.destroy( e );
	}
	// le_bspline: a degree-1 open spline through (0,0),(10,0),(10,10) traced at 5 samples.
	{
		auto const&   bi    = le_bspline::le_bspline_i;
		le_bspline_o* b     = bi.create();
		glm::vec2     pts[] = { { 0, 0 }, { 10, 0 }, { 10, 10 } };
		bi.set_degree( b, 1 );
		bi.set_points( b, pts, 3 );
		bool             ok = bi.trace( b, 5 );
		glm::vec2 const* v  = nullptr;
		size_t           nv = 0;
		bi.get_vertices_for_polyline( b, &v, &nv );
		printf( "bspline_trace %d %zu\n", ok, nv );
		if ( nv > 2 ) printf( "bspline_v2 %.2f %.2f\n", v[ 2 ].x, v[ 2 ].y );
		bi.destroy( b );
	}
	return 0;
}
