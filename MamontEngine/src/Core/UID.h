#pragma once

namespace MamontEngine
{
	class UID
	{
    public:
        UID();
        UID(uint64_t inId);

		UID(const UID &) = default;

        explicit operator uint64_t() const noexcept
        {
            return m_Id;
        }

        operator bool() const
        {
            return m_Id != 0;
        }

        auto operator<=>(const UID &) const = default;

	private:
        uint64_t m_Id;
	};
}

namespace cereal
{
    template <typename Archive>
    void save(Archive &archive, const MamontEngine::UID &uid)
    {
        const uint64_t value = static_cast<uint64_t>(uid);
        archive(value);
    }

    template <typename Archive>
    void load(Archive &archive, MamontEngine::UID &uid)
    {
        uint64_t value{};
        archive(value);

        uid = MamontEngine::UID{value};
    }
} // namespace cereal

namespace std
{
    template <typename T>
    struct hash;

    template<>
    struct hash<MamontEngine::UID>
    {
        std::size_t operator()(const MamontEngine::UID& inID) const
        {
            return static_cast<uint64_t>(inID);
        }
    };
}