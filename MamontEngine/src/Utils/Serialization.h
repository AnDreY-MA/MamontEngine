#pragma once

#include <cereal/access.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "Math/Color.h"
#include "Core/UID.h"
#include <filesystem>
#include "Asset/AssetManager.h"
#include "Asset/AssetHandle.h"
#include <ECS/Components/MeshComponent.h>

namespace cereal
{
    template <typename Archive>
    void serialize(Archive &archive, glm::vec2 &vector)
    {
        archive(vector.x, vector.y);
    }

    template <typename Archive>
    void serialize(Archive &archive, glm::vec3 &vector)
    {
        archive(vector.x, vector.y, vector.z);
    }

    template <typename Archive>
    void serialize(Archive &archive, glm::vec4 &vector)
    {
        archive(vector.x, vector.y, vector.z, vector.w);
    }

    template <typename Archive>
    void serialize(Archive &archive, glm::quat &quat)
    {
        archive(quat.x, quat.y, quat.z);
    }

    template <class Archive>
    void serialize(Archive &archive, MamontEngine::Transform& transform)
    {
        archive(cereal::make_nvp("Position", transform.Position), 
            cereal::make_nvp("Rotation", transform.Rotation), 
            cereal::make_nvp("Scale", transform.Scale)
        );
    }

    template <class Archive, glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
    void serialize(Archive &archive, glm::mat<C, R, T, Q> &mat)
    {
        for (glm::length_t col = 0; col < C; ++col)
        {
            for (glm::length_t row = 0; row < R; ++row)
            {
                archive(mat[col][row]);
            }
        }
    }

    template <typename Archive>
    void serialize(Archive& archive, MamontEngine::Color& color)
    {
        archive(cereal::make_nvp("R", color.R), cereal::make_nvp("G", color.G), cereal::make_nvp("B", color.B), cereal::make_nvp("A", color.A));
    }

    template <typename Archive>
    void serialize(Archive &archive, MamontEngine::AABB &aabb)
    {
        archive(aabb.Min, aabb.Max);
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
        archive(cereal::make_nvp("Mesh", component.Mesh));
    }

    template <typename Archive>
    void load(Archive &archive, MamontEngine::MeshComponent &component)
    {
        using namespace MamontEngine;

        archive(cereal::make_nvp("Mesh", component.Mesh));

        if (!component.Mesh.GetID())
            return;

        component.Mesh.Set(AssetManager::Get().LoadAsset<Model>(component.Mesh.GetID()));

        if (!component.Mesh)
        {
            fmt::println("MeshComponent: failed to load asset {}", static_cast<uint64_t>(component.Mesh.GetID()));
        }
    }
}