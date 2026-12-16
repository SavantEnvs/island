// Shared helpers for the island fuzz harnesses (static plugin mode: PLUGINS_DYNAMIC undefined).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include "le_core.h"
#include "le_api_loader.h"

// le_core's ~CoreContext registers le_module_loader at exit, after its DeferredUnregister static
// is gone (an upstream static-destruction-order issue unrelated to fuzz input). Registering the
// loader up front, before any other module, keeps exit clean. Read-only after the first call.
static inline void island_fuzz_init() {
	static auto ml = LE_MODULE_GET_API_STATIC( le_module_loader );
	(void)ml;
}

// Also register it before any input runs, so a process that exits without running one (libFuzzer
// -runs=0, -help, a merge pass with no inputs) exits cleanly too. Each harness is its own binary,
// so this header is included once per program.
extern "C" int LLVMFuzzerInitialize( int*, char*** ) {
	island_fuzz_init();
	return 0;
}

// Several island APIs only take a file path. Write the input to a per-process scratch file under
// $TMPDIR (default /tmp), rewritten on every input, so each result depends only on that input.
static inline std::string island_write_scratch( uint8_t const* data, size_t size, char const* suffix ) {
	static std::string path;
	if ( path.empty() ) {
		char const* tmp = getenv( "TMPDIR" );
		if ( !tmp || !*tmp ) tmp = "/tmp";
		path = std::string( tmp ) + "/island_fuzz_" + std::to_string( getpid() ) + suffix;
	}
	FILE* f = fopen( path.c_str(), "wb" );
	if ( !f ) return std::string();
	if ( size ) fwrite( data, 1, size, f );
	fclose( f );
	return path;
}
