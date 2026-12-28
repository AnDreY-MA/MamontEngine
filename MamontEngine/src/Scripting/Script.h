#pragma once

#include "Asset/Asset.h"
#include "Utils/MetaReflection.h"

namespace sol
{
    template <bool b>
    class basic_reference;
    using reference = basic_reference<false>;

    template <bool, typename>
    class basic_table_core;
    template <bool b>
    using table_core = basic_table_core<b, reference>;
    using table      = table_core<false>;
} // namespace sol

namespace MamontEngine
{
	class Script : public Asset
	{
        //REFLECT();
    public:
        Script()
        {
            m_Type = EAssetType::Script;
        }

        ~Script() = default;

		virtual bool Load(std::string_view filePath) override;

         [[nodiscard]]
        const std::string &GetSource() const noexcept
        {
            return m_Source;
        }

    private:
        friend class cereal::access;
        std::string m_Source;

        template<typename Archive>
        friend void serialize(Archive& ar)
        {
            ar(m_Source);
        }
	};
}