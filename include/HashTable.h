#ifndef __WTR_HASHTABLE_H__
#define __WTR_HASHTABLE_H__

#include "DynamicArray.h"

namespace wtr
{
	template<typename T>
	struct DefaultHasher
	{
		size_t operator()(const T& key) const
		{
			return std::hash<T>()(key);
		}
	};

	template<typename T>
	struct DefaultComparer
	{
		bool operator()(const T& lhs, const T& rhs) const
		{
			return lhs == rhs;
		}
	};

	template<typename T>
	struct DefaultSelector
	{
		const T& operator()(const T& data) const
		{
			return data;
		}
	};

	template<bool StoreHash>
	struct SlotState
	{
		static constexpr bool STORE_HASH = false;

		int32_t psl = -1;
	};

	template<>
	struct SlotState<true>
	{
		static constexpr bool STORE_HASH = true;

		int32_t psl = -1;
		uint32_t hash = 0;
	};

	template<typename Key, typename Data = Key,
		typename Hasher = DefaultHasher<Key>,
		typename Comparer = DefaultComparer<Key>, 
		typename Selector = DefaultSelector<Data>,
		typename Allocator = Arena>
	class HashTable
	{
	public:
		// The data exists only while the psl is not -1, an empty slot does not construct it
		// It stores the lower 32 bits of the hash only when they fit in the padding
		struct Slot : SlotState<alignof(Data) >= sizeof(SlotState<true>) && !std::is_scalar_v<Key>>
		{
			using State = typename Slot::SlotState;
			using State::psl;

			union
			{
				Data data;
			};

			Slot()
			{}

			Slot(const Slot& other)
				: State()
			{
				Construct(other);
			}

			Slot(Slot&& other) noexcept
			{
				Construct(std::move(other));
			}

			template<typename... Args>
			Slot(const int32_t newPsl, Args&&... args)
				: data{ std::forward<Args>(args)... }
			{
				psl = newPsl;
			}

			~Slot()
			{
				if constexpr (!std::is_trivially_destructible_v<Data>)
				{
					Clear();
				}
			}

			Slot& operator=(const Slot& other)
			{
				if (this != &other)
				{
					Clear();
					Construct(other);
				}

				return *this;
			}

			Slot& operator=(Slot&& other) noexcept
			{
				if (this != &other)
				{
					Clear();
					Construct(std::move(other));
				}

				return *this;
			}

			bool operator==(const Slot& other) const
			{
				return psl == other.psl && (psl == -1 || data == other.data);
			}

			bool operator!=(const Slot& other) const
			{
				return !(*this == other);
			}

			void Clear()
			{
				if (psl != -1)
				{
					data.~Data();
					psl = -1;
				}
			}

		private :
			void Construct(const Slot& other)
			{
				if (other.psl != -1)
				{
					::new (&data) Data(other.data);
					State::operator=(other);
				}
			}

			void Construct(Slot&& other)
			{
				if (other.psl != -1)
				{
					::new (&data) Data(std::move(other.data));
					State::operator=(other);

					other.Clear();
				}
			}
		};

		template<bool Const, bool Reverse>
		class BaseIterator
		{
		public :
			using ContainerType = std::conditional_t<Const, const HashTable, HashTable>;
			using ElementType = std::conditional_t<Const, const Data, Data>;

			BaseIterator(ContainerType& refTable, const size_t index, const bool begin = false)
				: m_table(&refTable)
				, m_index(index)
				, m_pending(false)
			{
				if (begin)
				{
					if constexpr (Reverse)
					{
						m_index = FindLowerIndex(index);
					}
					else
					{
						m_index = FindUpperIndex(index);
					}
				}
			}

			template<bool ConstOther>
			BaseIterator(const BaseIterator<ConstOther, Reverse>& other)
				: m_table(other.m_table)
				, m_index(other.m_index)
				, m_pending(other.m_pending)
			{}

			~BaseIterator() = default;

			BaseIterator& operator++()
			{
				Resolve();

				if constexpr (Reverse)
				{
					m_index = FindLowerIndex(m_index - 1);
				}
				else
				{
					m_index = FindUpperIndex(m_index + 1);
				}

				return *this;
			}

			BaseIterator& operator--()
			{
				Resolve();

				if constexpr (Reverse)
				{
					m_index = FindUpperIndex(m_index) + 1;
				}
				else
				{
					const size_t lowerIndex = FindLowerIndex(m_index);
					assert(lowerIndex > 0 && "Invalid the hash table's iterator's prefix decrement");

					m_index = lowerIndex - 1;
				}

				return *this;
			}

			BaseIterator operator++(int)
			{
				BaseIterator itr = *this;
				++(*this);
				return itr;
			}

			BaseIterator operator--(int)
			{
				BaseIterator itr = *this;
				--(*this);
				return itr;
			}

			bool operator==(const BaseIterator& other) const
			{
				Resolve();
				other.Resolve();

				return m_table == other.m_table && m_index == other.m_index;
			}

			bool operator!=(const BaseIterator& other) const
			{
				return !(*this == other);
			}

			ElementType* operator->() const
			{
				return &(**this);
			}

			ElementType& operator*() const
			{
				Resolve();

				if constexpr (Reverse)
				{
					assert(m_index > 0 && "Invalid the static array's reverse iterator's index is end");
					return m_table->m_slotList[m_index - 1].data;
				}
				else
				{
					assert(m_index < m_table->MaxSize() && "Invalid the static array's iterator's index is end");
					return m_table->m_slotList[m_index].data;
				}
			}

		private :
			// The iterator returned by Erase looks for the next element when it is first used
			void Resolve() const
			{
				if (m_pending)
				{
					m_index = FindUpperIndex(m_index);
					m_pending = false;
				}
			}

			size_t FindUpperIndex(const size_t startIndex) const
			{
				const size_t endIndex = m_table->MaxSize();
				size_t index = startIndex;
				while (true)
				{
					if (index == endIndex)
					{
						break;
					}

					if (m_table->m_slotList[index].psl != -1)
					{
						break;
					}

					index++;
				}

				return index;
			}

			// Return the index after the closest element below the start index, or 0 if there is none
			size_t FindLowerIndex(const size_t startIndex) const
			{
				size_t index = startIndex;
				while (index != 0 && m_table->m_slotList[index - 1].psl == -1)
				{
					index--;
				}

				return index;
			}

		private:
			template<bool ConstOther, bool ReverseOther>
			friend class BaseIterator;

			friend class HashTable;

			ContainerType* m_table;
			mutable size_t m_index;
			mutable bool m_pending;
		};

		static constexpr bool IsSet = std::is_same_v<Key, Data>;

		using Iterator = std::conditional_t<IsSet, BaseIterator<true, false>, BaseIterator<false, false>>;
		using ConstIterator = BaseIterator<true, false>;

		using ReverseIterator = std::conditional_t<IsSet, BaseIterator<true, true>, BaseIterator<false, true>>;
		using ConstReverseIterator = BaseIterator<true, true>;

	public :
		using KeyType = Key;
		using ValueType = Data;
		using HasherType = Hasher;
		using ComparerType = Comparer;
		using SelectorType = Selector;
		using AllocatorType = Allocator;

		HashTable()
			: m_slotList()
			, m_count(0)
		{}

		HashTable(const HashTable& other)
			: m_slotList(other.m_slotList)
			, m_count(other.m_count)
		{}

		HashTable(HashTable&& other) noexcept
			: m_slotList(std::move(other.m_slotList))
			, m_count(other.m_count)
		{
			other.m_count = 0;
		}

		HashTable(const std::initializer_list<Data>& initList)
			: HashTable()
		{
			for (auto& element : initList)
			{
				Emplace(element);
			}
		}

		virtual ~HashTable() = default;

		HashTable& operator=(const HashTable& other)
		{
			if (this != &other)
			{
				m_slotList = other.m_slotList;
				m_count = other.m_count;
			}

			return *this;
		}

		HashTable& operator=(HashTable&& other)
		{
			if (this != &other)
			{
				m_slotList = std::move(other.m_slotList);
				m_count = other.m_count;

				other.m_count = 0;
			}

			return *this;
		}

		bool operator==(const HashTable& other) const
		{
			if (m_count != other.m_count)
			{
				return false;
			}

			// The slots of the same elements can differ by the capacity and the insertion order
			for (const auto& data : *this)
			{
				const auto itr = other.Find(Selector()(data));
				if (itr == other.End() || !(*itr == data))
				{
					return false;
				}
			}

			return true;
		}

		bool operator!=(const HashTable& other) const
		{
			return !(*this == other);
		}

	public :
		size_t Size() const
		{
			return m_count;
		}

		size_t MaxSize() const
		{
			return m_slotList.Size();
		}

		bool Empty() const
		{
			return m_count == 0;
		}

		// Keep the given number of elements without another rehash
		void Reserve(const size_t newCapacity)
		{
			if (newCapacity > MaxSize() * LOAD_FACTOR)
			{
				Rehash(FindCapacity(0, newCapacity));
			}
		}

		// The number of slots is rounded up to a power of two that holds the current elements
		void Rehash(const size_t newSize)
		{
			DynamicArray<Slot, Allocator> newSlotList;
			newSlotList.Resize(FindCapacity(newSize, m_count));

			for (auto& slot : m_slotList)
			{
				if (slot.psl == -1)
				{
					continue;
				}

				slot.psl = 0;
				PlaceSlot(newSlotList, slot, FindHomeIndex(slot, newSlotList.Size() - 1));
			}

			m_slotList = std::move(newSlotList);
		}

		// Keep the slot list, so that the capacity is reused without a new allocation
		void Clear()
		{
			if (0 == m_count)
			{
				return;
			}

			for (auto& slot : m_slotList)
			{
				slot.Clear();
			}

			m_count = 0;
		}

	public :
		std::pair<Iterator, bool> Insert(const Data& data)
		{
			const size_t hash = Hasher()(Selector()(data));

			size_t index = 0;
			size_t psl = 0;
			if (FindSlot(Selector()(data), hash, index, psl))
			{
				return std::make_pair(Iterator(*this, index), false);
			}

			Slot newSlot(static_cast<int32_t>(psl), data);
			return std::make_pair(InsertSlot(newSlot, hash, index), true);
		}

		template<typename... Args>
		std::pair<Iterator, bool> Emplace(Args&&... args)
		{
			Slot newSlot(0, std::forward<Args>(args)...);
			const size_t hash = Hasher()(Selector()(newSlot.data));

			size_t index = 0;
			size_t psl = 0;
			if (FindSlot(Selector()(newSlot.data), hash, index, psl))
			{
				return std::make_pair(Iterator(*this, index), false);
			}

			newSlot.psl = static_cast<int32_t>(psl);
			return std::make_pair(InsertSlot(newSlot, hash, index), true);
		}

		Iterator Erase(const Key& key)
		{
			const size_t index = FindIndex(key);
			if (index == MaxSize())
			{
				return End();
			}

			return EraseSlot(index);
		}

		Iterator Erase(ConstIterator pos)
		{
			pos.Resolve();

			if (this != pos.m_table || pos.m_index >= MaxSize() || m_slotList[pos.m_index].psl == -1)
			{
				return End();
			}

			return EraseSlot(pos.m_index);
		}

		Iterator Erase(ConstIterator first, ConstIterator last)
		{
			if (this != first.m_table || this != last.m_table)
			{
				return End();
			}

			first.Resolve();
			last.Resolve();

			if (first == last)
			{
				return Iterator(*this, last.m_index);
			}

			const size_t maxIndex = MaxSize();
			size_t length = maxIndex + last.m_index - first.m_index;
			length = (length > maxIndex) && (0 == length % maxIndex) ? maxIndex : length % maxIndex;

			for (size_t offset = 0; offset < length; offset++)
			{
				const size_t index = (offset + first.m_index) % maxIndex;

				auto& oldSlot = m_slotList[index];
				if (oldSlot.psl != -1)
				{
					oldSlot.Clear();
					m_count--;
				}
			}

			size_t firstIndex = first.m_index % maxIndex;
			size_t lastIndex = last.m_index % maxIndex;

			while (true)
			{
				auto& oldSlot = m_slotList[lastIndex];
				if (oldSlot.psl <= 0)
				{
					break;
				}

				const size_t diffIndex = static_cast<size_t>(oldSlot.psl) > length ? length : static_cast<size_t>(oldSlot.psl);
				const size_t nextIndex = (maxIndex + lastIndex - diffIndex) % maxIndex;

				auto& newSlot = m_slotList[nextIndex];
				newSlot = std::move(oldSlot);
				newSlot.psl -= diffIndex;

				firstIndex = (nextIndex + 1) % maxIndex;
				lastIndex = (lastIndex + 1) % maxIndex;
				length = maxIndex + lastIndex - firstIndex;
				length = (length > maxIndex) && (0 == length % maxIndex) ? maxIndex : length % maxIndex;
			}

			return Iterator(*this, first.m_index, true);
		}

		Iterator Find(const Key& key)
		{
			const size_t index = FindIndex(key);
			if (index == MaxSize())
			{
				return End();
			}
			else
			{
				return Iterator(*this, index);
			}
		}

		ConstIterator Find(const Key& key) const
		{
			const size_t index = FindIndex(key);
			if (index == MaxSize())
			{
				return End();
			}
			else
			{
				return ConstIterator(*this, index);
			}
		}

		bool Contains(const Key& key) const
		{
			return FindIndex(key) != MaxSize();
		}

	public :
		// Standard Range Iterator
		Iterator begin() { return Iterator(*this, 0, true); }
		Iterator end() { return Iterator(*this, MaxSize()); }
		ConstIterator begin() const { return ConstIterator(*this, 0, true); }
		ConstIterator end() const { return ConstIterator(*this, MaxSize()); }

		ReverseIterator rbegin() { return ReverseIterator(*this, MaxSize(), true); }
		ReverseIterator rend() { return ReverseIterator(*this, 0); }
		ConstReverseIterator rbegin() const { return ConstReverseIterator(*this, MaxSize(), true); }
		ConstReverseIterator rend() const { return ConstReverseIterator(*this, 0); }

	public:
		Iterator Begin() { return Iterator(*this, 0, true); }
		Iterator End() { return Iterator(*this, MaxSize()); }
		ConstIterator Begin() const { return ConstIterator(*this, 0, true); }
		ConstIterator End() const { return ConstIterator(*this, MaxSize()); }

		ReverseIterator rBegin() { return ReverseIterator(*this, MaxSize(), true); }
		ReverseIterator rEnd() { return ReverseIterator(*this, 0); }
		ConstReverseIterator rBegin() const { return ConstReverseIterator(*this, MaxSize(), true); }
		ConstReverseIterator rEnd() const { return ConstReverseIterator(*this, 0); }

	protected :
		// Return true with the index of the key, otherwise the index and the psl are where the key must be inserted
		bool FindSlot(const Key& key, const size_t hash, size_t& index, size_t& psl) const
		{
			if (0 == MaxSize())
			{
				index = 0;
				psl = 0;

				return false;
			}

			const size_t mask = MaxSize() - 1;
			const Slot* slotList = m_slotList.Data();

			size_t nowIndex = hash & mask;
			size_t nowPsl = 0;
			bool found = false;

			while (true)
			{
				const Slot& slot = slotList[nowIndex];
				if (slot.psl == -1 || nowPsl > static_cast<size_t>(slot.psl))
				{
					break;
				}

				if (Comparer()(key, Selector()(slot.data)))
				{
					found = true;
					break;
				}

				nowIndex = (nowIndex + 1) & mask;
				nowPsl++;
			}

			index = nowIndex;
			psl = nowPsl;

			return found;
		}

		// Insert the new key at the position from FindSlot
		Iterator InsertSlot(Slot& newSlot, const size_t hash, size_t index)
		{
			if (m_count >= MaxSize() * LOAD_FACTOR)
			{
				Rehash(MaxSize() * 2);

				size_t psl = 0;
				FindSlot(Selector()(newSlot.data), hash, index, psl);
				newSlot.psl = static_cast<int32_t>(psl);
			}

			if constexpr (Slot::STORE_HASH)
			{
				newSlot.hash = static_cast<uint32_t>(hash);
			}

			PlaceSlot(m_slotList, newSlot, index);
			m_count++;

			return Iterator(*this, index);
		}

	private :
		size_t FindIndex(const Key& key) const
		{
			if (Empty())
			{
				return MaxSize();
			}

			size_t index = 0;
			size_t psl = 0;
			return FindSlot(key, Hasher()(key), index, psl) ? index : MaxSize();
		}

		static size_t FindHomeIndex(const Slot& slot, const size_t mask)
		{
			if constexpr (Slot::STORE_HASH)
			{
				if (mask <= UINT32_MAX)
				{
					return slot.hash & mask;
				}
			}

			return Hasher()(Selector()(slot.data)) & mask;
		}

		static size_t FindCapacity(const size_t slotCount, const size_t dataCount)
		{
			size_t capacity = 4;
			while ((capacity < slotCount || capacity * LOAD_FACTOR < dataCount) && capacity <= SIZE_MAX / 2)
			{
				capacity *= 2;
			}

			return capacity;
		}

		static void PlaceSlot(DynamicArray<Slot, Allocator>& slotList, Slot& newSlot, size_t index)
		{
			const size_t mask = slotList.Size() - 1;

			while (slotList[index].psl != -1)
			{
				if (newSlot.psl > slotList[index].psl)
				{
					std::swap(newSlot, slotList[index]);
				}

				index = (index + 1) & mask;
				newSlot.psl++;
			}

			slotList[index] = std::move(newSlot);
		}

		Iterator EraseSlot(const size_t erasedIndex)
		{
			const size_t mask = MaxSize() - 1;
			size_t index = erasedIndex;
			size_t nextIndex = (index + 1) & mask;

			while (m_slotList[nextIndex].psl > 0)
			{
				m_slotList[index] = std::move(m_slotList[nextIndex]);
				m_slotList[index].psl--;

				index = nextIndex;
				nextIndex = (nextIndex + 1) & mask;
			}

			m_slotList[index].Clear();
			m_count--;

			Iterator next(*this, erasedIndex);
			next.m_pending = true;

			return next;
		}

	private :
		DynamicArray<Slot, Allocator> m_slotList;
		size_t m_count;

		inline static float LOAD_FACTOR = 0.7f;
	};
};
#endif // __WTR_HASHTABLE_H__