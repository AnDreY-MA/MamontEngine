#pragma once

#include <cereal/access.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "Math/Color.h"
#include "Core/UID.h"
#include <filesystem>
#include "ECS/Components/MeshComponent.h"
#include "Asset/AssetManager.h"

namespace cereal
{
    template <typename Archive>
    void save(Archive &archive, const glm::vec3 &vector)
    {
        archive(vector.x, vector.y, vector.z);
    }

    template <typename Archive>
    void load(Archive &archive, glm::vec3 &vector)
    {
        archive(vector.x, vector.y, vector.z);
    }

    template <typename Archive>
    void save(Archive &archive, const glm::quat &quat)
    {
        archive(quat.x, quat.y, quat.z);
    }

    template <typename Archive>
    void load(Archive &archive, glm::quat &quat)
    {
        archive(quat.x, quat.y, quat.z);
    }

    template <typename Archive>
    void serialize(Archive& archive, MamontEngine::Color& color)
    {
        archive(cereal::make_nvp("R", color.R), cereal::make_nvp("G", color.G), cereal::make_nvp("B", color.B), cereal::make_nvp("A", color.A));
    }

    template <typename Archive>
    void save(Archive &archive, const std::filesystem::path& path)
    {
        const std::string s = path.generic_string();
        archive(s);
    }

    template <typename Archive>
    void load(Archive &archive, std::filesystem::path &path)
    {
        std::string s{};
        archive(s);

        path = std::filesystem::path{s};
    }

    template <typename Archive>
    void save(Archive &archive, const MamontEngine::MeshComponent &component)
    {
        const MamontEngine::UID
        assetID = component.Mesh ? static_cast<uint64_t>(component.Mesh->GetID()) : 0;
        archive(cereal::make_nvp("AssetID", assetID));
    }
    template <typename Archive>
    void load(Archive &archive, MamontEngine::MeshComponent &component)
    {
        MamontEngine::UID assetID{};
        archive(cereal::make_nvp("AssetID", assetID));

        component.Mesh = MamontEngine::AssetManager::Get().LoadAsset<MamontEngine::Model>(MamontEngine::UID{assetID});
        if (!component.Mesh)
        {
            fmt::println("MeshComponent: mesh is not valid");
        }
    }
}