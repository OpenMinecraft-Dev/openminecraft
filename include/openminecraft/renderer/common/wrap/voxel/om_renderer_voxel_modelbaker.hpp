#ifndef OM_RENDERER_VOXEL_MODELBAKER_HPP
#define OM_RENDERER_VOXEL_MODELBAKER_HPP

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace openminecraft::renderer::common::wrap::voxel
{
// One cuboid of an entity model, in Minecraft model units (1 unit = 1/16 block).
// origin is the minimum corner in model space; texOffs is in texture pixels.
struct OMVoxelModelCuboid
{
    glm::vec3 origin = glm::vec3(0.0f);
    glm::vec3 size = glm::vec3(1.0f);
    glm::vec2 texOffs = glm::vec2(0.0f);
    bool mirror = false;
    float inflation = 0.0f;
};

// A hierarchical model part. pivot is in model units; rotation is Euler XYZ in
// degrees. Children inherit the parent's transform.
struct OMVoxelModelPart
{
    std::string name = {};
    glm::vec3 pivot = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f);
    bool visible = true;
    std::vector<OMVoxelModelCuboid> cuboids = {};
    std::vector<std::unique_ptr<OMVoxelModelPart>> children = {};
};

// Fluent part builder, similar to Minecraft's PartDefinition/CubeDefinition.
// The builder keeps a stable pointer into the description's part tree; adding
// more parts does not invalidate it because parts are held by unique_ptr.
class OMVoxelModelDescription
{
  public:
    class PartBuilder
    {
      public:
        explicit PartBuilder(OMVoxelModelPart *part) : part(part)
        {
        }

        auto cuboid(const glm::vec3 &origin, const glm::vec3 &size, const glm::vec2 &texOffs, bool mirror = false,
                    float inflation = 0.0f) -> PartBuilder &
        {
            part->cuboids.push_back({origin, size, texOffs, mirror, inflation});
            return *this;
        }

        auto rotation(const glm::vec3 &degrees) -> PartBuilder &
        {
            part->rotation = degrees;
            return *this;
        }

        auto pivot(const glm::vec3 &p) -> PartBuilder &
        {
            part->pivot = p;
            return *this;
        }

        auto visible(bool value) -> PartBuilder &
        {
            part->visible = value;
            return *this;
        }

        auto child(const std::string &name, const glm::vec3 &pivot) -> PartBuilder
        {
            auto node = std::make_unique<OMVoxelModelPart>();
            node->name = name;
            node->pivot = pivot;
            auto *raw = node.get();
            part->children.push_back(std::move(node));
            return PartBuilder(raw);
        }

        auto node() -> OMVoxelModelPart &
        {
            return *part;
        }
        auto node() const -> const OMVoxelModelPart &
        {
            return *part;
        }

      private:
        OMVoxelModelPart *part;
    };

    explicit OMVoxelModelDescription(const glm::vec2 &textureSize = {64.0f, 64.0f}) : texSize(textureSize)
    {
    }

    auto textureSize() const -> const glm::vec2 &
    {
        return texSize;
    }

    auto textureSize(const glm::vec2 &size) -> OMVoxelModelDescription &
    {
        texSize = size;
        return *this;
    }

    auto part(const std::string &name, const glm::vec3 &pivot = glm::vec3(0.0f)) -> PartBuilder
    {
        auto node = std::make_unique<OMVoxelModelPart>();
        node->name = name;
        node->pivot = pivot;
        auto *raw = node.get();
        rootParts.push_back(std::move(node));
        return PartBuilder(raw);
    }

    auto parts() const -> const std::vector<std::unique_ptr<OMVoxelModelPart>> &
    {
        return rootParts;
    }

    auto clear() -> void
    {
        rootParts.clear();
    }

    // Finds a part by name, depth-first. Returns nullptr when absent.
    auto find(const std::string &name) -> OMVoxelModelPart *
    {
        for (auto &root : rootParts)
        {
            if (auto *found = find(*root, name))
            {
                return found;
            }
        }
        return nullptr;
    }

    auto find(const std::string &name) const -> const OMVoxelModelPart *
    {
        return const_cast<OMVoxelModelDescription *>(this)->find(name);
    }

  private:
    static auto find(OMVoxelModelPart &part, const std::string &name) -> OMVoxelModelPart *
    {
        if (part.name == name)
        {
            return &part;
        }
        for (auto &child : part.children)
        {
            if (auto *found = find(*child, name))
            {
                return found;
            }
        }
        return nullptr;
    }

    glm::vec2 texSize = {64.0f, 64.0f};
    std::vector<std::unique_ptr<OMVoxelModelPart>> rootParts = {};
};

// Baked model structure

class OMVoxelModelBaker
{
  public:
    OMVoxelModelBaker() = default;
};
} // namespace openminecraft::renderer::common::wrap::voxel

#endif
