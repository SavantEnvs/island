// Fuzz le_parameter_store's JSON parameter-file loader (le_parameter_store_i.load_from_file, jsmn
// tokenizer + typed value parsing), then serialise the loaded store back out (save_to_file).
// load_from_file only takes a path, so the input is written to a scratch file first.
#include "fuzz_common.h"
#include "le_parameter_store.h"

extern "C" int LLVMFuzzerTestOneInput( uint8_t const* data, size_t size ) {
	island_fuzz_init();
	std::string in = island_write_scratch( data, size, ".json" );
	if ( in.empty() ) return 0;
	std::string out = in + ".out";

	auto const& si = le_parameter_store::le_parameter_store_i;
	auto const& pi = le_parameter_store::le_parameter_i;

	le_parameter_store_o* store = si.create();
	// A few pre-declared parameters of each type, so loading also exercises the
	// "parameter exists with a (possibly different) type" paths.
	pi.set_float( si.add_parameter( store, "f" ), 0.5f, 0.f, 1.f );
	pi.set_u32( si.add_parameter( store, "u" ), 3, 0, 10 );
	pi.set_i32( si.add_parameter( store, "i" ), -3, -10, 10 );
	pi.set_bool( si.add_parameter( store, "b" ), true );

	if ( si.load_from_file( store, in.c_str() ) ) {
		si.save_to_file( store, out.c_str() );
	}
	si.destroy( store );
	return 0;
}
