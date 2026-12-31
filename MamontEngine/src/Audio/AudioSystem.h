#pragma once

#include <soloud/include/soloud.h>

namespace SoLoud
{
    class Soloud;
    class Wav;
}

namespace MamontEngine
{
    class Sound;

    using SoundHandle = SoLoud::handle;

	class AudioSystem
	{
    public:
        AudioSystem();
        ~AudioSystem();

        void Update();

		SoundHandle PlaySound(std::shared_ptr<Sound> sound, bool isLooping = false);

        void PauseSound(SoundHandle handle);
        void ResumeSound(SoundHandle handle);
        void StopSound(SoundHandle handle);

        bool IsPlaying(SoundHandle handle) const;

        
        bool LoadSound(std::string_view inFilePath);

        void StopAll();

	private:
        std::unique_ptr<SoLoud::Soloud> m_Soloud;

        std::unordered_map<SoundHandle, std::shared_ptr<Sound>> m_ActiveSounds;
	};
}