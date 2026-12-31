#pragma once

#include "Asset/Asset.h"

namespace MamontEngine
{
	template<typename T>
	requires std::derived_from<T, Asset>
	class AssetHandle
	{
    public:
        AssetHandle() = default;
		explicit AssetHandle(const UID& id) : m_ID(id)
		{}

		~AssetHandle() = default;

		const UID &GetID() const noexcept
        {
            return m_ID;
        }

		[[nodiscard]] T* Get() const noexcept
		{
            return m_Asset.get();
		}

		[[nodiscard]] std::shared_ptr<T> GetShared() const noexcept
		{
            return m_Asset;
		}

        bool IsLoaded() const noexcept
        {
            return m_Asset && m_Asset->IsLoaded();
        }

		uint32_t UseCount() const
		{
            return m_Asset.use_count();
		}

		explicit operator bool() const noexcept
        {
            return IsLoaded();
		}

		T* operator->() const noexcept
		{
            return Get();
		}

		void SetID(const UID& id)
		{
            m_ID = id;
		}

		void Set(std::shared_ptr<T> inAsset)
		{
            if (inAsset)
                m_ID = inAsset->GetID();
            m_Asset = std::move(inAsset);
		}

		void Reset()
		{
            m_Asset.reset();
            m_ID = UID{0};
		}

	private:
        UID m_ID{0};
        std::shared_ptr<T> m_Asset;
	};
}

namespace cereal
{
	template<typename Archive, typename T>
	void save(Archive& ar, const MamontEngine::AssetHandle<T>& assetHandle)
	{
        ar(cereal::make_nvp("AssetID", assetHandle.GetID()));
	}

	template<typename Archive, typename T>
	void load(Archive& ar, MamontEngine::AssetHandle<T>& assetHandle)
	{
        MamontEngine::UID id{0};
        ar(cereal::make_nvp("AssetID", id));
        assetHandle.Reset();
        assetHandle.SetID(id);
	}
}