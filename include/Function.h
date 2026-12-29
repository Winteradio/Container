#ifndef __WTR_FUNCTION_H__
#define __WTR_FUNCTION_H__

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

namespace wtr
{
	template<typename Signature, size_t Capacity = 64>
	class Function;

	// Move only callable holder, the callable lives inside the object (no heap allocation).
	// A callable bigger than Capacity is a compile error, so raise the Capacity or shrink the capture.
	template<typename Result, typename... Args, size_t Capacity>
	class Function<Result(Args...), Capacity>
	{
	public :
		Function() noexcept
			: m_invoke(nullptr)
			, m_manage(nullptr)
		{}

		Function(std::nullptr_t) noexcept
			: Function()
		{}

		template<typename Func, typename = std::enable_if_t<!std::is_same<std::decay_t<Func>, Function>::value>>
		Function(Func&& func)
			: Function()
		{
			using Callable = std::decay_t<Func>;

			static_assert(sizeof(Callable) <= Capacity, "The callable is bigger than the Capacity of the Function");
			static_assert(alignof(Callable) <= alignof(std::max_align_t), "The callable is over aligned");
			static_assert(std::is_nothrow_move_constructible<Callable>::value, "The callable must be nothrow move constructible");

			// A null function pointer is an empty Function, not a callable
			if constexpr (std::is_pointer<Callable>::value)
			{
				if (nullptr == func)
				{
					return;
				}
			}

			new (&m_storage) Callable(std::forward<Func>(func));
			m_invoke = &Invoke<Callable>;
			m_manage = &Manage<Callable>;
		}

		Function(const Function& other) = delete;
		Function(Function&& other) noexcept
			: Function()
		{
			MoveFrom(other);
		}

		~Function()
		{
			Reset();
		}

		Function& operator=(const Function& other) = delete;
		Function& operator=(Function&& other) noexcept
		{
			if (this != &other)
			{
				Reset();
				MoveFrom(other);
			}

			return *this;
		}

		Function& operator=(std::nullptr_t) noexcept
		{
			Reset();
			return *this;
		}

	public :
		// Calling an empty Function is not allowed, check it with the bool operator
		Result operator()(Args... args)
		{
			return m_invoke(&m_storage, std::forward<Args>(args)...);
		}

		explicit operator bool() const noexcept
		{
			return nullptr != m_invoke;
		}

		void Reset() noexcept
		{
			if (nullptr != m_manage)
			{
				m_manage(eManage::eDestroy, &m_storage, nullptr);
			}

			m_invoke = nullptr;
			m_manage = nullptr;
		}

	private :
		enum class eManage
		{
			eMove,
			eDestroy,
		};

		using InvokeFunc = Result(*)(void*, Args&&...);
		using ManageFunc = void(*)(eManage, void*, void*);

		template<typename Callable>
		static Result Invoke(void* storage, Args&&... args)
		{
			return (*static_cast<Callable*>(storage))(std::forward<Args>(args)...);
		}

		// eMove : the callable of the source is moved into the destination and destroyed
		template<typename Callable>
		static void Manage(const eManage manage, void* destination, void* source)
		{
			if (eManage::eMove == manage)
			{
				Callable* from = static_cast<Callable*>(source);
				new (destination) Callable(std::move(*from));
				from->~Callable();
			}
			else
			{
				static_cast<Callable*>(destination)->~Callable();
			}
		}

		void MoveFrom(Function& other) noexcept
		{
			if (nullptr == other.m_manage)
			{
				return;
			}

			other.m_manage(eManage::eMove, &m_storage, &other.m_storage);

			m_invoke = other.m_invoke;
			m_manage = other.m_manage;

			other.m_invoke = nullptr;
			other.m_manage = nullptr;
		}

	private :
		alignas(std::max_align_t) unsigned char m_storage[Capacity];
		InvokeFunc m_invoke;
		ManageFunc m_manage;
	};
};

#endif // __WTR_FUNCTION_H__
