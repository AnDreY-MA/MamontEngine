#pragma once

namespace MamontEngine
{
	template<typename T, typename Ret, typename ...Args>
	class Function
	{
    public:
		explicit Function(T f)
			: m_F(std::move(f))
		{

		}

		Ret operator()(Args... args)
		{
            return m_F(std::forward<Args>(args)...);
		}

	private:
        T m_F;
	};
}