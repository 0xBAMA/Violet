#include "engine.h"
namespace {
struct walrusDemo_t : public engineBase_t {
	void onInit() override { walrus.open( PROJECT_ROOT_DIR, walrusMode_e::SOURCE_LINES, true ); }
};
} // namespace
VIOLET_REGISTER_DEMO( "Walrus File Tree", "3D hyperbolic codebase & file hierarchy navigator", "walrusTree.png", walrusDemo_t,
		      "projects/Demos/WalrusFileTree/walrusDemo.cpp", "src/hyperbolicGraph.h" );
