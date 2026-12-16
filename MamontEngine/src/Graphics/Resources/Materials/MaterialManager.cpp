#include "Graphics/Resources/Materials/MaterialManager.h"
#include "Graphics/Resources/Texture.h"
#include "MaterialAllocator.h"
#include <cereal/types/memory.hpp>
#include <cereal/archives/binary.hpp>
#include <fstream>
#include "Core/Log.h"

namespace MamontEngine
{
    void MaterialManager::Init()
    {
        MaterialAllocator::Init();

        m_WhiteMaterial = std::shared_ptr<Material>(CreateWhiteMaterial());
        //m_Materials.reserve(2 * 1024);
    }
    void MaterialManager::Shutdown()
    {
        MaterialAllocator::Destroy();
    }

    void MaterialManager::SetupDefaults()
    {
        const std::shared_ptr<Material>& newMaterial{std::shared_ptr<Material>(CreateWhiteMaterial())};
        //m_Materials.push_back(newMaterial);
        const std::string           filePath = DEFAULT_ASSETS_DIRECTORY + "Materials/M_White.masset";
        std::ofstream     file(filePath.data(), std::ios::binary);
        if (!file.is_open())
        {
            Log::Error("Cannot open file: {}", filePath.data());
            return;
        }

        cereal::BinaryOutputArchive archive(file);

        archive(newMaterial);
    }

    std::shared_ptr<Material>
    MaterialManager::CreateMaterial(const EMaterialPass pass, const Material::MaterialConstants &data)
    {
        std::lock_guard lock(m_Mutex);
        
        Material  *allocatedMaterial = MaterialAllocator::AllocateMaterial(pass, data);
        const auto newMaterial{std::shared_ptr<Material>(allocatedMaterial, [](Material *ptr) { 
            MaterialAllocator::Free(ptr);
            delete ptr;    
        })};


        return newMaterial;
    }

    void MaterialManager::DestroyMaterial()
    {

    }

    std::shared_ptr<Material> MaterialManager::GetWhiteMaterial()
    {
        if (!m_WhiteMaterial)
        {
            m_WhiteMaterial = std::shared_ptr<Material>(CreateWhiteMaterial());
        }

        return m_WhiteMaterial;
    }

    Material *CreateWhiteMaterial()
    {
        const EMaterialPass pass{EMaterialPass::MAIN_COLOR};

        const auto whiteTexture = CreateWhiteTexture();

        const Material::MaterialConstants matParameters{.ColorFactors = glm::vec4(1.f)};

        Material *newMaterial = MaterialAllocator::AllocateMaterial(pass, matParameters);
        newMaterial->Name     = "M_White";
        return newMaterial;
    }
} // namespace MamontEngine
