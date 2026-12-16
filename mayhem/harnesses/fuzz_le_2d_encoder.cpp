// Fuzz the le_2d scene encoder (le_2d_api::le_2d_encoder_i): a byte-driven sequence of path,
// style, gradient, transform, clip and append operations with raw float/double operands, so
// NaN/inf/huge values reach the encoder's geometry code (incl. encoder_path_arc, fixed upstream in
// fd67e56deb for a NaN-driven near-infinite loop).
//
// The encoder lives in le_2d_encoder.cpp and is registered by le_2d's module registration. The
// rest of le_2d (le_2d.cpp: the GPU rasterizer behind le_2d_i) needs a Vulkan device, so this
// harness provides the static-mode module registration for le_2d with only the part of upstream's
// LE_MODULE_REGISTER_IMPL(le_2d) that does not touch the renderer: register_le_2d_encoder_api().
#include "fuzz_common.h"
#include "le_2d.h"
#include "public/le_2d/le_transform_2d.hpp"
#include "glm/vec2.hpp"
#include <vector>

void register_le_2d_encoder_api( void* api );

extern "C" void le_module_register_le_2d( void* api ) {
	register_le_2d_encoder_api( api );
}
extern "C" void le_module_unregister_le_2d( void* ) {}

namespace {
struct Reader {
	uint8_t const* d;
	size_t         n;
	size_t         pos = 0;
	bool           more() const { return pos < n; }
	uint8_t        u8() { return pos < n ? d[ pos++ ] : 0; }
	uint32_t       u32() {
        uint32_t v = 0;
        for ( int i = 0; i < 4; i++ ) v |= uint32_t( u8() ) << ( 8 * i );
        return v;
	}
	float f32() {
		uint32_t v = u32();
		float    f;
		memcpy( &f, &v, 4 );
		return f;
	}
	double f64() {
		uint64_t v = uint64_t( u32() ) | ( uint64_t( u32() ) << 32 );
		double   f;
		memcpy( &f, &v, 8 );
		return f;
	}
	glm::vec2 v2() {
		float x = f32();
		float y = f32();
		return glm::vec2( x, y );
	}
	LeTransform2D xf() {
		LeTransform2D t;
		t.transform[ 0 ][ 0 ] = f32();
		t.transform[ 0 ][ 1 ] = f32();
		t.transform[ 1 ][ 0 ] = f32();
		t.transform[ 1 ][ 1 ] = f32();
		t.translation         = v2();
		return t;
	}
};
} // namespace

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	if ( size < 1 ) return -1;
	auto const& ei = le_2d::le_2d_encoder_i;
	Reader      r{ data, size };

	le_2d_encoder_o* enc[ 2 ] = { ei.create(), ei.create() };
	int              ops      = 0;
	while ( r.more() && ops++ < 256 ) {
		uint8_t          op = r.u8();
		le_2d_encoder_o* e  = enc[ op >> 7 ];
		switch ( op & 0x1f ) {
		case 0: ei.path_begin( e, r.u8() & 1 ); break;
		case 1: ei.path_end( e, r.u8() & 1 ); break;
		case 2: ei.path_move_to( e, r.v2() ); break;
		case 3: ei.path_line_to( e, r.v2() ); break;
		case 4: {
			auto c = r.v2();
			ei.path_quad_to( e, c, r.v2() );
		} break;
		case 5: {
			auto c1 = r.v2();
			auto c2 = r.v2();
			ei.path_cubic_to( e, c1, c2, r.v2() );
		} break;
		case 6: ei.path_close( e ); break;
		case 7: {
			auto a = r.v2();
			auto b = r.v2();
			ei.path_rounded_rect( e, a, b, r.f32() );
		} break;
		case 8: {
			auto  c   = r.v2();
			float rad = r.f32();
			ei.path_circle( e, c, rad, r.f32() );
		} break;
		case 9: {
			auto a = r.v2();
			ei.path_rect( e, a, r.v2() );
		} break;
		case 10: {
			auto   c     = r.v2();
			auto   radii = r.v2();
			double a0    = r.f64();
			double sw    = r.f64();
			double rot   = r.f64();
			ei.path_arc( e, c, radii, a0, sw, rot, r.f32() );
		} break;
		case 11: ei.encode_colour( e, r.u32() ); break;
		case 12: ei.encode_fill_style( e, le_2d_api::FillStyle( r.u8() & 1 ) ); break;
		case 13: {
			le_2d_api::Stroke s;
			s.width       = r.f32();
			s.join        = le_2d_api::Join( r.u8() % 3 );
			s.miter_limit = r.f32();
			s.start_cap   = le_2d_api::Cap( r.u8() % 3 );
			s.end_cap     = le_2d_api::Cap( r.u8() % 3 );
			ei.encode_stroke_style( e, &s );
		} break;
		case 14:
		case 15:
		case 16: {
			size_t                           n = r.u8() % 9;
			std::vector<le_2d_colour_stop_t> stops;
			for ( size_t k = 0; k < n; k++ ) {
				float off = r.f32();
				stops.push_back( le_2d_colour_stop_t{ off, le_2d_colour( r.u32() ) } );
			}
			float alpha = r.f32();
			auto  ext   = le_2d_api::ExtendMode( r.u8() % 3 );
			if ( ( op & 0x1f ) == 14 ) {
				le_2d_gradient_linear_t g{ { r.f32(), r.f32() }, { r.f32(), r.f32() } };
				ei.encode_linear_gradient( e, &g, stops.data(), n, alpha, ext );
			} else if ( ( op & 0x1f ) == 15 ) {
				le_2d_gradient_radial_t g{ { r.f32(), r.f32() }, { r.f32(), r.f32() }, r.f32(), r.f32() };
				ei.encode_radial_gradient( e, &g, stops.data(), n, alpha, ext );
			} else {
				le_2d_gradient_sweep_t g{ { r.f32(), r.f32() }, r.f32(), r.f32() };
				ei.encode_sweep_gradient( e, &g, stops.data(), n, alpha, ext );
			}
		} break;
		case 17: {
			LeTransform2D t = r.xf();
			le_2d_colour  c( r.u32() );
			float         w = r.f32(), h = r.f32(), rad = r.f32(), sd = r.f32();
			ei.encode_blurred_rounded_rect( e, &t, &c, w, h, rad, sd );
		} break;
		case 18: ei.swap_last_two_path_tags( e ); break;
		case 19: {
			if ( r.u8() & 1 ) {
				ei.encode_transform( e, nullptr );
			} else {
				LeTransform2D t = r.xf();
				ei.encode_transform( e, &t );
			}
		} break;
		case 20: {
			le_2d_api::BlendMode bm;
			bm.mix     = le_2d_api::BlendMode::Mix( r.u8() % 17 );
			bm.compose = le_2d_api::BlendMode::Compose( r.u8() % 14 );
			ei.encode_begin_clip( e, &bm, r.f32() );
		} break;
		case 21: ei.encode_end_clip( e ); break;
		case 22: {
			LeTransform2D t   = r.xf();
			bool          use = r.u8() & 1;
			ei.append_into_encoder( e, enc[ ( op >> 7 ) ^ 1 ], use ? &t : nullptr );
		} break;
		case 23: ei.reset( e ); break;
		default: break;
		}
	}
	ei.destroy( enc[ 0 ] );
	ei.destroy( enc[ 1 ] );
	return 0;
}
