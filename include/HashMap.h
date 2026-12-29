#ifndef __WTR_HASHMAP_H__
#define __WTR_HASHMAP_H__

#include "HashTable.h"

namespace wtr
{
	template<typename Key, typename Value>
	struct PairSelector
	{
		const Key& operator()(const std::pair<Key, Value>& data) const
		{
			return data.first;
		}
	};

	template<typename Key, typename Value,
		typename Hasher = DefaultHasher<Key>,
		typename Comparer = DefaultComparer<Key>,
		typename Selector = PairSelector<Key, Value>,
		typename Allocator = Arena>
	class HashMap : public HashTable<Key, std::pair<Key, Value>, Hasher, Comparer, Selector, Allocator>
	{
	public :
		using Base = HashTable<Key, std::pair<Key, Value>, Hasher, Comparer, Selector, Allocator>;
		using Base::Base;

		using MappedType = Value;

		Value& operator[](const Key& key)
		{
			return TryEmplace(key).first->second;
		}

		const Value& operator[](const Key& key) const
		{
			auto itr = this->Find(key);

			assert(itr != this->End() && "Invalid Key");

			return itr->second;
		}

	public :
		Value& At(const Key& key)
		{
			auto itr = this->Find(key);

			assert(itr != this->End() && "Invalid Key");

			return itr->second;
		}

		const Value& At(const Key& key) const
		{
			auto itr = this->Find(key);

			assert(itr != this->End() && "Invalid Key");

			return itr->second;
		}

		template<typename... Args>
		std::pair<typename Base::Iterator, bool> TryEmplace(const Key& key, Args&&... args)
		{
			const size_t hash = Hasher()(key);

			size_t index = 0;
			size_t psl = 0;
			if (this->FindSlot(key, hash, index, psl))
			{
				return std::make_pair(typename Base::Iterator(*this, index), false);
			}

			typename Base::Slot newSlot(static_cast<int32_t>(psl), key, Value{ std::forward<Args>(args)... });
			return std::make_pair(this->InsertSlot(newSlot, hash, index), true);
		}
	};
};

#endif // __WTR_HASHMAP_H__