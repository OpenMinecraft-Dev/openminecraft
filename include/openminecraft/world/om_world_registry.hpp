#ifndef OM_WORLD_REGISTRY_HPP
#define OM_WORLD_REGISTRY_HPP

#include "openminecraft/util/om_util_result.hpp"
#include <stdexcept>
#include <unordered_map>
#include <cstdint>
#include <string>
namespace openminecraft::world
{
template <typename K, typename T> class OMWorldRegistry
{
  public:
    OMWorldRegistry() = default;
    ~OMWorldRegistry() = default;

    auto registerItem(K name, T item) -> T &
    {
        nameToId[std::move(name)] = nextId;
        idToRegistry[nextId] = item;
        ++nextId;

        return idToRegistry[nextId - 1];
    }
    auto id(K name) -> util::OMResult<uint32_t, std::string>
    {
        if (nameToId.count(name))
        {
            return nameToId[std::move(name)];
        }
        else
        {
            return std::string("key not found");
        }
    }
    auto getRegistry(K name) -> util::OMResult<T *, std::string>
    {
        if (nameToId.count(name))
        {
            return &idToRegistry[nameToId[std::move(name)]];
        }
        else
        {
            return std::string("key not found");
        }
    }
    auto nameFromId(uint32_t t) -> K &
    {
        for (auto &k : nameToId)
        {
            if (k.second == t)
            {
                return k.first;
            }
        }

        return {};
    }

  private:
    uint32_t nextId = 0;

  public:
    std::unordered_map<K, uint32_t> nameToId;
    std::unordered_map<uint32_t, T> idToRegistry;
};

} // namespace openminecraft::world

#endif // OM_WORLD_REGISTRY_HPP