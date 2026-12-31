#pragma once

#include "Asset/Asset.h"
#include "Utils/MetaReflection.h"
#include <filesystem>
#include "soloud/include/soloud_wav.h"

namespace SoLoud
{
    class Wav;
}

namespace MamontEngine
{
    enum class ESoundFormat : uint8_t
    {

    };

    struct SoundData
    {
        std::vector<uint8_t> Data;
    };

    typedef unsigned int SoundHandle;

	class Sound : public Asset
	{
        //REFLECT();
    public:
        Sound();
        ~Sound();

        virtual bool Load(std::string_view inFilePath) override;

        inline SoLoud::Wav& GetWav()
        {
            return m_Wav;
        }
        inline const SoLoud::Wav &GetWav() const
        {
            return m_Wav;
        }

    private:
        SoLoud::Wav m_Wav;
	};
}

namespace cereal
{
    template<typename Archive>
    void serialize(Archive &ar, MamontEngine::SoundData &data)
    {
        ar(data.Data);
    }
}