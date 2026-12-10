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
        REFLECT();
    public:
        explicit Script();
        ~Script();

		virtual void Load(std::string_view filePath) override;

        sol::table &GetEnvironment()
        {
            return *m_Table;
        }

    private:
        std::shared_ptr<sol::table> m_Table;
	};
}