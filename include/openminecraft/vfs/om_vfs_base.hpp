#ifndef OM_VFS_BASE_HPP
#define OM_VFS_BASE_HPP

#include "openminecraft/specs/vfsbundle/om_vfsbundle.hpp"
#include "openminecraft/util/om_util_result.hpp"

#include <cstddef>
#include <istream>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>

namespace openminecraft::vfs
{
class OMFsProvider
{
  public:
    virtual ~OMFsProvider()
    {
    }
    virtual auto read(std::string) -> std::shared_ptr<std::istream> = 0;
    virtual auto write(std::string) -> std::shared_ptr<std::ostream>
    {
        throw std::logic_error("not supported");
    }
};

extern std::unordered_map<std::string, std::shared_ptr<OMFsProvider>> fshandlers;

static struct OMFsApi
{
    auto fsRead(std::string path) -> util::OMResult<std::shared_ptr<std::istream>, std::string>;
    auto fsWrite(std::string path) -> util::OMResult<std::shared_ptr<std::ostream>, std::string>;
    auto fsMount(std::shared_ptr<OMFsProvider> p, std::string mountpoint) -> bool;
    auto fsMountTcp(std::string host, std::string port, std::string mountpoint) -> bool;
    auto fsMountReal(std::string root, std::string mountpoint) -> bool;
    auto fsMountBundle(std::shared_ptr<specs::vfsbundle::OMBundle> info, std::string mountpoint) -> bool;
    auto fsMountZipArchive(const char *src, std::size_t length, std::string mountpoint) -> bool;
    auto fsMountZipArchive(std::shared_ptr<std::istream> istr, std::string mountpoint) -> bool;
    auto fsUmount(std::string mountpoint) -> bool;
} fsapi;
} // namespace openminecraft::vfs

#endif
