#include "openminecraft/compiler/om_compiler_utils.hpp"
#include "openminecraft/geom/om_font.hpp"
#include "openminecraft/geom/om_fontset.hpp"
#include "openminecraft/renderer/common/demiurge/compiler/om_demiurge_compiler_yaml.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "yaml-cpp/node/parse.h"
#include <optional>
#define NOMINMAX
#include <SDL3/SDL_error.h>

#include "openminecraft-shell/data/biome/om_biome_registry.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft/i18n/om_i18n_res.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/log/om_log_threadname.hpp"
#include "openminecraft/mem/om_mem_allocator.hpp"
#include "openminecraft/renderer/om_renderer_window.hpp"
#include "openminecraft/specs/nbt/om_nbt_reader.hpp"
#include "openminecraft/specs/zlib/om_zlib_deflate.hpp"
#include "openminecraft/specs/zlib/om_zlib_inflaterstream.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"
#include "openminecraft/vm/os/om_hardware.hpp"
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <boost/stacktrace/stacktrace.hpp>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <cmath>
#include <stdexcept>
#include <string>
#include <cstdlib>
#include <thread>
#include <filesystem>
#include "openminecraft-shell/renderer/om_debug_renderer.hpp"
#include "openminecraft-shell/renderer/om_world_renderer.hpp"
#include "openminecraft/world/om_world_chunkmanager.hpp"

#include <SDL3/SDL.h>
#include <boost/stacktrace.hpp>
#include <fmt/format.h>
#include <vector>
#include <iomanip>

#include "openminecraft-shell/om_application.hpp"

#include <boost/wave.hpp>
#include <boost/wave/cpplexer/cpp_lex_token.hpp>
#include <boost/wave/cpplexer/cpp_lex_iterator.hpp>

#include "openminecraft/compiler/gsl/om_compiler_tokeniter_gsl.hpp"

#include "yaml-cpp/yaml.h"

using namespace openminecraft;
using namespace openminecraft::renderer::common;
using namespace openminecraft::renderer;

namespace openminecraft::shell
{
OMApplication::OMApplication(std::vector<std::string> args) : logger("OMApplication", this), args(args)
{
}
OMApplication::~OMApplication() = default;

static void setupI18nEnv()
{
    i18n::res::registerModule("openminecraft-boot");
    i18n::res::registerModule("openminecraft-renderer");
    i18n::res::pushResourceRoot("/bootassets");
    i18n::res::load();
}

auto OMApplication::entry() -> int
{
    log::multithread::registerCurrentThreadName("engineMain");
    auto logger = std::make_shared<log::OMLogger>("boot");

    SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING, "OpenMinecraft");
    SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_VERSION_STRING, OM_VERSION);
    SDL_SetHint(SDL_HINT_APP_NAME, "OpenMinecraft");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    // macOS: the default "press and hold" accent menu prevents key repeat, which
    // breaks held-key text input. Disable it so holding a key emits repeats.
    SDL_SetHint(SDL_HINT_MAC_PRESS_AND_HOLD, "0");

    SDL_SetMemoryFunctions(mem::allocator::tracedMallocSDL, mem::allocator::tracedCallocSDL,
                           mem::allocator::tracedReallocSDL, mem::allocator::tracedFreeSDL);
    setupI18nEnv();
    if (!SDL_Init(SDL_INIT_EVENTS | SDL_INIT_VIDEO))
    {
        logger->info("SDL Status: {}", SDL_GetError());
    }
    logger->info(i18n::res::translate("openminecraft.boot.arg"));
    for (auto a : args)
    {
        logger->info(a);
    }

    // INFO: hardware information
    logger->info("hardware / software status");
    logger->info("CPU Name: {}", openminecraft::vm::os::fetchCpuName());
    logger->info("System: {}, version {}", openminecraft::vm::os::fetchSystemName(),
                 openminecraft::vm::os::fetchSystemVersion());
    logger->info("Total memory: {} bytes", openminecraft::vm::os::fetchMemoryTotal());

    OMBackend bk = Vulkan;
    if (args.size() >= 2)
    {
        if (args[1] == "help")
        {
            logger->info("OpenMinecraft Demo App {}-{}", OM_VERSION, OM_VERSION_CHANNEL);
            logger->info("usage: [backend]");
            logger->info("possible backends:");
            logger->info("vk -> Vulkan Backend (1.2, Default)");
            logger->info("gl -> OpenGL Backend (4.0 Core Profile)");
            goto end;
        }
        else if (args[1] == "network")
        {
            networkSetup(args[2], args[3]);
            goto end;
        }
        else if (args[1] == "prep")
        {
            try
            {
                auto iff = std::make_shared<std::ifstream>(args[2]);

                auto itt = std::make_shared<compiler::gsl::OMGslTokenIter>(
                    iff,
                    [](std::string name) -> std::optional<std::string> {
                        auto f = vfs::fsapi.fsRead("/bootassets/openminecraft-renderer/shaders/" + name);
                        if (f.type == util::Err)
                        {
                            return std::nullopt;
                        }
                        std::string input((std::istreambuf_iterator<char>(*f.unwrap())),
                                          std::istreambuf_iterator<char>());
                        return input;
                    },
                    args[2]);

                while (!itt->end())
                {
                    std::cout << itt->next()->content;
                }
            }
            catch (boost::wave::cpp_exception const &e)
            {
                std::cerr << "Wave Error: " << e.description() << std::endl;
                std::cerr << "  File: " << e.file_name() << std::endl;
                std::cerr << "  Line: " << e.line_no() << ", Column: " << e.column_no() << std::endl;
                std::cerr << "  Error code: " << e.get_errorcode() << std::endl;
                std::cerr << "  Severity: " << e.get_severity() << std::endl;
            }
            goto end;
        }
        else if (args[1] == "demiurge")
        {
            auto f = vfs::fsapi.fsRead("/bootassets/openminecraft-shell/gui/" + args[2]);
            if (f.type == util::Err)
            {
                logger->error("file not found");
                goto end;
            }

            demiurge::compiler::OMDemiurgeCompilerYAML yaml(f.unwrap().get());
            logger->info("{}", reinterpret_cast<void *>(yaml.buildNode().second.get()));

            goto end;
        }
        bk = args[1] == "gl" ? OpenGL : Vulkan;
    }

    data::block::registerBlocks();
    data::block::registerBlockStates();
    data::biome::registerBiomes();
    mainLoop(bk);

end:
    SDL_Quit();

    return 0;
}

} // namespace openminecraft::shell
