#pragma once

#include "Material.h"
#include <mutex>

namespace MamontEngine
{
	class MaterialManager
	{
    public:
        void Init();
        void Shutdown();

		void SetupDefaults();

		static MaterialManager& Get()
        {
            static MaterialManager instance;
            return instance;
        }

		std::shared_ptr<Material>
        CreateMaterial(const EMaterialPass pass, const Material::MaterialConstants &data);

	private:
        std::vector<std::shared_ptr<Material>> m_Materials;

		std::mutex m_Mutex;
	};

	Material *CreateWhiteMaterial();
}