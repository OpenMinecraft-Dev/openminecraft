#include "openminecraft/vfs/om_vfs_base.hpp"
#include "openminecraft/specs/zip/om_zip.hpp"
#include "openminecraft/util/om_util_memstream.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "openminecraft/vfs/om_vfs_bundlefs.hpp"
#include "openminecraft/vfs/om_vfs_realfs.hpp"
#include "openminecraft/vfs/om_vfs_tcpfs.hpp"
#include "openminecraft/vfs/om_vfs_zipfs.hpp"
#include <cstddef>
#include <iostream>
#include <istream>
#include <memory>
#include <string>
#include <unordered_map>

namespace openminecraft::vfs
{
std::unordered_map<std::string, std::shared_ptr<OMFsProvider>> fshandlers;
auto mountinvaild(std::string mp) -> bool
{
    return mp.empty() || mp[0] != '/' || mp == "/" || mp[mp.length() - 1] == '/';
}
auto OMFsApi::fsUmount(std::string mountpoint) -> bool
{
    if (fshandlers.count(mountpoint))
    {
        fshandlers.erase(mountpoint);
        return true;
    }

    return false;
}

auto OMFsApi::fsMount(std::shared_ptr<OMFsProvider> p, std::string mountpoint) -> bool
{
    if (mountinvaild(mountpoint))
    {
        return false;
    }
    fshandlers[mountpoint] = p;
    return true;
}

auto OMFsApi::fsMountTcp(std::string host, std::string port, std::string mountpoint) -> bool
{
    return fsMount(std::make_shared<OMFsProviderTcp>(host, port), mountpoint);
}
auto OMFsApi::fsMountReal(std::string root, std::string mountpoint) -> bool
{
    return fsMount(std::make_shared<OMFsProviderReal>(root), mountpoint);
}
auto OMFsApi::fsMountBundle(std::shared_ptr<specs::vfsbundle::OMBundle> info, std::string mountpoint) -> bool
{
    return fsMount(std::make_shared<OMFsProviderBundle>(info), mountpoint);
}
auto OMFsApi::fsMountZipArchive(const char *src, std::size_t length, std::string mountpoint) -> bool
{
    return fsMountZipArchive(std::make_shared<util::OMMemoryStream>(src, length), mountpoint);
}
auto OMFsApi::fsMountZipArchive(std::shared_ptr<std::istream> istr, std::string mountpoint) -> bool
{
    auto zip = std::make_shared<specs::zip::OMZip>();
    zip->parse(istr);
    return fsMount(std::make_shared<OMFsProviderZip>(zip), mountpoint);
}
static auto compressPath(std::string vp) -> std::string
{
    std::vector<std::string> pathsegs;
    std::vector<int> slash;
    int i = 0;
    for (auto c : vp)
    {
        if (c == '/')
        {
            slash.push_back(i);
        }
        i++;
    }
    slash.push_back(vp.length());

    for (int i = 0; i < slash.size() - 1; i++)
    {
        pathsegs.push_back(std::string(vp.substr(slash[i] + 1, slash[i + 1] - slash[i] - 1)));
    }

    std::vector<std::string> proc;
    for (auto m : pathsegs)
    {
        if (m == ".")
        {
        }
        else if (m == ".." && !proc.empty())
        {
            proc.erase(proc.end() - 1);
        }
        else
        {
            proc.push_back(m);
        }
    }

    std::string target;
    for (auto m : proc)
    {
        target.append("/").append(m);
    }

    return target;
}
auto OMFsApi::fsRead(std::string fullPath) -> util::OMResult<std::shared_ptr<std::istream>, std::string>
{
    auto pth = compressPath(fullPath);
    for (auto p : fshandlers)
    {
        if (!pth.find(p.first))
        {
            auto r = p.second->read(pth.substr(p.first.length() + 1, pth.length()));
            if (r)
            {
                return r;
            }
            continue;
        }
    }
    return "file not found";
}
auto OMFsApi::fsWrite(std::string fullPath) -> util::OMResult<std::shared_ptr<std::ostream>, std::string>
{
    auto pth = compressPath(fullPath);
    for (auto p : fshandlers)
    {
        if (!pth.find(p.first))
        {
            auto r = p.second->write(pth.substr(p.first.length() + 1, pth.length()));
            if (r)
            {
                return r;
            }
            continue;
        }
    }
    return "file not found";
}
} // namespace openminecraft::vfs
