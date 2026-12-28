#include "Scripting/Script.h"
#include <sol/sol.hpp>
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Utils/Reflection.h"
#include <sol/forward.hpp>

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogScript);
/*    using hs = entt::hashed_string;

    IMPLEMENT_REFLECT_OBJECT(Script)
    {
        meta.base<Asset>();
        //meta.data<&Script::m_Table, entt::as_ref_t>(hs{"Table"}, "LuaTabel");
    }
    FINISH_REFLECT()*/

    bool Script::Load(std::string_view filePath)
    {
        const std::filesystem::path path{std::string{filePath}};

        std::ifstream file(path, std::ios::binary);

        if (!file.is_open())
        {
            ME_LOG(LogScript, Error, "Failed to open script: {}", path.generic_string());

            return false;
        }

        std::string source{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};

        if (file.bad())
        {
            ME_LOG(LogScript, Error, "Failed to read script: {}", path.generic_string());

            return false;
        }

        m_Source   = std::move(source);
        m_FilePath = path;
        m_Loaded   = true;

        return true;
    }
} // namespace MamontEngine
