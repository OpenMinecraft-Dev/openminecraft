#include "openminecraft-shell/om_application.hpp"
#include "openminecraft/geom/om_svg_structure.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/log/om_log_threadname.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"
#include <csignal>
#include <iostream>
#include <string>
#include "openminecraft/log/om_log_common.hpp"

extern "C"
{
    extern const char _binary_boot_bundle_start[];
    extern const char _binary_boot_bundle_end[];
    extern const char _binary_external_bundle_start[];
    extern const char _binary_external_bundle_end[];
}

auto logger = openminecraft::log::OMLogger("launcher");

void sighnd(int i)
{
    logger.fatal("signal handler {}", i);
    logger.dumpStacktrace();
    exit(-1);
}

auto main(int argc, char **argv) -> int
{
    openminecraft::log::multithread::registerCurrentThreadName("launcher");

    signal(SIGSEGV, sighnd);
    signal(SIGABRT, sighnd);

    std::vector<std::string> a;
    logger.info("Args:");
    for (int i = 0; i < argc; i++)
    {
        a.emplace_back(argv[i]);
        logger.debug(argv[i]);
    }
    logger.info("Booting kernel...");
    openminecraft::vfs::fsapi.fsMountZipArchive(
        _binary_boot_bundle_start, (uint32_t)(_binary_boot_bundle_end - _binary_boot_bundle_start), "/bootassets");
    // openminecraft::vfs::fsapi.fsMountReal("./bootassets", "/bootassets");
    openminecraft::vfs::fsapi.fsMountZipArchive(_binary_external_bundle_start,
                                                (uint32_t)(_binary_external_bundle_end - _binary_external_bundle_start),
                                                "/external");
    openminecraft::shell::OMApplication app(a);
    int re = app.entry();
    logger.info("Kernel exited with code {}", re);

    return re;
}
