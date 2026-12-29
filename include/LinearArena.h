#ifndef __WTR_LINEARARENA_H__
#define __WTR_LINEARARENA_H__

#include <cstddef>
#include <cstdint>
#include <new>

// The alignment which operator new guarantees by default (MSVC : 16, max_align_t is 8)
#ifndef WTR_ARENA_MAX_ALIGN
#ifdef __STDCPP_DEFAULT_NEW_ALIGNMENT__
#define WTR_ARENA_MAX_ALIGN __STDCPP_DEFAULT_NEW_ALIGNMENT__
#else
#define WTR_ARENA_MAX_ALIGN alignof(std::max_align_t)
#endif
#endif

#define MAX(x, y) (x >= y) ? x : y;
#define MIN(x, y) (x <= y) ? x : y;

namespace wtr
{
	class LinearArena
	{
	private:
		struct Page
		{
			Page* next;
			Page* prev;
			uint8_t* data;

			size_t offset;
			size_t size;

			Page()
				: next(nullptr)
				, prev(nullptr)
				, data(nullptr)
				, offset(0)
				, size(0)
			{
			}

			~Page() = default;

			bool isFull() const
			{
				return offset == size;
			}

			static constexpr size_t MIN_SIZE = 64 * 1024;
		};

	public:
		LinearArena()
			: m_end()
		{
			m_end.prev = &m_end;
			m_end.next = &m_end;
		}

		LinearArena(const LinearArena& other) = delete;
		LinearArena(LinearArena&& other) noexcept
			: LinearArena()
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

		~LinearArena()
		{
			Release();
		}

		LinearArena& operator=(const LinearArena& other) = delete;
		LinearArena& operator=(LinearArena&& other) noexcept
		{
			if (this != &other && other.m_end.next != &other.m_end)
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

	public:
		template<typename T>
		void* allocate()
		{
			const size_t objectSize = sizeof(T);
			const size_t alignSize = alignof(T);

			return allocate(objectSize, alignSize);
		}

		// The alignment must be a power of two, otherwise it returns nullptr
		void* allocate(const size_t objectSize, const size_t alignSize = WTR_ARENA_MAX_ALIGN)
		{
			if (alignSize == 0 || (alignSize & (alignSize - 1)) != 0)
			{
				return nullptr;
			}

			if (objectSize > SIZE_MAX - alignSize - alignof(Page) - sizeof(Page))
			{
				return nullptr;
			}

			Page* fitPage = GetPage(objectSize, alignSize);
			if (fitPage == &m_end)
			{
				// The page starts at the default alignment, so the larger one needs the room for the padding
				const size_t neededSize = objectSize + ((alignSize > WTR_ARENA_MAX_ALIGN) ? alignSize : 0);
				const size_t pageSize = MAX(neededSize, Page::MIN_SIZE);
				const size_t pageAlignSize = alignof(Page);
				const size_t pagePaddingSize = (pageAlignSize - (pageSize % pageAlignSize)) % pageAlignSize;
				const size_t pageOffsetSize = pageSize + pagePaddingSize;
				const size_t totalPageSize = pageOffsetSize + sizeof(Page);

				void* memory = ::operator new(totalPageSize, std::nothrow);
				if (nullptr == memory)
				{
					return nullptr;
				}

				void* pageStart = static_cast<void*>(static_cast<uint8_t*>(memory) + pageOffsetSize);

				Page* newPage = new (pageStart) Page();
				newPage->data = static_cast<uint8_t*>(memory);
				newPage->offset = 0;
				newPage->size = pageSize + pagePaddingSize;

				m_end.next->prev = newPage;
				newPage->prev = &m_end;
				newPage->next = m_end.next;
				m_end.next = newPage;

				fitPage = newPage;
			}

			size_t paddingSize = GetPadding(*fitPage, alignSize);
			size_t totalSize = objectSize + paddingSize;

			void* memoryStart = static_cast<void*>(static_cast<uint8_t*>(fitPage->data) + fitPage->offset + paddingSize);

			fitPage->offset += totalSize;

			return memoryStart;
		}

		// The memory is released all at once by Reset(), so nothing to do for one pointer
		void deallocate(void* pointer)
		{
			(void)pointer;
		}

		void Reset()
		{
			Page* now = m_end.next;
			while (nullptr != now && &m_end != now)
			{
				Page* next = now->next;
				now->offset = 0;
				now = next;
			}
		}

	private :
		size_t GetPadding(const Page& page, const size_t alignSize) const
		{
			const uintptr_t address = reinterpret_cast<uintptr_t>(page.data) + page.offset;
			return (alignSize - (address % alignSize)) % alignSize;
		}

		Page* GetPage(const size_t objectSize, const size_t alignSize)
		{
			Page* fitPage = &m_end;
			Page* current = m_end.next;

			while (current != &m_end)
			{
				size_t paddingSize = GetPadding(*current, alignSize);
				size_t totalSize = objectSize + paddingSize;
				if (!current->isFull() && totalSize <= current->size - current->offset)
				{
					fitPage = current;
					break;
				}

				current = current->next;
			}

			return fitPage;
		}

		void Release()
		{
			Page* now = m_end.next;
			while (nullptr != now && &m_end != now)
			{
				Page* next = now->next;

				if (nullptr != now->data)
				{
					// The page is inside of its own memory
					void* memory = now->data;
					now->~Page();
					::operator delete(memory);
				}

				now = next;
			}
		}

	private:
		Page m_end;
	};
};

#endif // __WTR_LINEARARENA_H__