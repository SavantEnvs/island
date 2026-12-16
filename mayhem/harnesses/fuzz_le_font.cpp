// Fuzz le_font: load a font file (le_font_i.create -> vendored stb_truetype), build the glyph
// atlas, lay out a UTF-8 string, turn glyph outlines into le_path contours (add_paths_for_glyph)
// and render a signed-distance bitmap. le_font_i.create only takes a path, so the input is written
// to a scratch file first. The text drawn is fixed; the font bytes are the fuzzed input.
#include "fuzz_common.h"
#include "le_font.h"
#include "le_path.h"
#include "glm/vec2.hpp"
#include "glm/vec4.hpp"
#include <vector>

// True if the sfnt header and table directory at offset 0 lie within [data, data+size), and each
// directory entry's [offset, offset+length) does too. Reads nothing past size.
static bool island_sfnt_directory_in_bounds( uint8_t const* d, size_t size ) {
	auto u16 = [ & ]( size_t o ) { return uint32_t( d[ o ] ) << 8 | d[ o + 1 ]; };
	auto u32 = [ & ]( size_t o ) { return u16( o ) << 16 | u16( o + 2 ); };
	if ( size < 12 ) return false;
	size_t num_tables = u16( 4 );
	if ( 12 + 16 * num_tables > size ) return false;
	for ( size_t i = 0; i < num_tables; i++ ) {
		size_t rec = 12 + 16 * i;
		uint64_t off = u32( rec + 8 ), len = u32( rec + 12 );
		if ( off + len > size ) return false;
	}
	return true;
}

static char const kText[] = "Island fuzz AVWa 0123 \xc3\xa4\xc3\xb6\xc3\xbc \xe2\x82\xac!";

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	// le_font_create hands the whole file to stbtt_InitFont( data, 0 ) and ignores its result.
	// stb_truetype takes no buffer length and says so ("does no range checking of the offsets found
	// in the file", stb_truetype.h:8), so its first reads, the sfnt table directory that
	// stbtt__find_table walks (numTables at +4, 16-byte records from +12), must lie inside the file.
	// The harness checks exactly that directory, and that every table it lists fits in the file,
	// without calling stb_truetype itself; what is inside the tables reaches le_font unfiltered.
	if ( !island_sfnt_directory_in_bounds( data, size ) ) return -1;
	std::string path = island_write_scratch( data, size, ".ttf" );
	if ( path.empty() ) return 0;
	auto const& fi = le_font::le_font_i;

	le_font_o* font = fi.create( path.c_str(), 24.f );
	fi.create_atlas( font );
	uint8_t const* px = nullptr;
	uint32_t       w = 0, h = 0, stride = 0;
	fi.get_atlas( font, &px, &w, &h, &stride );

	std::vector<glm::vec4> verts( 6 * 64 );
	float                  x = 0, y = 0;
	fi.draw_utf8_string( font, kText, &x, &y, verts.data(), verts.size(), 0 );

	float scale = fi.get_scale_for_pixel_height( font, 32.f );
	le_path_o* p = le_path::le_path_i.create();
	glm::vec2  offset{ 0, 0 };
	int32_t    prev = 0;
	for ( int32_t cp : { 0x41, 0x56, 0x57, 0x61, 0x30, 0xe4, 0x20ac } ) {
		fi.add_paths_for_glyph( font, p, cp, scale, &offset, prev, nullptr );
		prev = cp;
	}
	le_path::le_path_i.flatten( p, 0.5f );
	le_path::le_path_i.destroy( p );

	int      bw = 0, bh = 0, xo = 0, yo = 0;
	uint8_t* sdf = fi.create_codepoint_sdf_bitmap( font, scale, 'g', 4, 128, 32.f, &bw, &bh, &xo, &yo );
	if ( sdf ) fi.destroy_codepoint_sdf_bitmap( font, sdf );

	fi.destroy( font );
	return 0;
}
