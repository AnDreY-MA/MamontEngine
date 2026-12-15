#include "Scripting/Script.h"
#include <sol/sol.hpp>
#include "Core/Engine.h"
#include "Core/Log.h"
#include "Utils/Reflection.h"
#include <sol/forward.hpp>

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogScript);
    using hs = entt::hashed_string;

    IMPLEMENT_REFLECT_OBJECT(Script)
    {
        meta.base<Asset>();
        meta.data<&Script::m_Table, entt::as_ref_t>(hs{"Table"}, "LuaTabel");
    }
    FINISH_REFLECT()

    Script::Script()
    {
        m_Type = EAssetType::Script;
    }

    Script::~Script()
    {
    }

    bool Script::Load(std::string_view filePath)
    {
        auto &luaState = MEngine::Get().GetScriptSystem()->GetState();

        const auto loadResult = luaState.safe_script_file(filePath.data(), &sol::script_pass_on_error);
        if (!loadResult.valid())
        {
            sol::error error = loadResult;
            Log::Error("Failed load script: {}. \nError: {}", filePath.data(), error.what());

            return false;
        }

        if (loadResult.return_count() == 1 && loadResult[0].is<sol::table>())
        {
            m_Table = std::make_shared<sol::table>(loadResult[0].as<sol::table>());
            ME_LOG(LogScript, Info, "Success creating table");
        }
        else
        {
            ME_LOG(LogScript, Warning, "Missing expression");
            return false;
        }

        m_Loaded          = true;
        m_FilePath        = filePath.data();

        return true;
    }
} // namespace MamontEngine
