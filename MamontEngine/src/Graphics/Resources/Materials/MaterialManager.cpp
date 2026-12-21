#include "Graphics/Resources/Materials/MaterialManager.h"
#include "Graphics/Resources/Textures/Texture.h"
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

    std::shared_ptr<Material>
    MaterialManager::CreateMaterial(const EMaterialPass pass, const MaterialConstants &data)
    {
        std::lock_guard lock(m_Mutex);
        
        Material *allocatedMaterial = new Material();
        allocatedMaterial->PassType = pass;
        allocatedMaterial->Constants = data;
        allocatedMaterial->BufferIndex = MaterialAllocator::AllocateMaterial(data);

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

        const MaterialConstants matParameters{.ColorFactors = glm::vec4(1.f)};

        Material *newMaterial = new Material();
        newMaterial->PassType = pass;
        newMaterial->Constants = matParameters;
        newMaterial->BufferIndex = MaterialAllocator::AllocateMaterial(matParameters);
         
        return newMaterial;
    }
} // namespace MamontEngine
