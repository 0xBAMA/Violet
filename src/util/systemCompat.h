#ifndef SYSTEM_COMPAT
#define SYSTEM_COMPAT

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#if defined( _WIN32 )
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winternl.h>
#elif defined( __APPLE__ )
#include <mach/mach.h>
#include <mach/processor_info.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

inline std::tm agnosticLocaltime( const std::time_t& in ) {
	std::tm out{};
#if defined( _WIN32 )
	localtime_s( &out, &in );
#else
	localtime_r( &in, &out );
#endif
	return out;
}

struct sysMonitor_t {
	struct tickPair_t {
		uint64_t idle  = 0;
		uint64_t total = 0;
	};

	std::vector< tickPair_t > prevTicks;
	std::vector< float > coreUsage;
	float totalCpuPct = 0.0f;
	std::string cpuBrand;
	uint32_t physicalCores = 0;
	uint32_t simCores = 0, simThreads = 0;
	std::vector< std::vector< uint32_t > > coreThreads;
	std::vector< uint32_t > threadToCore;
	std::vector< float > physicalCoreUsage;
	float memUsedGB	 = 0.0f;
	float memTotalGB = 0.0f;
	float memPct	 = 0.0f;
	uint64_t lastMs	 = 0;
	bool initialized = false;

	void update( uint64_t nowMs, uint32_t intervalMs = 150 ) {
		if ( initialized && ( nowMs - lastMs ) < intervalMs ) return;
		lastMs = nowMs;

		if ( simCores > 0 ) {
			uint32_t nC   = std::clamp( simCores, 1u, 128u );
			uint32_t nT   = std::clamp( simThreads >= nC ? simThreads : nC * 2u, nC, 256u );
			physicalCores = nC;
			cpuBrand      = fmt::format( "Simulated {}C / {}T Workstation CPU", nC, nT );
			coreThreads.assign( nC, {} );
			threadToCore.assign( nT, 0u );
			for ( uint32_t t = 0; t < nT; ++t ) {
				uint32_t c = t % nC;
				coreThreads[ c ].push_back( t );
				threadToCore[ t ] = c;
			}
			coreUsage.resize( nT );
			float tSec = float( nowMs ) * 0.001f, sum = 0.0f;
			for ( uint32_t t = 0; t < nT; ++t ) {
				float w	       = 0.5f + 0.5f * std::sin( tSec * 1.7f + float( t ) * 0.43f );
				float b	       = std::pow( 0.5f + 0.5f * std::cos( tSec * 0.65f - float( t ) * 0.19f ), 3.0f );
				coreUsage[ t ] = std::clamp( 0.06f + 0.88f * w * b, 0.0f, 1.0f );
				sum += coreUsage[ t ];
			}
			totalCpuPct = sum / float( nT );
			physicalCoreUsage.assign( nC, 0.0f );
			for ( uint32_t c = 0; c < nC; ++c ) {
				float cs = 0.0f;
				for ( uint32_t tid : coreThreads[ c ] )
					cs += coreUsage[ tid ];
				physicalCoreUsage[ c ] = cs / float( coreThreads[ c ].size() );
			}
			if ( memTotalGB <= 0.0f ) {
				memTotalGB = 64.0f;
				memUsedGB  = 18.4f;
				memPct	   = 0.287f;
			}
			initialized = true;
			return;
		}

		std::vector< tickPair_t > cur;

#if defined( _WIN32 )
		SYSTEM_INFO si{};
		GetSystemInfo( &si );
		const uint32_t nCpu = std::max< uint32_t >( 1u, si.dwNumberOfProcessors );
		if ( physicalCores == 0 ) {
			HKEY hKey = nullptr;
			if ( RegOpenKeyExA( HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey ) ==
			     ERROR_SUCCESS ) {
				char bufName[ 128 ]{};
				DWORD sz = sizeof( bufName );
				if ( RegQueryValueExA( hKey, "ProcessorNameString", nullptr, nullptr, reinterpret_cast< LPBYTE >( bufName ), &sz ) ==
				     ERROR_SUCCESS )
					cpuBrand = bufName;
				RegCloseKey( hKey );
			}
			while ( !cpuBrand.empty() && cpuBrand.front() == ' ' )
				cpuBrand.erase( 0, 1 );
			while ( !cpuBrand.empty() && cpuBrand.back() == ' ' )
				cpuBrand.pop_back();

			threadToCore.assign( nCpu, 0u );
			DWORD len = 0;
			GetLogicalProcessorInformation( nullptr, &len );
			if ( len > 0 ) {
				std::vector< SYSTEM_LOGICAL_PROCESSOR_INFORMATION > buf( len / sizeof( SYSTEM_LOGICAL_PROCESSOR_INFORMATION ) );
				if ( GetLogicalProcessorInformation( buf.data(), &len ) ) {
					size_t count = len / sizeof( SYSTEM_LOGICAL_PROCESSOR_INFORMATION );
					for ( size_t i = 0; i < count; ++i ) {
						if ( buf[ i ].Relationship == RelationProcessorCore ) {
							uint32_t cIdx = uint32_t( coreThreads.size() );
							std::vector< uint32_t > tids;
							ULONG_PTR mask = buf[ i ].ProcessorMask;
							for ( uint32_t bit = 0; bit < 64u && bit < nCpu; ++bit ) {
								if ( mask & ( ULONG_PTR( 1 ) << bit ) ) {
									tids.push_back( bit );
									threadToCore[ bit ] = cIdx;
								}
							}
							if ( !tids.empty() ) coreThreads.push_back( std::move( tids ) );
						}
					}
				}
			}
			if ( coreThreads.empty() ) {
				for ( uint32_t i = 0; i < nCpu; ++i ) {
					coreThreads.push_back( { i } );
					threadToCore[ i ] = i;
				}
			}
			physicalCores = uint32_t( coreThreads.size() );
		}
		cur.resize( nCpu );

		using fnNtQuerySysInfo_t = NTSTATUS( NTAPI* )( ULONG, PVOID, ULONG, PULONG );
		static auto pNtQSI =
		    reinterpret_cast< fnNtQuerySysInfo_t >( GetProcAddress( GetModuleHandleW( L"ntdll.dll" ), "NtQuerySystemInformation" ) );

		struct sysProcPerfInfo_t {
			LARGE_INTEGER IdleTime;
			LARGE_INTEGER KernelTime;
			LARGE_INTEGER UserTime;
			LARGE_INTEGER Reserved1[ 2 ];
			ULONG Reserved2;
		};
		if ( pNtQSI ) {
			std::vector< sysProcPerfInfo_t > buf( nCpu );
			ULONG retLen = 0;
			if ( pNtQSI( 8 /*SystemProcessorPerformanceInformation*/, buf.data(), ULONG( buf.size() * sizeof( sysProcPerfInfo_t ) ),
				     &retLen ) == 0 ) {
				for ( uint32_t i = 0; i < nCpu; ++i ) {
					uint64_t idle  = uint64_t( buf[ i ].IdleTime.QuadPart );
					uint64_t total = uint64_t( buf[ i ].KernelTime.QuadPart + buf[ i ].UserTime.QuadPart );
					cur[ i ]       = { idle, total };
				}
			}
		}

		MEMORYSTATUSEX ms{ sizeof( MEMORYSTATUSEX ) };
		if ( GlobalMemoryStatusEx( &ms ) ) {
			memTotalGB = float( double( ms.ullTotalPhys ) / 1073741824.0 );
			memUsedGB  = float( double( ms.ullTotalPhys - ms.ullAvailPhys ) / 1073741824.0 );
			memPct	   = float( ms.dwMemoryLoad ) / 100.0f;
		}

#elif defined( __APPLE__ )
		natural_t nCpu		       = 0;
		processor_info_array_t infoArr = nullptr;
		mach_msg_type_number_t infoCnt = 0;
		if ( host_processor_info( mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &nCpu, &infoArr, &infoCnt ) == KERN_SUCCESS && infoArr ) {
			cur.resize( nCpu );
			auto* cpuLoad = reinterpret_cast< processor_cpu_load_info_data_t* >( infoArr );
			for ( natural_t i = 0; i < nCpu; ++i ) {
				uint64_t user = cpuLoad[ i ].cpu_ticks[ CPU_STATE_USER ];
				uint64_t sys  = cpuLoad[ i ].cpu_ticks[ CPU_STATE_SYSTEM ];
				uint64_t nice = cpuLoad[ i ].cpu_ticks[ CPU_STATE_NICE ];
				uint64_t idle = cpuLoad[ i ].cpu_ticks[ CPU_STATE_IDLE ];
				cur[ i ]      = { idle, user + sys + nice + idle };
			}
			vm_deallocate( mach_task_self(), reinterpret_cast< vm_address_t >( infoArr ), infoCnt * sizeof( integer_t ) );
		}

		uint64_t physMem = 0;
		size_t len	 = sizeof( physMem );
		if ( sysctlbyname( "hw.memsize", &physMem, &len, nullptr, 0 ) == 0 && physMem > 0 ) {
			memTotalGB = float( double( physMem ) / 1073741824.0 );
			vm_statistics64_data_t vmStat{};
			mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
			if ( host_statistics64( mach_host_self(), HOST_VM_INFO64, reinterpret_cast< host_info64_t >( &vmStat ), &count ) ==
			     KERN_SUCCESS ) {
				uint64_t usedBytes = uint64_t( vmStat.active_count + vmStat.wire_count ) * uint64_t( vm_page_size );
				memUsedGB	   = float( double( usedBytes ) / 1073741824.0 );
				memPct		   = std::clamp( memUsedGB / memTotalGB, 0.0f, 1.0f );
			}
		}

#else
		std::ifstream statFile( "/proc/stat" );
		std::string line;
		while ( std::getline( statFile, line ) ) {
			if ( line.rfind( "cpu", 0 ) != 0 || line.size() < 4 || line[ 3 ] == ' ' ) continue;
			std::istringstream ss( line );
			std::string tag;
			ss >> tag;
			uint64_t val = 0, idle = 0, total = 0;
			int col = 0;
			while ( ss >> val ) {
				if ( col == 3 || col == 4 ) idle += val;
				total += val;
				++col;
			}
			cur.push_back( { idle, total } );
		}

		std::ifstream memFile( "/proc/meminfo" );
		uint64_t memTotKB = 0, memAvailKB = 0;
		while ( std::getline( memFile, line ) ) {
			std::istringstream ss( line );
			std::string key;
			uint64_t val = 0;
			if ( ss >> key >> val ) {
				if ( key == "MemTotal:" )
					memTotKB = val;
				else if ( key == "MemAvailable:" )
					memAvailKB = val;
			}
		}
		if ( memTotKB > 0 ) {
			memTotalGB = float( double( memTotKB ) / 1048576.0 );
			memUsedGB  = float( double( memTotKB - std::min( memTotKB, memAvailKB ) ) / 1048576.0 );
			memPct	   = std::clamp( memUsedGB / memTotalGB, 0.0f, 1.0f );
		}
#endif

		if ( cur.empty() ) return;
		if ( !initialized || prevTicks.size() != cur.size() ) {
			prevTicks = cur;
			coreUsage.assign( cur.size(), 0.0f );
			initialized = true;
			return;
		}

		float sum = 0.0f;
		for ( size_t i = 0; i < cur.size(); ++i ) {
			uint64_t dTotal = ( cur[ i ].total >= prevTicks[ i ].total ) ? ( cur[ i ].total - prevTicks[ i ].total ) : 0;
			uint64_t dIdle	= ( cur[ i ].idle >= prevTicks[ i ].idle ) ? ( cur[ i ].idle - prevTicks[ i ].idle ) : 0;
			float inst = ( dTotal > 0 ) ? std::clamp( float( dTotal - std::min( dTotal, dIdle ) ) / float( dTotal ), 0.0f, 1.0f ) : 0.0f;
			coreUsage[ i ] = 0.65f * coreUsage[ i ] + 0.35f * inst;
			sum += coreUsage[ i ];
			prevTicks[ i ] = cur[ i ];
		}
		totalCpuPct = sum / float( cur.size() );
		if ( coreThreads.empty() ) {
			for ( uint32_t i = 0; i < uint32_t( cur.size() ); ++i )
				coreThreads.push_back( { i } );
			physicalCores = uint32_t( cur.size() );
		}
		physicalCoreUsage.assign( coreThreads.size(), 0.0f );
		for ( size_t c = 0; c < coreThreads.size(); ++c ) {
			float cSum = 0.0f;
			for ( uint32_t tid : coreThreads[ c ] )
				if ( tid < coreUsage.size() ) cSum += coreUsage[ tid ];
			physicalCoreUsage[ c ] = coreThreads[ c ].empty() ? 0.0f : ( cSum / float( coreThreads[ c ].size() ) );
		}
	}
};

#endif