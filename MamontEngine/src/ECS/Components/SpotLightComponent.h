#pragma once

#include "ECS/Components/LightComponent.h"

namespace MamontEngine
{
	struct SpotLightComponent : public LightComponent
	{
        REFLECT()
    public:

		float Radius{4.f};
        float InnerAngle{5.f};
        float OuterAngle{5.f};

    private:
		friend class cereal::access;

        template <class Archive>
        void serialize(Archive &ar)
        {
            ar(cereal::make_nvp("component", cereal::base_class<LightComponent>(this)));
            ar(cereal::make_nvp("radius", Radius));
            ar(cereal::make_nvp("InnerAngle", InnerAngle));
            ar(cereal::make_nvp("OuterAngle", OuterAngle));
        }
	};
}