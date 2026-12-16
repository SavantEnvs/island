// Fuzz le_pixels' image decoder interface (le_pixels_image_decoder_i over vendored stb_image:
// png/jpg/bmp/tga/gif/psd/hdr/pic/pnm): create_image_decoder(path), get_image_data_description,
// read_pixels into a buffer sized from the reported format. create_image_decoder only takes a
// path, so the input is written to a scratch file first.
#include "fuzz_common.h"
#include "le_pixels.h"
#include "private/le_renderer/le_renderer_types.h"
#include "shared/interfaces/le_image_decoder_interface.h"
#include <vector>

// le_image_decoder_format_o is the module's "struct wrapper around le::Format"
// (le_pixels.cpp); the interface hands it back by pointer.
struct le_image_decoder_format_o {
	le::Format format;
};

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	std::string path = island_write_scratch( data, size, ".img" );
	if ( path.empty() ) return 0;
	le_image_decoder_interface_t const* di = le_pixels::api->le_pixels_image_decoder_i;

	le_image_decoder_o* dec = di->create_image_decoder( path.c_str() );
	if ( !dec ) return 0;
	le_image_decoder_format_o fmt{ le::Format::eUndefined };
	uint32_t                  w = 0, h = 0;
	di->get_image_data_description( dec, &fmt, &w, &h );

	size_t num_bytes = 0;
	if ( fmt.format != le::Format::eUndefined && w && h &&
	     le_format_get_image_data_size( fmt.format, &num_bytes, w, h ) &&
	     num_bytes && num_bytes <= ( size_t( 64 ) << 20 ) ) {
		// Bound the buffer: an image header can claim gigapixel dimensions, and the read only
		// proceeds when the buffer is large enough (le_image_decoder_read_pixels checks it).
		std::vector<uint8_t> pixels( num_bytes );
		di->read_pixels( dec, pixels.data(), pixels.size() );
	}
	di->destroy_image_decoder( dec );
	return 0;
}
