#ifndef SYSTEM_COMPAT
#define SYSTEM_COMPAT

inline std::tm agnosticLocaltime( const std::time_t& in ) {
    std::tm out{};
#if defined(_WIN32)
    localtime_s( &out, &in );
#else
    localtime_r( &in, &out );
#endif
	return out;
}

#endif
