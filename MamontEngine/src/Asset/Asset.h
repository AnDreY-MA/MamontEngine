#pragma once

#include <filesystem>
#include <cereal/cereal.hpp>
#include <cereal/archives/portable_binary.hpp>
#include "Core/UID.h"

#include "Asset/AssetType.h"

namespace MamontEngine
{
	class Asset
	{
    public:
        Asset() = default;

        virtual ~Asset() = default;

		virtual bool Load(std::string_view filePath) = 0;

        const std::filesystem::path& GetPath() const
        {
            return m_FilePath;
        }

		std::string GetPathFile() const
        {
            return m_FilePath.string();
        }

		std::string GetName() const
		{
            return m_FilePath.stem().string();
		}

        EAssetType GetType() const noexcept { return m_Type; }

        bool IsLoaded() const noexcept { return m_Loaded; }

        const UID& GetID() const noexcept { return ID; }
        
    protected:
        Asset(std::string_view inPath) : m_FilePath(inPath.data())
        {

        }

        Asset(UID id)
            : ID(id)
        {
            
        }

	protected:
        std::filesystem::path m_FilePath;
        std::string           m_Name{std::string("")};

        UID ID{};

        EAssetType m_Type{EAssetType::None};

        bool m_Loaded{false};

	private:
        friend class cereal::access;
        friend class AssetManager;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(cereal::make_nvp("filePath", m_FilePath));
        }
	};
}