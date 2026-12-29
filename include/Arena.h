#ifndef __WTR_ARENA_H__
#define __WTR_ARENA_H__

#include <cstddef>
#include <cstdint>
#include <new>

// The alignment which operator new guarantees by default (MSVC : 16, max_align_t is 8)
#ifdef __STDCPP_DEFAULT_NEW_ALIGNMENT__
#define WTR_ARENA_MAX_ALIGN __STDCPP_DEFAULT_NEW_ALIGNMENT__
#else
#define WTR_ARENA_MAX_ALIGN alignof(std::max_align_t)
#endif

namespace wtr
{
	class Arena
	{
		private :
			struct Page
			{
				Page* next;
				Page* prev;
				void* data;
				size_t alignSize;

				Page()
					: next(nullptr)
					, prev(nullptr)
					, data(nullptr)
					, alignSize(0)
				{}

				~Page() = default;
			};

		public :
			Arena()
				: m_end()
			{
				m_end.prev = &m_end;
				m_end.next = &m_end;
			}

			Arena(const Arena& other) = delete;
			Arena(Arena&& other) noexcept
				: Arena()
			{
				if (other.m_end.next != &other.m_end)
				{
					m_end.next = other.m_end.next;
					m_end.prev = other.m_end.prev;
					m_end.next->prev = &m_end;
					m_end.prev->next = &m_end;

					other.m_end.next = &other.m_end;
					other.m_end.prev = &other.m_end;
				}
			}

			~Arena()
			{
				Release();
			}

			Arena& operator=(const Arena& other) = delete;
			Arena& operator=(Arena&& other) noexcept
			{
				if (this != &other && &other.m_end != other.m_end.prev)
				{
					Release();

					m_end.next = other.m_end.next;
					m_end.prev = other.m_end.prev;
					m_end.next->prev = &m_end;
					m_end.prev->next = &m_end;

					other.m_end.next = &other.m_end;
					other.m_end.prev = &other.m_end;
				}

				return *this;
			}

		public :
			template<typename T>
			void* Allocate()
			{
				return Allocate(sizeof(T), alignof(T));
			}

			// The alignment must be a power of two, otherwise it returns nullptr
			void* Allocate(const size_t memorySize, const size_t alignSizeInput = WTR_ARENA_MAX_ALIGN)
			{
				if (alignSizeInput == 0 || (alignSizeInput & (alignSizeInput - 1)) != 0)
				{
					return nullptr;
				}

				const size_t alignSize = (alignSizeInput > alignof(Page)) ? alignSizeInput : alignof(Page);
				if (memorySize > SIZE_MAX - alignSize - sizeof(Page))
				{
					return nullptr;
				}

				const size_t paddingSize = (alignSize - (memorySize % alignSize)) % alignSize;
				const size_t offsetSize = memorySize + paddingSize;
				const size_t totalSize = offsetSize + sizeof(Page);

				void* memory = (alignSize > WTR_ARENA_MAX_ALIGN)
					? ::operator new(totalSize, std::align_val_t(alignSize), std::nothrow)
					: ::operator new(totalSize, std::nothrow);
				if (nullptr == memory)
				{
					return nullptr;
				}

				void* pageOffset = static_cast<void*>(static_cast<uint8_t*>(memory) + offsetSize);
				
				Page* newPage = new (pageOffset) Page();
				newPage->data = memory;
				newPage->alignSize = alignSize;

				m_end.prev->next = newPage;
				newPage->prev = m_end.prev;
				newPage->next = &m_end;
				m_end.prev = newPage;

				return memory;
			}

			void Deallocate(void* pointer)
			{
				if (nullptr == pointer)
				{
					return;
				}

				Page* now = m_end.next;
				while (nullptr != now && &m_end != now)
				{
					Page* prev = now->prev;
					Page* next = now->next;

					if (pointer == now->data)
					{
						Free(now);

						prev->next = next;
						next->prev = prev;

						return;
					}

					now = next;
				}
			}

		private :
			void Free(Page* page)
			{
				void* memory = page->data;
				const size_t alignSize = page->alignSize;

				page->~Page();

				if (alignSize > WTR_ARENA_MAX_ALIGN)
				{
					::operator delete(memory, std::align_val_t(alignSize));
				}
				else
				{
					::operator delete(memory);
				}
			}

			void Release()
			{
				Page* now = m_end.next;
				while (nullptr != now && &m_end != now)
				{
					Page* next = now->next;

					if (nullptr != now->data)
					{
						Free(now);
					}

					now = next;
				}
			}

		private :
			Page m_end;
	};
};

#endif // __WTR_ARENA_H__