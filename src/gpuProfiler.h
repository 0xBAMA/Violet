#ifndef GPUPROFILER_H
#define GPUPROFILER_H

#include "textRenderer.h"
#include "vk/vulkanContext.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fmt/format.h>
#include <map>
#include <string>
#include <vector>

struct profilerTask_t {
	double startTime = 0.0; // seconds from frame start
	double endTime	 = 0.0;
	std::string name;
	glm::ivec3 color{ 165, 135, 255 };
};

struct gpuProfiler_t {
	static constexpr uint32_t MAX_QUERIES = 128;
	static constexpr size_t HISTORY_LEN   = 160;
	static constexpr size_t MAX_LEGEND    = 8;

	static constexpr std::array< glm::ivec3, 12 > PALETTE = { { { 26, 188, 156 },
								    { 46, 204, 113 },
								    { 52, 152, 219 },
								    { 155, 89, 182 },
								    { 241, 196, 15 },
								    { 230, 126, 34 },
								    { 231, 76, 60 },
								    { 236, 240, 241 },
								    { 22, 160, 133 },
								    { 39, 174, 96 },
								    { 41, 128, 185 },
								    { 142, 68, 173 } } };

	VkDevice device	      = VK_NULL_HANDLE;
	float timestampPeriod = 1.0f;
	VkQueryPool pools[ FRAME_OVERLAP ]{};
	uint32_t queryCount[ FRAME_OVERLAP ]{};
	std::vector< std::string > queryLabels[ FRAME_OVERLAP ];
	std::vector< double > cpuStarts[ FRAME_OVERLAP ];
	std::vector< double > cpuEnds[ FRAME_OVERLAP ];

	using clock_t = std::chrono::high_resolution_clock;
	clock_t::time_point frameCpuT0{};
	uint32_t activeSlot = 0;
	bool visible	    = false;
	bool paused	    = false;

	struct frameRecord_t {
		std::vector< profilerTask_t > tasks;
	};
	struct taskStat_t {
		double maxTime	     = -1.0;
		size_t priorityOrder = size_t( -1 );
	};

	std::vector< frameRecord_t > gpuFrames{ HISTORY_LEN };
	std::vector< frameRecord_t > cpuFrames{ HISTORY_LEN };
	std::map< std::string, size_t > nameToStat;
	std::vector< taskStat_t > stats;
	size_t writeIdx		      = 0;
	float avgFrameSec	      = 1.0f / 60.0f;
	uint32_t fpsFrames	      = 0;
	clock_t::time_point lastFpsT0 = clock_t::now();
	void init( VkDevice dev, float tsPeriodNs ) {
		device		= dev;
		timestampPeriod = ( tsPeriodNs > 0.0f ) ? tsPeriodNs : 1.0f;
		VkQueryPoolCreateInfo qi{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
		qi.queryType  = VK_QUERY_TYPE_TIMESTAMP;
		qi.queryCount = MAX_QUERIES;
		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i )
			VK_CHECK( vkCreateQueryPool( device, &qi, nullptr, &pools[ i ] ) );
	}
	void shutdown() {
		for ( uint32_t i = 0; i < FRAME_OVERLAP; ++i )
			if ( device != VK_NULL_HANDLE && pools[ i ] != VK_NULL_HANDLE ) {
				vkDestroyQueryPool( device, pools[ i ], nullptr );
				pools[ i ] = VK_NULL_HANDLE;
			}
	}
	glm::ivec3 colorForName( const std::string& n ) {
		auto it = nameToStat.find( n );
		if ( it == nameToStat.end() ) {
			size_t id	= stats.size();
			nameToStat[ n ] = id;
			stats.push_back( {} );
			return PALETTE[ id % PALETTE.size() ];
		}
		return PALETTE[ it->second % PALETTE.size() ];
	}
	void beginFrame( VkCommandBuffer cmd, uint64_t frameNum ) {
		activeSlot = uint32_t( frameNum % FRAME_OVERLAP );
		if ( !paused && queryCount[ activeSlot ] >= 2 ) gatherSlot( activeSlot );
		queryCount[ activeSlot ] = 0;
		queryLabels[ activeSlot ].clear();
		cpuStarts[ activeSlot ].clear();
		cpuEnds[ activeSlot ].clear();
		frameCpuT0 = clock_t::now();
		if ( pools[ activeSlot ] != VK_NULL_HANDLE ) vkCmdResetQueryPool( cmd, pools[ activeSlot ], 0, MAX_QUERIES );
	}
	int beginPass( VkCommandBuffer cmd, const std::string& label ) {
		if ( !visible || paused || pools[ activeSlot ] == VK_NULL_HANDLE || queryCount[ activeSlot ] + 2 > MAX_QUERIES ) return -1;
		uint32_t q = queryCount[ activeSlot ];
		queryCount[ activeSlot ] += 2;
		vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, pools[ activeSlot ], q );
		int idx = int( queryLabels[ activeSlot ].size() );
		queryLabels[ activeSlot ].push_back( label );
		cpuStarts[ activeSlot ].push_back( std::chrono::duration< double >( clock_t::now() - frameCpuT0 ).count() );
		cpuEnds[ activeSlot ].push_back( 0.0 );
		return idx;
	}
	void endPass( VkCommandBuffer cmd, int idx ) {
		if ( idx < 0 || pools[ activeSlot ] == VK_NULL_HANDLE ) return;
		vkCmdWriteTimestamp2( cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, pools[ activeSlot ], uint32_t( idx ) * 2u + 1u );
		cpuEnds[ activeSlot ][ idx ] = std::chrono::duration< double >( clock_t::now() - frameCpuT0 ).count();
	}
	void gatherSlot( uint32_t slot ) {
		uint32_t cnt = queryCount[ slot ];
		if ( cnt < 2 ) return;
		std::vector< uint64_t > raw( cnt, 0 );
		if ( vkGetQueryPoolResults( device, pools[ slot ], 0, cnt, cnt * sizeof( uint64_t ), raw.data(), sizeof( uint64_t ),
					    VK_QUERY_RESULT_64_BIT ) != VK_SUCCESS )
			return;
		auto pushGrouped = []( std::vector< profilerTask_t >& dst, const profilerTask_t& t ) {
			if ( !dst.empty() && dst.back().name == t.name )
				dst.back().endTime = t.endTime;
			else
				dst.push_back( t );
		};
		auto& gf = gpuFrames[ writeIdx ].tasks;
		auto& cf = cpuFrames[ writeIdx ].tasks;
		gf.clear();
		cf.clear();
		uint64_t t0 = raw[ 0 ];
		for ( size_t i = 0; i < queryLabels[ slot ].size(); ++i ) {
			glm::ivec3 col = colorForName( queryLabels[ slot ][ i ] );
			double gs      = double( raw[ i * 2 ] - t0 ) * double( timestampPeriod ) * 1e-9;
			double ge      = double( raw[ i * 2 + 1 ] - t0 ) * double( timestampPeriod ) * 1e-9;
			pushGrouped( gf, { std::max( 0.0, gs ), std::max( gs, ge ), queryLabels[ slot ][ i ], col } );
			pushGrouped(
			    cf, { cpuStarts[ slot ][ i ], std::max( cpuStarts[ slot ][ i ], cpuEnds[ slot ][ i ] ), queryLabels[ slot ][ i ], col } );
		}
		writeIdx = ( writeIdx + 1 ) % HISTORY_LEN;
		for ( auto& s : stats ) {
			s.maxTime	= -1.0;
			s.priorityOrder = size_t( -1 );
		}
		for ( size_t f = 0; f < HISTORY_LEN; ++f )
			for ( const auto& t : gpuFrames[ f ].tasks )
				if ( auto it = nameToStat.find( t.name ); it != nameToStat.end() )
					stats[ it->second ].maxTime = std::max( stats[ it->second ].maxTime, t.endTime - t.startTime );
		std::vector< size_t > order( stats.size() );
		for ( size_t i = 0; i < order.size(); ++i )
			order[ i ] = i;
		std::sort( order.begin(), order.end(), [ & ]( size_t a, size_t b ) { return stats[ a ].maxTime > stats[ b ].maxTime; } );
		for ( size_t i = 0; i < order.size(); ++i )
			stats[ order[ i ] ].priorityOrder = i;
	}
	void drawSection( textLayer_t& bg, textLayer_t& fg, textLayer_t& hi, uint32_t x0, uint32_t y0, uint32_t graphW, uint32_t legendW,
			  const char* title, const std::vector< frameRecord_t >& ring ) {
		const uint32_t H    = MAX_LEGEND;
		const double maxSec = 1.0 / 60.0; // 16.67ms full bar height
		hi.writeString( { x0, y0 }, title, { 220, 195, 255 } );
		uint32_t gy0 = y0 + 1;
		bg.drawRectConstant( { x0, gy0 }, { x0 + graphW - 1, gy0 + H - 1 }, cChar_t( { 22, 16, 36 }, cp437::FILL_100 ) );
		for ( uint32_t col = 0; col < graphW; ++col ) {
			size_t fi   = ( writeIdx + HISTORY_LEN - 1 - col ) % HISTORY_LEN;
			uint32_t gx = x0 + graphW - 1 - col;
			for ( const auto& t : ring[ fi ].tasks ) {
				int r0 = int( std::floor( ( t.startTime / maxSec ) * double( H ) ) );
				int r1 = int( std::ceil( ( t.endTime / maxSec ) * double( H ) ) );
				for ( int r = std::clamp( r0, 0, int( H ) - 1 ); r <= std::clamp( r1, 0, int( H ) - 1 ); ++r )
					hi.writeCChar( { gx, gy0 + H - 1 - uint32_t( r ) }, cChar_t( t.color, cp437::FILL_100 ) );
			}
		}
		size_t lastFi			  = ( writeIdx + HISTORY_LEN - 1 ) % HISTORY_LEN;
		std::vector< profilerTask_t > top = ring[ lastFi ].tasks;
		std::sort( top.begin(), top.end(),
			   []( const auto& a, const auto& b ) { return ( a.endTime - a.startTime ) > ( b.endTime - b.startTime ); } );
		uint32_t lx = x0 + graphW + 2;
		for ( size_t i = 0; i < std::min< size_t >( MAX_LEGEND, top.size() ); ++i ) {
			double ms = ( top[ i ].endTime - top[ i ].startTime ) * 1000.0;
			hi.writeCChar( { lx, gy0 + uint32_t( i ) }, cChar_t( top[ i ].color, cp437::FILL_100 ) );
			std::string lbl = fmt::format( " [{:5.2f}ms] {}", ms, top[ i ].name ).substr( 0, legendW );
			fg.writeString( { lx + 1, gy0 + uint32_t( i ) }, lbl, top[ i ].color );
		}
	}

	void draw( textRenderer_t& tr ) {
		auto *bg = tr.getLayer( "profBg" ), *fg = tr.getLayer( "profFg" ), *hi = tr.getLayer( "profHi" );
		if ( !bg || !fg || !hi ) return;
		bg->clear();
		fg->clear();
		hi->clear();
		bg->visible = fg->visible = hi->visible = visible;
		if ( !visible || fg->cols < 72 || fg->rows < 24 ) return;

		fpsFrames++;
		auto now = clock_t::now();
		float dt = std::chrono::duration< float >( now - lastFpsT0 ).count();
		if ( dt > 0.35f ) {
			avgFrameSec = dt / float( fpsFrames );
			fpsFrames   = 0;
			lastFpsT0   = now;
		}

		uint32_t graphW	 = std::min< uint32_t >( 64, fg->cols / 2 );
		uint32_t legendW = 34;
		uint32_t boxW	 = graphW + legendW + 5;
		uint32_t boxH	 = 22; // 1 header + 1+8 GPU + 1 gap + 1+8 CPU + 1 footer
		uint32_t x0 = fg->cols - boxW - 1, y0 = fg->rows - boxH - 1;
		bg->drawRectConstant( { x0, y0 }, { x0 + boxW - 1, y0 + boxH - 1 }, cChar_t( { 14, 11, 24 }, cp437::FILL_100 ) );
		fg->drawBox( { x0, y0 }, { x0 + boxW - 1, y0 + boxH - 1 }, { 135, 95, 220 }, true );
		hi->writeString( { x0 + 2, y0 },
				 fmt::format( " LEGIT PROFILER [{:.1f}fps {:.2f}ms] ", 1.0f / std::max( 1e-4f, avgFrameSec ), avgFrameSec * 1000.0f ),
				 { 242, 232, 255 } );

		drawSection( *bg, *fg, *hi, x0 + 2, y0 + 1, graphW, legendW, "GPU (top 8 passes / 16.6ms scale)", gpuFrames );
		drawSection( *bg, *fg, *hi, x0 + 2, y0 + 11, graphW, legendW, "CPU (top 8 passes / 16.6ms scale)", cpuFrames );
		fg->writeString( { x0 + 2, y0 + boxH - 1 }, paused ? " [PAUSED] [P:Resume] [F7:Hide] " : " [P:Pause] [F7:Hide] ", { 175, 165, 200 } );
	}
};

#endif
