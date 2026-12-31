#pragma once

namespace MamontEngine
{
	struct NameComponent
	{
        NameComponent() = default;
        NameComponent(const NameComponent &) = default;
        NameComponent(const std::string_view &inName) : Name(inName)
        {
        
        }
        std::string Name;
	};
}

namespace cereal
{
    template <typename Archive>
    void serialize(Archive &ar, MamontEngine::NameComponent& component)
    {
        ar(cereal::make_nvp("Name", component.Name));
    }
}