#include "Scripting/ScriptInstance.h"
#include "Core/Log.h"

namespace MamontEngine
{
    DEFINE_LOG_CATEGORY(LogScriptInstance);

    bool ScriptInstance::Initialize(sol::state &luaState, const Script &script, Entity owner)
    {
        m_Environment = sol::environment(luaState, sol::create, luaState.globals());

        m_Owner = owner;

        const sol::protected_function_result result = luaState.safe_script(script.GetSource(), m_Environment, sol::script_pass_on_error);

        if (!result.valid())
        {
            sol::error error = result;
            ME_LOG(LogScriptInstance, Error, "Failed to execute script: {}", error.what());
            return false;
        }

        if (result.return_count() != 1 || !result.get<sol::object>().is<sol::table>())
        {
            ME_LOG(LogScriptInstance, Error, "Script must return a table");
            return false;
        }

        m_Table = result.get<sol::table>();
        m_Table["Owner"] = m_Owner;

        m_OnBegin  = m_Table["OnBegin"];
        m_OnUpdate = m_Table["OnUpdate"];
        m_OnEnd    = m_Table["OnEnd"];

        m_Initialized = true;

        return true;
    }

    void ScriptInstance::BeginPlay()
    {
        if (!m_Initialized)
            return;

        CallFunction(m_OnBegin, "OnBegin");
    }
    
    void ScriptInstance::Update(float deltaTime)
    {
        if (!m_Initialized)
            return;
        CallFunction(m_OnUpdate, "OnUpdate", deltaTime);

    }
    
    void ScriptInstance::EndPlay()
    {
        if (!m_Initialized)
            return;

        CallFunction(m_OnEnd, "OnEnd");
    }
    
    template <typename... Args>
    bool ScriptInstance::CallFunction(const sol::protected_function &function, std::string_view functionName, Args&&... args)
    {
        if (!function.valid())
            return true;

        const sol::protected_function_result result = function(m_Table, std::forward<Args>(args)...);

        if (result.valid())
            return true;

        const sol::error error = result;
        ME_LOG(LogScriptInstance, Error, "Lua function '{}' failed: {}", functionName, error.what());

        return false;
    }
} // namespace MamontEngine