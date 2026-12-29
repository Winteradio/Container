#include <gtest/gtest.h>

#include "Variant.h"
#include "List.h"
#include "DynamicArray.h"
#include "StaticArray.h"
#include "HashSet.h"
#include "HashMap.h"
#include "Arena.h"
#include "LinearArena.h"
#include "TLSFArena.h"
#include "BitRange.h"
#include "Function.h"

#include <Log/include/Log.h>

#include <memory>
#include <vector>
#include <string>
#include <algorithm>
#include <type_traits>
#include <cstring>
#include <cstdint>
#include <unordered_map>
#include <random>

class LogEnvironment : public ::testing::Environment
{
	public :
		void SetUp() override
		{
			Log::Init(1024, Log::Enum::eMode_Print, Log::Enum::eLevel_Type);
		}
};

static ::testing::Environment* const s_logEnvironment = ::testing::AddGlobalTestEnvironment(new LogEnvironment);

template<typename Container>
static auto ToVector(Container& container)
{
	std::vector<std::decay_t<decltype(*container.begin())>> result;
	for (const auto& value : container)
	{
		result.push_back(value);
	}

	return result;
}

// Counts the live instances, so a leak or a double destruction fails the test.
struct TrackedObject
{
	static inline int s_alive = 0;

	int m_id;

	TrackedObject() : m_id(0) { ++s_alive; LOGINFO() << "TrackedObject Default Constructor"; }
	TrackedObject(int id) : m_id(id) { ++s_alive; LOGINFO() << "TrackedObject Constructor : " << m_id; }
	~TrackedObject() { --s_alive; LOGINFO() << "TrackedObject Destructor : " << m_id; }

	TrackedObject(const TrackedObject& other) : m_id(other.m_id)
	{
		++s_alive;
		LOGINFO() << "TrackedObject Copy Constructor : " << m_id;
	}

	TrackedObject(TrackedObject&& other) noexcept : m_id(other.m_id)
	{
		++s_alive;
		other.m_id = -1;
		LOGINFO() << "TrackedObject Move Constructor : " << m_id;
	}

	TrackedObject& operator=(const TrackedObject& other)
	{
		m_id = other.m_id;
		LOGINFO() << "TrackedObject Copy Assign : " << m_id;
		return *this;
	}

	TrackedObject& operator=(TrackedObject&& other) noexcept
	{
		m_id = other.m_id;
		other.m_id = -1;
		LOGINFO() << "TrackedObject Move Assign : " << m_id;
		return *this;
	}

	bool operator==(const TrackedObject& other) const { return m_id == other.m_id; }
};

TEST(List, BasicPushPopAndFrontBack)
{
	wtr::List<int> list;
	list.PushBack(1);
	list.PushBack(2);
	list.PushFront(0);

	EXPECT_EQ(list.Front(), 0);
	EXPECT_EQ(list.Back(), 2);
	EXPECT_EQ(list.Size(), 3u);

	list.PopFront();
	list.PopBack();

	EXPECT_EQ(list.Size(), 1u);
	EXPECT_EQ(list.Front(), 1);
}

TEST(List, InitializerListAndIteration)
{
	wtr::List<int> list = { 1, 2, 3, 4, 5 };

	std::vector<int> forward;
	for (const auto& value : list)
	{
		forward.push_back(value);
	}

	std::vector<int> reverse;
	auto itr = list.rBegin();
	while (itr != list.rEnd())
	{
		reverse.push_back(*itr);
		++itr;
	}

	const std::vector<int> expectedForward = { 1, 2, 3, 4, 5 };
	const std::vector<int> expectedReverse = { 5, 4, 3, 2, 1 };

	EXPECT_EQ(forward, expectedForward);
	EXPECT_EQ(reverse, expectedReverse);
}

TEST(List, InsertFindErase)
{
	wtr::List<int> list = { 10, 20, 30 };

	auto itr = list.Begin();
	++itr;

	list.Insert(itr, 99);
	const std::vector<int> afterInsert = { 10, 99, 20, 30 };
	EXPECT_EQ(ToVector(list), afterInsert);

	itr = list.Find(20);
	list.Erase(itr);

	const std::vector<int> afterErase = { 10, 99, 30 };
	EXPECT_EQ(ToVector(list), afterErase);
	EXPECT_EQ(list.Size(), 3u);
	EXPECT_TRUE(list.Find(20) == list.End());
}

TEST(List, RemoveByValue)
{
	wtr::List<int> list = { 1, 2, 1, 3, 1 };
	list.Remove(1);

	const std::vector<int> expected = { 2, 3 };
	EXPECT_EQ(list.Size(), 2u);
	EXPECT_EQ(ToVector(list), expected);
}

TEST(List, Splice)
{
	// 5a. Whole-list splice: every node of 'donor' moves to the end of 'target' in one call.
	wtr::List<int> target = { 1, 2, 3 };
	wtr::List<int> donor = { 4, 5, 6 };

	target.Splice(target.End(), donor);
	EXPECT_EQ(target.Size(), 6u);
	EXPECT_EQ(donor.Size(), 0u);

	// 5b. Single-element splice: only '100' moves from 'single' to the front of 'target'.
	wtr::List<int> single = { 100, 200 };
	auto singleItr = single.Begin();

	target.Splice(target.Begin(), single, singleItr);
	EXPECT_EQ(target.Size(), 7u);
	EXPECT_EQ(single.Size(), 1u);
	EXPECT_EQ(target.Front(), 100);

	// 5c. Range splice: [rangeFirst, rangeLast) == just '7' moves into the middle of 'target'.
	wtr::List<int> range = { 7, 8, 9, 10 };
	auto rangeFirst = range.Begin();
	auto rangeLast = range.Begin();
	++rangeLast;

	auto middle = target.Begin();
	++middle;

	target.Splice(middle, range, rangeFirst, rangeLast);
	EXPECT_EQ(target.Size(), 8u);
	EXPECT_EQ(range.Size(), 3u);
}

TEST(List, MoveConstructionAndAssignment)
{
	wtr::List<int> source = { 1, 2, 3 };

	wtr::List<int> moved = std::move(source);
	EXPECT_EQ(moved.Size(), 3u);
	EXPECT_TRUE(source.Empty());

	wtr::List<int> assigned;
	assigned = std::move(moved);
	EXPECT_EQ(assigned.Size(), 3u);
	EXPECT_TRUE(moved.Empty());
}

// Note: List::Insert placement-constructs the Node's item directly from the forwarded
// argument (Node's variadic constructor), so PushBack(TrackedObject(id)) only constructs once -
// no default-construct-then-assign step, matching emplace-style construction.
TEST(List, ObjectLifecycleViaInsertErase)
{
	const int aliveBefore = TrackedObject::s_alive;

	{
		wtr::List<TrackedObject> list;

		list.PushBack(TrackedObject(1));

		list.PushBack(TrackedObject(2));
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 2);

		list.PopFront();
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);
		EXPECT_EQ(list.Front().m_id, 2);
	}

	EXPECT_EQ(TrackedObject::s_alive, aliveBefore);
}

TEST(StaticArray, BasicAccessAndFill)
{
	wtr::StaticArray<int, 5> arr;
	EXPECT_EQ(arr.Size(), 5u);

	arr.Fill(10);
	arr[0] = 99;
	arr.Back() = 77;

	EXPECT_EQ(arr[0], 99);
	EXPECT_EQ(arr.Front(), 99);
	EXPECT_EQ(arr.Back(), 77);
	EXPECT_EQ(arr.At(2), 10);
}

// A short initializer list pads the remainder with the last given value.
TEST(StaticArray, InitializerListAndIteration)
{
	wtr::StaticArray<std::string, 3> arr = { "Apple", "Banana" };

	const std::vector<std::string> expected = { "Apple", "Banana", "Banana" };
	EXPECT_EQ(arr.Size(), 3u);
	EXPECT_EQ(ToVector(arr), expected);
}

TEST(StaticArray, ObjectLifecycleViaAssignment)
{
	const int aliveBefore = TrackedObject::s_alive;

	{
		wtr::StaticArray<TrackedObject, 2> arr;
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 2);

		arr[0] = TrackedObject(10);
		EXPECT_EQ(arr[0].m_id, 10);
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 2);

		TrackedObject obj(20);
		arr[1] = obj;
		EXPECT_EQ(arr[1].m_id, 20);
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 3);
	}

	EXPECT_EQ(TrackedObject::s_alive, aliveBefore);
}

// StaticArray move is element-wise, not a pointer swap.
TEST(StaticArray, CopyAndMoveSemantics)
{
	wtr::StaticArray<int, 3> original = { 1, 2, 3 };

	wtr::StaticArray<int, 3> copyArr = original;
	copyArr[0] = 999;
	EXPECT_EQ(copyArr[0], 999);
	EXPECT_EQ(original[0], 1);

	wtr::StaticArray<int, 3> moveArr = std::move(original);
	EXPECT_EQ(moveArr[0], 1);
	EXPECT_EQ(original.Size(), 3u);
}

TEST(StaticArray, ConstAccess)
{
	const wtr::StaticArray<int, 3> constArr = { 100, 200, 300 };

	EXPECT_EQ(constArr.Front(), 100);
	EXPECT_EQ(constArr.Back(), 300);
	EXPECT_EQ(constArr.At(1), 200);

}

TEST(DynamicArray, BasicPushBackAndAccess)
{
	wtr::DynamicArray<int> arr;
	arr.Reserve(4);
	EXPECT_GE(arr.Capacity(), 4u);

	arr.PushBack(10);
	arr.PushBack(20);
	arr.PushBack(30);

	EXPECT_EQ(arr.Size(), 3u);
	EXPECT_EQ(arr.Front(), 10);
	EXPECT_EQ(arr.Back(), 30);
}

TEST(DynamicArray, InitializerListAndIterator)
{
	wtr::DynamicArray<std::string> arr = { "Apple", "Banana", "Cherry" };

	const std::vector<std::string> expected = { "Apple", "Banana", "Cherry" };
	EXPECT_EQ(ToVector(arr), expected);
}

// PushBack(T&&) moves via EmplaceBack(std::move(data)), matching std::vector.
// EmplaceBack still wins for a fresh object: it constructs T directly in place from the
// given args, so there's no temporary to move from at all.
TEST(DynamicArray, ObjectLifecyclePushBackVsEmplaceBack)
{
	const int aliveBefore = TrackedObject::s_alive;

	{
		wtr::DynamicArray<TrackedObject> arr;

		arr.PushBack(TrackedObject(1));
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);

		arr.EmplaceBack(2);
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 2);

		arr.PopBack();
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);
		EXPECT_EQ(arr.Back().m_id, 1);
	}

	EXPECT_EQ(TrackedObject::s_alive, aliveBefore);
}

TEST(DynamicArray, CopyAndMoveSemantics)
{
	wtr::DynamicArray<int> original = { 1, 2, 3 };

	wtr::DynamicArray<int> copyArr = original;
	EXPECT_EQ(copyArr.Size(), 3u);
	EXPECT_EQ(copyArr[0], 1);

	wtr::DynamicArray<int> assignArr;
	assignArr = original;
	EXPECT_EQ(assignArr.Size(), 3u);

	wtr::DynamicArray<int> moveArr = std::move(original);
	EXPECT_EQ(moveArr.Size(), 3u);
	EXPECT_EQ(original.Size(), 0u);
}

TEST(DynamicArray, InsertAndErase)
{
	wtr::DynamicArray<int> arr = { 10, 20, 30, 40, 50 };

	auto it = arr.begin();
	++it; ++it;

	arr.Insert(it, 99);
	const std::vector<int> afterInsert = { 10, 20, 99, 30, 40, 50 };
	EXPECT_EQ(ToVector(arr), afterInsert);

	it = arr.begin();
	++it;

	arr.Erase(it);
	const std::vector<int> afterErase = { 10, 99, 30, 40, 50 };
	EXPECT_EQ(ToVector(arr), afterErase);
}

TEST(DynamicArray, ResizeAndClear)
{
	wtr::DynamicArray<int> arr = { 1, 2, 3 };

	arr.Resize(5);
	const std::vector<int> grown = { 1, 2, 3, 0, 0 };
	EXPECT_EQ(ToVector(arr), grown);

	arr.Resize(2);
	const std::vector<int> shrunk = { 1, 2 };
	EXPECT_EQ(ToVector(arr), shrunk);

	arr.Clear();
	EXPECT_EQ(arr.Size(), 0u);
	EXPECT_TRUE(arr.Empty());
}

struct alignas(32) OverAligned
{
	float m_values[8];
};

TEST(DynamicArray, InsertRangeKeepsElements)
{
	wtr::DynamicArray<int> arr = { 1, 2, 3 };
	wtr::DynamicArray<int> range = { 10, 20 };

	arr.Insert(arr.begin(), range.begin(), range.end());
	EXPECT_EQ(ToVector(arr), (std::vector<int>{ 10, 20, 1, 2, 3 }));

	arr.Insert(arr.end(), range.begin(), range.end());
	EXPECT_EQ(ToVector(arr), (std::vector<int>{ 10, 20, 1, 2, 3, 10, 20 }));

	arr.Insert(arr.begin(), { 7, 8 });
	EXPECT_EQ(ToVector(arr), (std::vector<int>{ 7, 8, 10, 20, 1, 2, 3, 10, 20 }));

	wtr::DynamicArray<int> empty;
	empty.Insert(empty.begin(), std::initializer_list<int>{});
	EXPECT_TRUE(empty.Empty());
}

TEST(DynamicArray, InsertEmptyListKeepsElements)
{
	wtr::DynamicArray<std::string> arr = { "first", "second", "third" };

	arr.Insert(++arr.begin(), std::initializer_list<std::string>{});
	EXPECT_EQ(ToVector(arr), (std::vector<std::string>{ "first", "second", "third" }));
}

TEST(DynamicArray, OverAlignedElement)
{
	wtr::DynamicArray<OverAligned> arr;
	for (int i = 0; i < 10; ++i)
	{
		arr.PushBack(OverAligned{});
		EXPECT_EQ(reinterpret_cast<uintptr_t>(&arr[0]) % alignof(OverAligned), 0u);
	}
	EXPECT_EQ(arr.Size(), 10u);
}

TEST(HashSet, IntegerSet)
{
	wtr::HashSet<int> set{ 3, 1, 2, 3, 4, 2, 2, 4 };

	set.Insert(10);
	set.Insert(15);
	auto result = set.Insert(10);

	EXPECT_FALSE(result.second);
	EXPECT_EQ(set.Size(), 6u);
	EXPECT_TRUE(set.Contains(1));
	EXPECT_TRUE(set.Contains(2));
	EXPECT_TRUE(set.Contains(3));
	EXPECT_TRUE(set.Contains(4));
	EXPECT_TRUE(set.Contains(10));
	EXPECT_TRUE(set.Contains(15));
}

TEST(HashSet, StringSetAndErase)
{
	wtr::HashSet<std::string> set;
	set.Insert("Apple");
	set.Insert("Banana");
	set.Insert("Cherry");
	EXPECT_EQ(set.Size(), 3u);

	set.Erase("Apple");
	EXPECT_EQ(set.Size(), 2u);

	set.Erase("Ghost"); // non-existent key, must be a safe no-op
	EXPECT_EQ(set.Size(), 2u);

	auto it = set.Begin();
	while (it != set.End())
	{
		it = set.Erase(it);
	}

	EXPECT_TRUE(set.Empty());
}

TEST(HashSet, CustomStructSet)
{
	struct Vector2
	{
		int x, y;

		Vector2() = default;
		Vector2(int _x, int _y) : x(_x), y(_y) {}
		bool operator==(const Vector2& other) const { return x == other.x && y == other.y; }
	};

	struct Vector2Hasher
	{
		size_t operator()(const Vector2& v) const
		{
			return std::hash<int>()(v.x) ^ (std::hash<int>()(v.y) << 1);
		}
	};

	wtr::HashSet<Vector2, Vector2Hasher> vecSet;
	vecSet.Emplace(1, 1);
	vecSet.Emplace(2, 2);
	vecSet.Emplace(1, 1);
	vecSet.Insert({ 3, 3 });

	EXPECT_EQ(vecSet.Size(), 3u);
}

TEST(HashSet, EqualByElements)
{
	wtr::HashSet<int> cleared = { 1 };
	cleared.Clear();
	EXPECT_TRUE(cleared == wtr::HashSet<int>{});

	wtr::HashSet<int> grown;
	for (int i = 0; i < 200; ++i)
	{
		grown.Insert(i);
	}
	grown.Clear();
	grown.Insert(2);
	grown.Insert(1);

	const wtr::HashSet<int> small = { 1, 2 };
	EXPECT_TRUE(grown == small);
	EXPECT_TRUE(grown != (wtr::HashSet<int>{ 1, 3 }));
}

TEST(HashSet, RehashStressTest)
{
	wtr::HashSet<int> set;
	const int count = 200;
	for (int i = 0; i < count; ++i)
	{
		set.Insert(i);
	}

	for (int i = 0; i < count; ++i)
	{
		EXPECT_TRUE(set.Contains(i)) << "Key : " << i;
	}

	EXPECT_EQ(set.Size(), static_cast<size_t>(count));
}

TEST(HashMap, IntStringMap)
{
	wtr::HashMap<int, std::string> map;
	map[1] = "One";
	map[2] = "Two";
	map[10] = "Ten";
	map.Emplace(5, "Five");
	map[1] = "Uno";

	EXPECT_EQ(map.Size(), 4u);
	EXPECT_EQ(map[1], "Uno");
	EXPECT_EQ(map[5], "Five");
}

TEST(HashMap, ConstMapAccess)
{
	wtr::HashMap<std::string, int> map;
	map["HP"] = 100;
	map["MP"] = 50;

	const auto& constMap = map;
	EXPECT_EQ(constMap.At("HP"), 100);
	EXPECT_EQ(constMap.At("MP"), 50);
}

TEST(HashMap, TryEmplace)
{
	wtr::HashMap<int, int> map;
	map[1] = 100;

	auto first = map.TryEmplace(1, 999);
	auto second = map.TryEmplace(2, 200);

	EXPECT_FALSE(first.second);
	EXPECT_EQ(map[1], 100);
	EXPECT_TRUE(second.second);
	EXPECT_EQ(map[2], 200);
}

TEST(HashMap, CustomStructKeyValue)
{
	struct PlayerID
	{
		int uid;
		int serverId;

		PlayerID() = default;
		PlayerID(int _uid, int _serverId) : uid(_uid), serverId(_serverId) {}
		bool operator==(const PlayerID& other) const { return uid == other.uid && serverId == other.serverId; }
	};

	struct PlayerIDHasher
	{
		size_t operator()(const PlayerID& id) const
		{
			return std::hash<int>()(id.uid) ^ (std::hash<int>()(id.serverId) << 1);
		}
	};

	wtr::HashMap<PlayerID, int, PlayerIDHasher> playerMap;

	PlayerID p1 = { 1001, 1 };
	PlayerID p2 = { 1002, 1 };

	playerMap[p1] = 100;
	playerMap[p2] = 200;
	playerMap[p1] -= 10;

	EXPECT_EQ(playerMap[p1], 90);

	playerMap.Erase(p2);
	EXPECT_TRUE(playerMap.Find(p2) == playerMap.End());
	EXPECT_TRUE(playerMap.Find(p1) != playerMap.End());
}

TEST(HashMap, ReserveKeepsElements)
{
	wtr::HashMap<int, int> map;
	for (int i = 100; i < 110; ++i)
	{
		map[i] = i;
	}

	map.Reserve(977);
	EXPECT_GE(map.MaxSize(), 977u);

	map.Reserve(1);
	EXPECT_EQ(map.Size(), 10u);
	for (int i = 100; i < 110; ++i)
	{
		ASSERT_TRUE(map.Contains(i)) << "Key : " << i;
		EXPECT_EQ(map.At(i), i);
	}
}

TEST(HashMap, EqualByKeyAndValue)
{
	wtr::HashMap<int, int> lhs;
	lhs[1] = 10;

	wtr::HashMap<int, int> rhs;
	rhs[1] = 10;
	EXPECT_TRUE(lhs == rhs);

	rhs[1] = 20;
	EXPECT_TRUE(lhs != rhs);
}

TEST(HashMap, RehashStressTest)
{
	wtr::HashMap<int, int> map;
	const int count = 200;
	for (int i = 0; i < count; ++i)
	{
		map[i] = i * 10;
	}

	for (int i = 0; i < count; ++i)
	{
		ASSERT_TRUE(map.Find(i) != map.End()) << "Key : " << i;
		EXPECT_EQ(map[i], i * 10);
	}

	EXPECT_EQ(map.Size(), static_cast<size_t>(count));
}

TEST(HashMap, ReserveHoldsTheElementsWithoutRehash)
{
	wtr::HashMap<int, int> map;
	map.Reserve(1000);

	const size_t slotCount = map.MaxSize();
	for (int i = 0; i < 1000; ++i)
	{
		map[i] = i;
	}

	EXPECT_EQ(map.MaxSize(), slotCount);
	EXPECT_EQ(map.Size(), 1000u);
}

TEST(HashMap, RehashToSmallerKeepsElements)
{
	wtr::HashMap<int, int> map;
	for (int i = 0; i < 100; ++i)
	{
		map[i] = i;
	}

	map.Rehash(1);
	EXPECT_EQ(map.Size(), 100u);
	for (int i = 0; i < 100; ++i)
	{
		EXPECT_TRUE(map.Contains(i)) << "Key : " << i;
	}
}

TEST(HashMap, TryEmplaceKeepsTheArgumentsOfTheExistingKey)
{
	wtr::HashMap<int, std::string> map;
	map[1] = "first";

	std::string text = "The text longer than the small string buffer";
	EXPECT_FALSE(map.TryEmplace(1, std::move(text)).second);
	EXPECT_EQ(text, "The text longer than the small string buffer");
}

TEST(HashMap, InsertUsesTheComparer)
{
	struct LastDigitHasher
	{
		size_t operator()(const int key) const
		{
			return static_cast<size_t>(key % 10);
		}
	};

	struct LastDigitComparer
	{
		bool operator()(const int lhs, const int rhs) const
		{
			return lhs % 10 == rhs % 10;
		}
	};

	wtr::HashMap<int, int, LastDigitHasher, LastDigitComparer> map;
	EXPECT_TRUE(map.Emplace(3, 1).second);
	EXPECT_FALSE(map.Emplace(13, 2).second);
	EXPECT_EQ(map.Size(), 1u);
	EXPECT_EQ(map.At(23), 1);
}

TEST(HashMap, EraseReturnsTheNextElement)
{
	wtr::HashMap<int, int> map;
	EXPECT_TRUE(map.Erase(1) == map.End());
	EXPECT_TRUE(map.Erase(map.End()) == map.End());

	map[1] = 1;
	EXPECT_TRUE(map.Erase(1) == map.End());

	for (int i = 0; i < 100; ++i)
	{
		map[i] = i;
	}

	size_t evenCount = 0;
	for (auto itr = map.Begin(); itr != map.End();)
	{
		if (itr->first % 2 == 0)
		{
			itr = map.Erase(itr);
		}
		else
		{
			++itr;
		}
	}

	for (const auto& [key, value] : map)
	{
		evenCount += (key % 2 == 0) ? 1 : 0;
	}

	EXPECT_EQ(evenCount, 0u);
	EXPECT_EQ(map.Size(), 50u);

	// The key is erased even if the returned iterator is not used, and the iterator can be erased again
	map.Clear();
	map[1] = 1;
	map[2] = 2;
	map[3] = 3;
	map.Erase(map.Erase(map.Begin()));
	EXPECT_EQ(map.Size(), 1u);
	EXPECT_TRUE(++map.Begin() == map.End());
}

TEST(HashMap, SameAsTheStandardMap)
{
	// The elements start at the last slots, so the probes and the shifts go over the end of the list
	struct NarrowHasher
	{
		size_t operator()(const int key) const
		{
			return SIZE_MAX - static_cast<size_t>(key % 7);
		}
	};

	wtr::HashMap<int, std::string, NarrowHasher> map;
	std::unordered_map<int, std::string> expected;
	std::mt19937 generator(1);

	for (int step = 0; step < 20000; ++step)
	{
		const int key = static_cast<int>(generator() % 200);
		const unsigned int action = generator() % 5;
		if (action < 2)
		{
			map[key] = std::to_string(step);
			expected[key] = std::to_string(step);
		}
		else if (action == 2)
		{
			EXPECT_EQ(map.Insert({ key, "inserted" }).second, expected.insert({ key, "inserted" }).second);
		}
		else
		{
			const auto next = map.Erase(key);
			expected.erase(key);
			ASSERT_TRUE(next == map.End() || expected.count(next->first) == 1);
		}

		ASSERT_EQ(map.Size(), expected.size());
	}

	size_t count = 0;
	for (const auto& [key, value] : map)
	{
		ASSERT_EQ(expected.at(key), value);
		count++;
	}

	EXPECT_EQ(count, expected.size());
}

struct CountedValue
{
	inline static int s_aliveCount = 0;

	int value;

	// No default constructor, the empty slots must not create the value
	explicit CountedValue(const int value) : value(value) { s_aliveCount++; }
	CountedValue(const CountedValue& other) : value(other.value) { s_aliveCount++; }
	CountedValue(CountedValue&& other) noexcept : value(other.value) { s_aliveCount++; }
	~CountedValue() { s_aliveCount--; }

	CountedValue& operator=(const CountedValue& other) = default;
};

TEST(HashMap, OnlyTheElementsAreAlive)
{
	CountedValue::s_aliveCount = 0;
	{
		wtr::HashMap<std::string, CountedValue> map;
		map.Reserve(100);
		EXPECT_EQ(CountedValue::s_aliveCount, 0);

		for (int i = 0; i < 200; ++i)
		{
			map.Emplace(std::to_string(i), CountedValue(i));
		}
		EXPECT_EQ(CountedValue::s_aliveCount, 200);

		EXPECT_FALSE(map.Emplace("7", CountedValue(0)).second);
		EXPECT_EQ(CountedValue::s_aliveCount, 200);

		for (int i = 0; i < 50; ++i)
		{
			map.Erase(std::to_string(i));
		}
		EXPECT_EQ(CountedValue::s_aliveCount, 150);

		wtr::HashMap<std::string, CountedValue> copied = map;
		EXPECT_EQ(CountedValue::s_aliveCount, 300);

		wtr::HashMap<std::string, CountedValue> moved = std::move(copied);
		EXPECT_EQ(CountedValue::s_aliveCount, 300);
		EXPECT_EQ(moved.At("199").value, 199);

		moved = map;
		EXPECT_EQ(CountedValue::s_aliveCount, 300);

		moved.Erase(moved.Begin(), moved.End());
		EXPECT_EQ(CountedValue::s_aliveCount, 150);

		map.Clear();
		EXPECT_EQ(CountedValue::s_aliveCount, 0);

		map.Emplace("again", CountedValue(1));
		EXPECT_EQ(CountedValue::s_aliveCount, 1);
	}
	EXPECT_EQ(CountedValue::s_aliveCount, 0);
}

TEST(HashMap, RehashUsesTheStoredHash)
{
	static int s_hashCount = 0;
	s_hashCount = 0;

	struct CountedHasher
	{
		size_t operator()(const std::string& key) const
		{
			s_hashCount++;
			return std::hash<std::string>()(key);
		}
	};

	wtr::HashMap<std::string, size_t, CountedHasher> map;
	for (int i = 0; i < 1000; ++i)
	{
		map.Emplace(std::to_string(i), static_cast<size_t>(i));
	}

	EXPECT_EQ(s_hashCount, 1000);
	for (int i = 0; i < 1000; ++i)
	{
		ASSERT_TRUE(map.Contains(std::to_string(i))) << "Key : " << i;
	}

	// The slot of the small key does not grow
	EXPECT_EQ(sizeof(wtr::HashMap<int, int>::Slot), 12u);
	EXPECT_EQ(sizeof(wtr::HashMap<uint64_t, uint64_t>::Slot), 24u);
}

struct TreeNode
{
	int value = 0;
	wtr::HashMap<std::string, TreeNode> children;
};

TEST(HashMap, ValueOfTheIncompleteType)
{
	TreeNode root;
	root.children["a"].children["b"].value = 3;

	const TreeNode copied = root;
	EXPECT_EQ(copied.children.At("a").children.At("b").value, 3);
}

TEST(HashSet, ElementWithItsOwnOperatorNew)
{
	struct Element
	{
		int value;

		static void* operator new(const size_t size) { return ::operator new(size); }
		static void operator delete(void* pointer) { ::operator delete(pointer); }

		bool operator==(const Element& other) const { return value == other.value; }
	};

	struct ElementHasher
	{
		size_t operator()(const Element& element) const { return std::hash<int>()(element.value); }
	};

	wtr::HashSet<Element, ElementHasher> set;
	for (int i = 0; i < 100; ++i)
	{
		set.Insert(Element{ i });
	}

	EXPECT_EQ(set.Size(), 100u);
	EXPECT_TRUE(set.Contains(Element{ 99 }));

	// The hash does not fit in the padding, so the slot does not grow
	EXPECT_EQ(sizeof(wtr::HashSet<Element, ElementHasher>::Slot), 8u);
}

TEST(HashMap, ReverseIterator)
{
	wtr::HashMap<int, int> map;
	EXPECT_TRUE(map.rBegin() == map.rEnd());

	map[1] = 10;
	EXPECT_EQ(map.rBegin()->first, 1);
	EXPECT_TRUE(++map.rBegin() == map.rEnd());

	for (int i = 0; i < 100; i += 3)
	{
		map[i] = i;
	}

	std::vector<int> forward;
	for (const auto& [key, value] : map)
	{
		forward.push_back(key);
	}

	const auto& constMap = map;
	std::vector<int> reverse;
	for (auto itr = constMap.rBegin(); itr != constMap.rEnd(); ++itr)
	{
		reverse.push_back(itr->first);
	}
	EXPECT_EQ(reverse, std::vector<int>(forward.rbegin(), forward.rend()));

	std::vector<int> forwardByReverse;
	for (auto itr = map.rEnd(); itr != map.rBegin();)
	{
		--itr;
		forwardByReverse.push_back(itr->first);
	}
	EXPECT_EQ(forwardByReverse, forward);

	std::vector<int> reverseByForward;
	for (auto itr = map.End(); itr != map.Begin();)
	{
		--itr;
		reverseByForward.push_back(itr->first);
	}
	EXPECT_EQ(reverseByForward, reverse);
}

TEST(Arena, BasicAllocateAndDeallocate)
{
	wtr::Arena arena;

	void* memory = arena.Allocate(sizeof(int));
	ASSERT_NE(memory, nullptr);

	int* value = new (memory) int(42);
	EXPECT_EQ(*value, 42);

	arena.Deallocate(memory);
}

// Arena has no shared buffer, so writing through one block must never disturb another,
// and freeing out of order (b, then a, then c) must not corrupt the page list.
TEST(Arena, MultipleIndependentAllocations)
{
	wtr::Arena arena;

	void* a = arena.Allocate(64);
	void* b = arena.Allocate(128);
	void* c = arena.Allocate(256);

	EXPECT_NE(a, b);
	EXPECT_NE(b, c);
	EXPECT_NE(a, c);

	std::memset(a, 0xAA, 64);
	std::memset(c, 0xCC, 256);

	EXPECT_EQ(static_cast<unsigned char*>(a)[63], 0xAA);
	EXPECT_EQ(static_cast<unsigned char*>(c)[255], 0xCC);

	arena.Deallocate(b);
	arena.Deallocate(a);
	arena.Deallocate(c);
}

TEST(Arena, DefaultOperatorNewAlignment)
{
	wtr::Arena arena;

	void* memory = arena.Allocate(sizeof(double), alignof(double));
	EXPECT_EQ(reinterpret_cast<uintptr_t>(memory) % alignof(double), 0u);

	arena.Deallocate(memory);
}

TEST(Arena, MoveConstructorTransfersOwnership)
{
	wtr::Arena source;
	void* memory = source.Allocate(32);
	EXPECT_NE(memory, nullptr);

	wtr::Arena moved = std::move(source);

	// The moved-from arena no longer owns any page, so only 'moved' may deallocate it safely.
	moved.Deallocate(memory);
	SUCCEED();
}

TEST(Arena, OverAlignment)
{
	wtr::Arena arena;

	for (const size_t alignSize : { 32, 64, 4096 })
	{
		for (const size_t size : { 1, 100, 70000 })
		{
			void* memory = arena.Allocate(size, alignSize);
			ASSERT_NE(memory, nullptr);
			EXPECT_EQ(reinterpret_cast<uintptr_t>(memory) % alignSize, 0u);
			std::memset(memory, 0xAB, size);
		}
	}
}

TEST(Arena, UnsupportedAlignment)
{
	wtr::Arena arena;

	EXPECT_EQ(arena.Allocate(64, 0), nullptr);
	EXPECT_EQ(arena.Allocate(64, 24), nullptr);
}

TEST(Arena, Alignment16)
{
	wtr::Arena arena;

	for (const size_t size : { 1, 24, 100 })
	{
		void* memory = arena.Allocate(size, 16);

		ASSERT_NE(memory, nullptr) << "Size : " << size;
		EXPECT_EQ(reinterpret_cast<uintptr_t>(memory) % 16, 0u) << "Size : " << size;
	}
}

TEST(Arena, HugeRequestFails)
{
	wtr::Arena arena;
	EXPECT_EQ(arena.Allocate(SIZE_MAX), nullptr);
	EXPECT_EQ(arena.Allocate(SIZE_MAX - 3, 8), nullptr);
	EXPECT_EQ(arena.Allocate(SIZE_MAX - 3, 64), nullptr);
}

TEST(LinearArena, HugeRequestFails)
{
	wtr::LinearArena arena;
	EXPECT_NE(arena.Allocate(64), nullptr);
	EXPECT_EQ(arena.Allocate(SIZE_MAX), nullptr);
	EXPECT_EQ(arena.Allocate(SIZE_MAX - 63, 8), nullptr);
	EXPECT_EQ(arena.Allocate(SIZE_MAX - 3, 64), nullptr);
}

// Consecutive Allocate<T>() calls land in the same page at increasing addresses,
// since this is a pure bump pointer, not a free-list allocator.
TEST(LinearArena, BasicBumpAllocation)
{
	wtr::LinearArena arena;

	int* a = new (arena.Allocate<int>()) int(1);
	int* b = new (arena.Allocate<int>()) int(2);
	int* c = new (arena.Allocate<int>()) int(3);

	EXPECT_EQ(*a, 1);
	EXPECT_EQ(*b, 2);
	EXPECT_EQ(*c, 3);
	EXPECT_LT(a, b);
	EXPECT_LT(b, c);
}

// Mixed-size allocations must still land on aligned addresses.
TEST(LinearArena, AlignmentWithinAPage)
{
	wtr::LinearArena arena;

	arena.Allocate(1, alignof(char)); // misalign the bump offset first
	double* aligned = static_cast<double*>(arena.Allocate(sizeof(double), alignof(double)));

	EXPECT_EQ(reinterpret_cast<uintptr_t>(aligned) % alignof(double), 0u);
}

TEST(LinearArena, OversizedAllocationForcesANewPage)
{
	wtr::LinearArena arena;

	const size_t bigSize = 128 * 1024; // bigger than Page::MIN_SIZE
	void* big = arena.Allocate(bigSize, alignof(std::max_align_t));

	ASSERT_NE(big, nullptr);

	std::memset(big, 0xEE, bigSize);
	EXPECT_EQ(static_cast<unsigned char*>(big)[bigSize - 1], 0xEE);
}

// Once one page can no longer fit the next request, GetPage() falls through and a second
// page is created automatically.
TEST(LinearArena, MultiplePagesChainTogether)
{
	wtr::LinearArena arena;

	const size_t blockSize = 20 * 1024; // 4 of these exceed one 64KB page
	void* first = arena.Allocate(blockSize, alignof(std::max_align_t));
	void* second = arena.Allocate(blockSize, alignof(std::max_align_t));
	void* third = arena.Allocate(blockSize, alignof(std::max_align_t));
	void* fourth = arena.Allocate(blockSize, alignof(std::max_align_t)); // spills into a new page

	EXPECT_NE(first, nullptr);
	EXPECT_NE(second, nullptr);
	EXPECT_NE(third, nullptr);
	EXPECT_NE(fourth, nullptr);
}

// Reset() rewinds every page's bump offset back to 0 without releasing the underlying
// memory, so the next Allocate() reuses the same address as before. There is no per-object
// Deallocate() here - LinearArena only supports resetting the whole arena at once.
TEST(LinearArena, ResetReusesPageMemory)
{
	wtr::LinearArena arena;

	int* before = new (arena.Allocate<int>()) int(10);
	void* beforeAddr = before;

	arena.Reset();

	int* after = new (arena.Allocate<int>()) int(20);
	void* afterAddr = after;

	EXPECT_EQ(beforeAddr, afterAddr);
}

TEST(LinearArena, ResetReusesLargePage)
{
	wtr::LinearArena arena;

	void* before = arena.Allocate(128 * 1024);
	arena.Reset();
	EXPECT_EQ(arena.Allocate(128 * 1024), before);
}

TEST(LinearArena, OverAlignment)
{
	wtr::LinearArena arena;

	for (const size_t alignSize : { 32, 64, 4096 })
	{
		for (const size_t size : { 1, 100, 70000 })
		{
			void* memory = arena.Allocate(size, alignSize);
			ASSERT_NE(memory, nullptr);
			EXPECT_EQ(reinterpret_cast<uintptr_t>(memory) % alignSize, 0u);
			std::memset(memory, 0xAB, size);
		}
	}
}

TEST(LinearArena, UnsupportedAlignment)
{
	wtr::LinearArena arena;

	EXPECT_EQ(arena.Allocate(64, 0), nullptr);
	EXPECT_EQ(arena.Allocate(64, 24), nullptr);
}

TEST(LinearArena, Alignment16)
{
	wtr::LinearArena arena;

	for (const size_t size : { 1, 24, 100 })
	{
		arena.Allocate(1, alignof(char)); // misalign the bump offset first
		void* memory = arena.Allocate(size, 16);

		ASSERT_NE(memory, nullptr) << "Size : " << size;
		EXPECT_EQ(reinterpret_cast<uintptr_t>(memory) % 16, 0u) << "Size : " << size;
	}
}

TEST(TLSFArena, EmptyArenaAndOversizedRequest)
{
	wtr::TLSFArena arena;
	EXPECT_EQ(arena.Allocate(16).index, wtr::TLSFArena::NULL_INDEX);

	arena.Init(0);
	EXPECT_EQ(arena.Allocate(16).index, wtr::TLSFArena::NULL_INDEX);

	arena.Init(1024);
	EXPECT_EQ(arena.Allocate(SIZE_MAX, 256).index, wtr::TLSFArena::NULL_INDEX);
	EXPECT_EQ(arena.Allocate(16, SIZE_MAX).index, wtr::TLSFArena::NULL_INDEX);
	EXPECT_NE(arena.Allocate(1024).index, wtr::TLSFArena::NULL_INDEX);
}

TEST(TLSFArena, InitAgainDropsOldBlocks)
{
	wtr::TLSFArena arena;
	arena.Init(1024);
	arena.Allocate(512);

	arena.Init(2048);
	const wtr::TLSFArena::Allocation whole = arena.Allocate(2048);
	ASSERT_NE(whole.index, wtr::TLSFArena::NULL_INDEX);
	EXPECT_EQ(whole.offset, 0u);
	EXPECT_EQ(whole.size, 2048u);
}

TEST(TLSFArena, DoubleDeallocateIsIgnored)
{
	wtr::TLSFArena arena;
	arena.Init(1024);

	const wtr::TLSFArena::Allocation a = arena.Allocate(256);
	const wtr::TLSFArena::Allocation b = arena.Allocate(256);
	const wtr::TLSFArena::Allocation c = arena.Allocate(256);

	arena.Deallocate(a);
	arena.Deallocate(a);
	arena.Deallocate(b);
	arena.Deallocate(b);
	arena.Deallocate(a);

	const wtr::TLSFArena::Allocation x = arena.Allocate(256);
	const wtr::TLSFArena::Allocation y = arena.Allocate(256);
	EXPECT_NE(x.offset, y.offset);
	EXPECT_NE(x.offset, c.offset);
	EXPECT_NE(y.offset, c.offset);

	arena.Deallocate(x);
	arena.Deallocate(y);
	arena.Deallocate(c);
	EXPECT_TRUE(arena.IsEmpty());
	EXPECT_NE(arena.Allocate(1024).index, wtr::TLSFArena::NULL_INDEX);
}

TEST(TLSFArena, HugeArenaDoesNotOverflow)
{
	wtr::TLSFArena arena;
	arena.Init(SIZE_MAX);
	EXPECT_EQ(arena.Allocate(SIZE_MAX - 3, 8).index, wtr::TLSFArena::NULL_INDEX);

	const size_t size = wtr::TLSFArena::MAX_SIZE;
	arena.Init(size);
	EXPECT_EQ(arena.Allocate(size - 3, size).size, size);
}

TEST(TLSFArena, InitAndSingleAllocate)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	auto alloc = arena.Allocate(1000);

	EXPECT_EQ(alloc.offset, 0u);
	EXPECT_GE(alloc.size, 1000u);
}

TEST(TLSFArena, SequentialAllocate)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	auto a = arena.Allocate(1024);
	auto b = arena.Allocate(2048);
	auto c = arena.Allocate(512);

	EXPECT_EQ(b.offset, a.offset + a.size);
	EXPECT_EQ(c.offset, b.offset + b.size);
}

TEST(TLSFArena, FreeAndReallocate)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	auto a = arena.Allocate(1024);
	arena.Deallocate(a);

	auto b = arena.Allocate(1024);

	EXPECT_EQ(b.offset, a.offset);
}

TEST(TLSFArena, MergeOnFree)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	auto a = arena.Allocate(1024);
	auto b = arena.Allocate(1024);
	auto c = arena.Allocate(1024);

	// Free B first : both neighbors still allocated -> no merge
	arena.Deallocate(b);

	// Free A : right neighbor(B) is free -> merges into A
	arena.Deallocate(a);

	// Free C : left neighbor(A+B merged) is free -> merges into one block
	arena.Deallocate(c);

	const size_t mergedTarget = a.size + b.size + c.size;
	auto merged = arena.Allocate(mergedTarget);

	EXPECT_EQ(merged.offset, a.offset);
	EXPECT_GE(merged.size, mergedTarget);
}

TEST(TLSFArena, FullCycle)
{
	const size_t totalSize = 1024 * 1024;
	wtr::TLSFArena arena;
	arena.Init(totalSize);

	auto x = arena.Allocate(10000);
	auto y = arena.Allocate(20000);
	auto z = arena.Allocate(5000);

	// Free in a mixed order (not purely sequential) to exercise all merge directions
	arena.Deallocate(y);
	arena.Deallocate(x);
	arena.Deallocate(z);

	auto full = arena.Allocate(totalSize);

	EXPECT_EQ(full.offset, 0u);
	EXPECT_EQ(full.size, totalSize);
}

TEST(TLSFArena, ExactSizeMatchAndDoubleAllocationGuard)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	auto a = arena.Allocate(2048);
	auto b = arena.Allocate(2048);
	auto c = arena.Allocate(2048);

	// B is sandwiched between two still-allocated blocks, so freeing it
	// cannot merge with either neighbor - it stays an isolated, exact-size free block.
	arena.Deallocate(b);

	auto d = arena.Allocate(2048);

	EXPECT_EQ(d.offset, b.offset);
	EXPECT_EQ(d.size, b.size);

	// D is now allocated again (not free). Requesting the same size again must NOT
	// hand back the same block - this guards against the exact-match double-allocation bug.
	auto e = arena.Allocate(2048);

	EXPECT_NE(e.offset, d.offset);
}

TEST(TLSFArena, MultipleFreeBlocksSharingOneSizeBucket)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	// Wall off each candidate with an allocated neighbor so freeing it
	// can never merge away - forces a,b,c to stay free at the exact same time.
	auto a = arena.Allocate(1024);
	auto wall1 = arena.Allocate(1024);
	auto b = arena.Allocate(1024);
	auto wall2 = arena.Allocate(1024);
	auto c = arena.Allocate(1024);
	auto wall3 = arena.Allocate(1024);

	arena.Deallocate(a);
	arena.Deallocate(b);
	arena.Deallocate(c);

	auto d = arena.Allocate(1024);
	auto e = arena.Allocate(1024);
	auto f = arena.Allocate(1024);

	std::vector<size_t> expected = { a.offset, b.offset, c.offset };
	std::vector<size_t> actual = { d.offset, e.offset, f.offset };

	std::sort(expected.begin(), expected.end());
	std::sort(actual.begin(), actual.end());

	EXPECT_EQ(expected, actual);
}

// The block of the size class can be smaller than the request, it is never returned.
TEST(TLSFArena, NeverSmallerThanTheRequest)
{
	wtr::TLSFArena arena;
	arena.Init(4 * 1024 * 1024);

	auto a = arena.Allocate(4096);
	auto wall = arena.Allocate(100);

	arena.Deallocate(a);

	auto b = arena.Allocate(4097);

	EXPECT_NE(b.index, wtr::TLSFArena::NULL_INDEX);
	EXPECT_GE(b.size, 4097u);
	EXPECT_NE(b.offset, a.offset);

	arena.Deallocate(wall);
	arena.Deallocate(b);
	EXPECT_TRUE(arena.IsEmpty());
}

TEST(TLSFArena, AlignedOffset)
{
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);

	const size_t aligns[] = { 4, 16, 256, 4096, 65536 };

	std::vector<wtr::TLSFArena::Allocation> allocations;
	for (const size_t align : aligns)
	{
		// An odd sized block in front shifts the offset, so each alignment needs a gap
		allocations.push_back(arena.Allocate(1));
		auto a = arena.Allocate(100, align);

		EXPECT_NE(a.index, wtr::TLSFArena::NULL_INDEX) << "Align : " << align;
		EXPECT_EQ(a.offset % align, 0u) << "Align : " << align;
		EXPECT_GE(a.size, 100u) << "Align : " << align;

		allocations.push_back(a);
	}

	for (const auto& allocation : allocations)
	{
		arena.Deallocate(allocation);
	}

	// All the gaps are returned and merged, the whole arena is reclaimable
	EXPECT_TRUE(arena.IsEmpty());

	auto full = arena.Allocate(1024 * 1024);
	EXPECT_EQ(full.offset, 0u);
	EXPECT_EQ(full.size, 1024u * 1024u);
}

// The arena of the single block (the dedicated arena) must serve the whole size, even if the size is not on the class boundary.
TEST(TLSFArena, WholeSizeRequest)
{
	const size_t sizes[] = { 8294400, 7372800, 5000000, 6 * 1024 * 1024 + 1, 22369792 };
	const size_t aligns[] = { 0, 256 };

	for (const size_t size : sizes)
	{
		for (const size_t align : aligns)
		{
			// The size of the aligned allocation is the multiple of the alignment, so the arena has the aligned size
			const size_t total = (align == 0) ? size : (((size + align - 1) / align) * align);

			wtr::TLSFArena arena;
			arena.Init(total);

			auto whole = arena.Allocate(size, align);

			EXPECT_NE(whole.index, wtr::TLSFArena::NULL_INDEX) << "Size : " << size << ", Align : " << align;
			EXPECT_EQ(whole.offset, 0u) << "Size : " << size << ", Align : " << align;
			EXPECT_EQ(whole.size, total) << "Size : " << size << ", Align : " << align;
		}
	}
}

TEST(TLSFArena, FreeAllAndWholeSizeAgain)
{
	const size_t sizes[] = { 8294400, 5000000, 22369792 };

	for (const size_t size : sizes)
	{
		wtr::TLSFArena arena;
		arena.Init(size);

		auto a = arena.Allocate(1000);
		auto b = arena.Allocate(3000, 256);
		auto c = arena.Allocate(70000, 4096);

		arena.Deallocate(b);
		arena.Deallocate(a);
		arena.Deallocate(c);

		auto whole = arena.Allocate(size);

		EXPECT_NE(whole.index, wtr::TLSFArena::NULL_INDEX) << "Size : " << size;
		EXPECT_EQ(whole.offset, 0u) << "Size : " << size;
		EXPECT_EQ(whole.size, size);

		arena.Deallocate(whole);
		EXPECT_TRUE(arena.IsEmpty()) << "Size : " << size;
	}
}

TEST(Variant, LvalueIsCopied)
{
	std::string text = "a text longer than the small string buffer";
	const std::string expected = text;

	wtr::Variant<int, std::string> constructed(text);
	EXPECT_EQ(text, expected);

	wtr::Variant<int, std::string> assigned;
	assigned = text;
	EXPECT_EQ(text, expected);
	EXPECT_EQ(assigned.Get<std::string>(), expected);
}

TEST(Variant, ConstRvalueIsCopied)
{
	const std::string text = "text";
	const wtr::Variant<int, std::string> source(text);

	wtr::Variant<int, std::string> fromVariant(std::move(source));
	EXPECT_TRUE(fromVariant.Is<std::string>());

	wtr::Variant<int, std::string> fromValue(std::move(text));
	EXPECT_TRUE(fromValue.Is<std::string>());
}

TEST(Variant, SetLvalue)
{
	std::string text = "text";

	wtr::Variant<int, std::string> var;
	var.Set(text);
	EXPECT_EQ(var.Get<std::string>(), "text");
	EXPECT_EQ(text, "text");
}

TEST(Variant, BaseType)
{
	wtr::Variant<int, float, double> var;

	var.Set(1.0f);

	EXPECT_TRUE(var.Is<float>());
	EXPECT_EQ(var.Get<float>(), 1.0f);
	EXPECT_EQ(var.GetIndex(), 1u);

	var.Set(2.0);

	EXPECT_TRUE(var.Is<double>());
	EXPECT_FALSE(var.Is<float>());
	EXPECT_EQ(var.Get<double>(), 2.0);
	EXPECT_EQ(var.GetIndex(), 2u);
}

TEST(Variant, Copy)
{
	wtr::Variant<int, float, double> var;

	var.Set(100);

	wtr::Variant<int, float, double> var1 = var;

	EXPECT_TRUE(var1.Is<int>());
	EXPECT_EQ(var1.Get<int>(), 100);
}

TEST(Variant, ObjectDestruct)
{
	const int aliveBefore = TrackedObject::s_alive;

	wtr::Variant<int, TrackedObject> var2;

	var2.Set(TrackedObject(1));
	EXPECT_TRUE(var2.Is<TrackedObject>());
	EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);

	// Set(1) must destroy the held Object
	var2.Set(1);
	EXPECT_TRUE(var2.Is<int>());
	EXPECT_FALSE(var2.Is<TrackedObject>());
	EXPECT_EQ(TrackedObject::s_alive, aliveBefore);
}

TEST(Variant, STLContainer)
{
	wtr::Variant<std::vector<int>, std::vector<float>, std::vector<double>> var3;
	var3.Set(std::vector<int>{ 1, 2, 3, 4, 5 });

	EXPECT_TRUE(var3.Is<std::vector<int>>());
	EXPECT_EQ(var3.Get<std::vector<int>>()[0], 1);
	EXPECT_EQ(var3.Get<std::vector<int>>().size(), 5u);
}

TEST(Variant, DeepCopy)
{
	struct Object
	{
		std::shared_ptr<Object> spChild;
		int Value;

		Object()
			: spChild(nullptr)
			, Value(0)
		{
		}

		Object(const Object& _other)
			: spChild(_other.spChild)
			, Value(_other.Value)
		{
		}
	};

	wtr::Variant<int, std::string, Object> var1;
	wtr::Variant<int, std::string, Object> var2;
	wtr::Variant<int, std::string, Object> var3;

	var1.Set<std::string>("Hello World!");

	var2 = var1;

	EXPECT_EQ(var2.Get<std::string>(), "Hello World!");
	EXPECT_EQ(var1.Get<std::string>(), "Hello World!");

	var3 = std::move(var1);

	EXPECT_EQ(var3.Get<std::string>(), "Hello World!");
}

TEST(Variant, HashValue)
{
	wtr::Variant<int, float, double> var4, var5, var6, var7;
	var4.Set(1.0f);
	var5.Set(1.2f);
	var6.Set(0.0f);
	var7.Set(2.0f);

	wtr::Variant<int, float, double> sameAsVar4 = var4;
	EXPECT_EQ(sameAsVar4.GetHash(), var4.GetHash());

	wtr::HashSet<wtr::Variant<int, float, double>> set;

	set.Insert(var4);
	set.Insert(var5);
	set.Insert(var6);
	set.Insert(var7);
	set.Insert(sameAsVar4);

	EXPECT_EQ(set.Size(), 4u);

	struct Object
	{
		using ObjectList = std::vector<std::shared_ptr<Object>>;
		using Value = wtr::Variant<bool, int, float, double, std::string, ObjectList>;

		Object() {};

		Value m_Value;
	};

	wtr::Variant<std::string, int, Object, std::vector<float>> var8, var9;
	var8.Set(std::string("Hello World!"));
	var9.Set(Object());

	EXPECT_EQ(var9.GetHash(), 0u); // the Object has no std::hash

	wtr::Variant<std::string, int, Object, std::vector<float>> sameAsVar8 = var8;
	EXPECT_EQ(sameAsVar8.GetHash(), var8.GetHash());
}

enum eBit : uint8_t
{
	eBit_0 = 1 << 0,
	eBit_1 = 1 << 1,
	eBit_2 = 1 << 2,
	eBit_3 = 1 << 3,
	eBit_4 = 1 << 4,
	eBit_5 = 1 << 5,
	eBit_6 = 1 << 6,
	eBit_7 = 1 << 7
};

// "00001001 (eBit_0 | eBit_3)" - raw 8 bits (MSB first) plus the names of the set flags.
// Any value outside the eBit_0..eBit_7 flags still shows up in the raw bits, so garbage is easy to spot.
static std::string BitToString(uint8_t bits)
{
	std::string result;
	for (int i = 7; i >= 0; --i)
	{
		result += (bits & (1 << i)) ? '1' : '0';
	}

	result += " (";
	bool first = true;
	for (int i = 0; i < 8; ++i)
	{
		if (bits & (1 << i))
		{
			if (!first) { result += " | "; }
			result += "eBit_" + std::to_string(i);
			first = false;
		}
	}
	result += first ? "none)" : ")";

	return result;
}

using RangeList = wtr::BitRange<eBit>;
using Range = wtr::BitRange<eBit>::Range;

static Range MakeRange(size_t start, size_t end, eBit bit)
{
	Range range;
	range.start = start;
	range.end = end;
	range.bit = bit;
	return range;
}

static eBit Or(eBit a, eBit b)
{
	return static_cast<eBit>(a | b);
}

static void Add(RangeList& list, size_t start, size_t end, eBit bit)
{
	list.AddRange(MakeRange(start, end, bit));
}

static void Remove(RangeList& list, size_t start, size_t end, eBit bit)
{
	list.RemoveRange(MakeRange(start, end, bit));
}

// "[10, 20) 00000001 (eBit_0) -> [20, 30) 00000010 (eBit_1)", or "(empty)".
static std::string RangesToString(const std::vector<Range>& ranges)
{
	if (ranges.empty())
	{
		return "(empty)";
	}

	std::string text;
	for (size_t i = 0; i < ranges.size(); ++i)
	{
		if (i > 0)
		{
			text += " -> ";
		}

		text += "[" + std::to_string(ranges[i].start) + ", " + std::to_string(ranges[i].end) + ") " + BitToString(ranges[i].bit);
	}

	return text;
}

// Compares as text, the failure message shows both lists.
static void ExpectRanges(RangeList& list, const std::vector<Range>& expected)
{
	EXPECT_EQ(RangesToString(ToVector(list.GetRanges())), RangesToString(expected));
}

// Ranges are half-open [start, end). Overlapping bits are OR-ed together; touching ranges with
// identical bits are merged; RemoveRange clears bits and drops ranges left with none.
TEST(RangeList, AddToEmptyList)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, NonOverlappingOutOfOrderInsert)
{
	RangeList list;
	Add(list, 30, 40, eBit_0);
	Add(list, 10, 20, eBit_1); // before the first
	Add(list, 50, 60, eBit_2); // after the last
	Add(list, 22, 28, eBit_3); // in between

	ExpectRanges(list, { MakeRange(10, 20, eBit_1), MakeRange(22, 28, eBit_3), MakeRange(30, 40, eBit_0), MakeRange(50, 60, eBit_2) });
}

TEST(RangeList, EmptyRangeIsIgnored)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 15, 15, eBit_1); // start == end

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, AdjacentRanges)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 20, 30, eBit_1);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, eBit_1) });
}

TEST(RangeList, OverlapLeft)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Add(list, 0, 20, eBit_1); // overlap = [10, 20)

	ExpectRanges(list, { MakeRange(0, 10, eBit_1), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 30, eBit_0) });
}

TEST(RangeList, OverlapRight)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Add(list, 20, 40, eBit_1); // overlap = [20, 30)

	ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, Or(eBit_0, eBit_1)), MakeRange(30, 40, eBit_1) });
}

TEST(RangeList, OverlapMiddle)
{
	RangeList list;
	Add(list, 0, 40, eBit_0);
	Add(list, 10, 20, eBit_1); // overlap = [10, 20)

	ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 40, eBit_0) });
}

TEST(RangeList, OverlapCoversExisting)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 0, 40, eBit_1); // overlap = [10, 20)

	ExpectRanges(list, { MakeRange(0, 10, eBit_1), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 40, eBit_1) });
}

TEST(RangeList, OverlapWithSameBit)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Add(list, 20, 40, eBit_0); // overlap = [20, 30)

	ExpectRanges(list, { MakeRange(10, 40, eBit_0) });
}

TEST(RangeList, IdenticalRangeAddedTwice)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RangeSpanningMultipleExistingRanges)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 20, 30, eBit_1);
	Add(list, 40, 50, eBit_2);
	Add(list, 5, 45, eBit_3); // touches all three

	ExpectRanges(list, {
		MakeRange(0, 5, eBit_0),
		MakeRange(5, 10, Or(eBit_0, eBit_3)),
		MakeRange(10, 20, eBit_3),
		MakeRange(20, 30, Or(eBit_1, eBit_3)),
		MakeRange(30, 40, eBit_3),
		MakeRange(40, 45, Or(eBit_2, eBit_3)),
		MakeRange(45, 50, eBit_2) });
}

TEST(RangeList, MergeWithLeftNeighbor)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 20, 30, eBit_0);

	ExpectRanges(list, { MakeRange(10, 30, eBit_0) });
}

TEST(RangeList, MergeWithRightNeighbor)
{
	RangeList list;
	Add(list, 20, 30, eBit_0);
	Add(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(10, 30, eBit_0) });
}

TEST(RangeList, MergeWithBothNeighborsAtOnce)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 30, 40, eBit_0);
	Add(list, 20, 30, eBit_0); // fills the gap exactly

	ExpectRanges(list, { MakeRange(10, 40, eBit_0) });
}

TEST(RangeList, OverlapPiecesMergeWithOuterNeighbors)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 20, 30, eBit_0);
	Add(list, 5, 25, eBit_0); // overlaps both, fills the gap between them

	ExpectRanges(list, { MakeRange(0, 30, eBit_0) });
}

TEST(RangeList, NoMergeWhenBitDiffers)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 30, 40, eBit_0);
	Add(list, 20, 30, eBit_1);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, eBit_1), MakeRange(30, 40, eBit_0) });
}

TEST(RangeList, RemoveExactlyOneRange)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 10, 20, eBit_0);

	ExpectRanges(list, {});
}

TEST(RangeList, RemoveLeftPart)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Remove(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(20, 30, eBit_0) });
}

TEST(RangeList, RemoveRightPart)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Remove(list, 20, 30, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RemoveMiddlePart)
{
	RangeList list;
	Add(list, 0, 40, eBit_0);
	Remove(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(20, 40, eBit_0) });
}

TEST(RangeList, RemoveAcrossMultipleRanges)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 20, 30, eBit_0);
	Add(list, 40, 50, eBit_0);
	Remove(list, 5, 45, eBit_0);

	ExpectRanges(list, { MakeRange(0, 5, eBit_0), MakeRange(45, 50, eBit_0) });
}

TEST(RangeList, RemoveWhereNothingExists)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 30, 40, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RemoveEmptyRange)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 15, 15, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RemoveOneBitFromMultiBitRange)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 10, 20, eBit_1); // -> eBit_0 | eBit_1
	Remove(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_1) });
}

TEST(RangeList, RemoveABitThatIsNotSet)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 10, 20, eBit_1);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RemovePartialBitThenMergeWithNeighbor)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 10, 20, eBit_0); // merges into [0, 20) = eBit_0
	Add(list, 10, 20, eBit_1); // -> [0, 10) = eBit_0, [10, 20) = eBit_0 | eBit_1
	Remove(list, 10, 20, eBit_1);

	ExpectRanges(list, { MakeRange(0, 20, eBit_0) });
}

// Edge cases / invalid input. Policy: invalid input (start > end, no bit set) is ignored.
TEST(RangeList, RemoveFromEmptyList)
{
	RangeList list;
	Remove(list, 10, 20, eBit_0);

	ExpectRanges(list, {});
}

TEST(RangeList, AddInvertedRange)
{
	RangeList list;
	Add(list, 20, 10, eBit_0);

	ExpectRanges(list, {});
}

TEST(RangeList, RemoveInvertedRange)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 20, 10, eBit_0);

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RemoveRangeLargerThanExisting)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 0, 100, eBit_0);

	ExpectRanges(list, {});
}

TEST(RangeList, RemoveOnlyTouchingTheBoundary)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 0, 10, eBit_0);  // ends exactly where the range starts
	Remove(list, 20, 30, eBit_0); // starts exactly where the range ends

	ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
}

TEST(RangeList, RangeStartingAt0)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Remove(list, 0, 5, eBit_0);

	ExpectRanges(list, { MakeRange(5, 10, eBit_0) });
}

TEST(RangeList, VeryLargeValues)
{
	const size_t maxValue = static_cast<size_t>(-1);

	RangeList list;
	Add(list, maxValue - 10, maxValue, eBit_0);
	Add(list, 0, 10, eBit_0);

	ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(maxValue - 10, maxValue, eBit_0) });
}

TEST(RangeList, ZeroBit)
{
	RangeList list;
	Add(list, 10, 20, static_cast<eBit>(0)); // adding nothing is ignored
	Add(list, 30, 40, eBit_0);
	Remove(list, 30, 40, static_cast<eBit>(0)); // removing nothing is a no-op

	ExpectRanges(list, { MakeRange(30, 40, eBit_0) });
}

TEST(RangeList, AddFullyInsideExistingRangeWithSameBit)
{
	RangeList list;
	Add(list, 0, 40, eBit_0);
	Add(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(0, 40, eBit_0) });
}

TEST(RangeList, RemoveOneBitAcrossRangesWithDifferentBits)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 10, 20, eBit_0);
	Add(list, 10, 20, eBit_1); // [0,10)=eBit_0, [10,20)=eBit_0|eBit_1
	Add(list, 20, 30, eBit_1); // [20,30)=eBit_1
	Remove(list, 5, 25, eBit_0);

	// [5,10) vanishes, the remaining eBit_1 pieces merge
	ExpectRanges(list, { MakeRange(0, 5, eBit_0), MakeRange(10, 30, eBit_1) });
}

TEST(RangeList, RemoveThenReAddSameHole)
{
	RangeList list;
	Add(list, 0, 30, eBit_0);
	Remove(list, 10, 20, eBit_0);
	Add(list, 10, 20, eBit_0);

	ExpectRanges(list, { MakeRange(0, 30, eBit_0) });
}

TEST(RangeList, RemoveThenAddDifferentBitInTheHole)
{
	RangeList list;
	Add(list, 0, 30, eBit_0);
	Remove(list, 10, 20, eBit_0);
	Add(list, 10, 20, eBit_1);

	ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(10, 20, eBit_1), MakeRange(20, 30, eBit_0) });
}

TEST(RangeList, RemoveMiddleRangeNeighborsMustNotMergeAcrossTheGap)
{
	RangeList list;
	Add(list, 0, 10, eBit_0);
	Add(list, 10, 20, eBit_1);
	Add(list, 20, 30, eBit_0);
	Remove(list, 10, 20, eBit_1);

	ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(20, 30, eBit_0) });
}

TEST(RangeList, ManyAdjacentRangesAddedInReverseOrder)
{
	RangeList list;
	// Add 100 ranges [i*10, (i+1)*10) bit=eBit_0, i = 99 down to 0
	for (int i = 99; i >= 0; --i)
	{
		list.AddRange(MakeRange(i * 10, (i + 1) * 10, eBit_0));
	}

	ExpectRanges(list, { MakeRange(0, 1000, eBit_0) });
}

// Multi-bit Range values (several flags in one Range)
TEST(RangeList, AddMultiBitRangeOnTopOfSingleBit)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Add(list, 10, 20, Or(eBit_0, eBit_1)); // shares eBit_0, must still add eBit_1

	ExpectRanges(list, { MakeRange(10, 20, Or(eBit_0, eBit_1)) });
}

TEST(RangeList, RemoveMultiBitRangeContainingABitThatIsNotSet)
{
	RangeList list;
	Add(list, 10, 20, eBit_0);
	Remove(list, 10, 20, Or(eBit_0, eBit_1)); // eBit_1 was never set, must not become set

	ExpectRanges(list, {});
}

TEST(RangeList, AddMultiBitRangeAcrossPartialOverlap)
{
	RangeList list;
	Add(list, 10, 30, eBit_0);
	Add(list, 20, 40, Or(eBit_0, eBit_1));

	ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 40, Or(eBit_0, eBit_1)) });
}

static int Twice(int value)
{
	return value * 2;
}

TEST(Function, Empty)
{
	wtr::Function<int(int)> function;
	EXPECT_FALSE(function);

	wtr::Function<int(int)> null = nullptr;
	EXPECT_FALSE(null);

	function = Twice;
	EXPECT_TRUE(function);

	function = nullptr;
	EXPECT_FALSE(function);
}

TEST(Function, Call)
{
	wtr::Function<int(int)> pointer = Twice;
	EXPECT_EQ(pointer(21), 42);

	int total = 0;
	wtr::Function<void(int&, int)> add = [&total](int& last, int value)
	{
		total += value;
		last = value;
	};

	int last = 0;
	add(last, 3);
	add(last, 4);
	EXPECT_EQ(total, 7);
	EXPECT_EQ(last, 4);
}

TEST(Function, Move)
{
	wtr::Function<int(int)> source = Twice;

	wtr::Function<int(int)> moved = std::move(source);
	EXPECT_FALSE(source);
	ASSERT_TRUE(moved);
	EXPECT_EQ(moved(2), 4);

	wtr::Function<int(int)> assigned = [](int value) { return value; };
	assigned = std::move(moved);
	EXPECT_FALSE(moved);
	ASSERT_TRUE(assigned);
	EXPECT_EQ(assigned(3), 6);
}

TEST(Function, MoveOnlyCapture)
{
	wtr::Function<int()> function = [value = std::make_unique<int>(5)]() { return *value; };
	EXPECT_EQ(function(), 5);

	wtr::Function<int()> moved = std::move(function);
	ASSERT_TRUE(moved);
	EXPECT_EQ(moved(), 5);
}

TEST(Function, NullFunctionPointerStaysEmpty)
{
	int (*pointer)(int) = nullptr;

	wtr::Function<int(int)> function(pointer);
	EXPECT_FALSE(function);
}

TEST(Function, DestructionCount)
{
	const int aliveBefore = TrackedObject::s_alive;

	{
		wtr::Function<int()> function = [object = TrackedObject(1)]() { return object.m_id; };
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);

		// The move destroys the callable of the source
		wtr::Function<int()> moved = std::move(function);
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);

		// The assignment destroys the previous callable
		wtr::Function<int()> assigned = [object = TrackedObject(2)]() { return object.m_id; };
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 2);
		assigned = std::move(moved);
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);
		EXPECT_EQ(assigned(), 1);

		assigned.Reset();
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore);

		assigned = [object = TrackedObject(3)]() { return object.m_id; };
		EXPECT_EQ(TrackedObject::s_alive, aliveBefore + 1);
	}

	EXPECT_EQ(TrackedObject::s_alive, aliveBefore);
}
