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

#include <Log/include/Log.h>
#include <Log/include/LogPlatform.h>

#include <vector>
#include <string>
#include <ostream>
#include <algorithm>
#include <type_traits>
#include <cstring>
#include <cstdint>

// ---------------------------------------------------------------------------------------------
// Minimal test harness - every suite prints the same layout and ends with a PASS/FAIL verdict.
//
//   ========== <Suite> Start ==========
//   [<Suite>] [Test <id>] <name>
//     [Step]  what the test does (optional)
//     [Info]  values worth looking at (optional)
//     [PASS]  <expression>
//     [FAIL]  <expression>
//   ========== <Suite> End : N passed, M failed ==========
//   ...
//   ========== Total : N passed, M failed ==========
// ---------------------------------------------------------------------------------------------
namespace Harness
{
	struct Counter
	{
		int passed = 0;
		int failed = 0;
	};

	static Counter g_suite;
	static Counter g_total;
	static const char* g_suiteName = "";

	static void BeginSuite(const char* name)
	{
		g_suite = Counter();
		g_suiteName = name;

		LOGINFO() << "========== " << name << " Start ==========";
	}

	static void BeginCase(const char* id, const char* name)
	{
		LOGINFO() << "[" << g_suiteName << "] [Test " << id << "] " << name;
	}

	static void Check(bool condition, const char* expression)
	{
		if (condition)
		{
			++g_suite.passed;
			LOGINFO() << "  [PASS] " << expression;
		}
		else
		{
			++g_suite.failed;
			LOGINFO() << "  [FAIL] " << expression;
		}
	}

	static void EndSuite()
	{
		g_total.passed += g_suite.passed;
		g_total.failed += g_suite.failed;

		LOGINFO() << "========== " << g_suiteName << " End : " << g_suite.passed << " passed, " << g_suite.failed << " failed ==========";
	}

	// Prints the grand total and returns the number of failed checks.
	static int Summary()
	{
		LOGINFO() << "========== Total : " << g_total.passed << " passed, " << g_total.failed << " failed ==========";

		return g_total.failed;
	}
}

#define TEST_SUITE_BEGIN(name) Harness::BeginSuite(name)
#define TEST_SUITE_END() Harness::EndSuite()
#define TEST_CASE(id, name) Harness::BeginCase(id, name)
#define TEST_STEP() LOGINFO() << "  [Step] "
#define TEST_INFO() LOGINFO() << "  [Info] "
#define TEST_EXPECT(condition) Harness::Check((condition), #condition)

// Copies the elements of any iterable container into a std::vector so it can be compared with ==.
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

// Shared lifecycle-tracking type used by List/DynamicArray/StaticArray tests -
// logs every constructor/destructor/copy/move so the exact sequence of calls
// a container makes internally is visible, and counts live instances so a leak or a
// double destruction shows up as a FAIL instead of having to be spotted in the log.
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

void ListTest()
{
	TEST_SUITE_BEGIN("List");

	{
		TEST_CASE("1", "Basic Push/Pop & Front/Back");

		wtr::List<int> list;
		list.PushBack(1);
		list.PushBack(2);
		list.PushFront(0);

		TEST_INFO() << "Front : " << list.Front() << ", Back : " << list.Back() << ", Size : " << list.Size();
		TEST_EXPECT(list.Front() == 0);
		TEST_EXPECT(list.Back() == 2);
		TEST_EXPECT(list.Size() == 3);

		list.PopFront();
		list.PopBack();

		TEST_EXPECT(list.Size() == 1);
		TEST_EXPECT(list.Front() == 1);
	}

	{
		TEST_CASE("2", "Initializer List & Forward/Reverse Iteration");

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

		TEST_EXPECT(forward == expectedForward);
		TEST_EXPECT(reverse == expectedReverse);
	}

	{
		TEST_CASE("3", "Insert / Find / Erase at Position");

		wtr::List<int> list = { 10, 20, 30 };

		auto itr = list.Begin();
		++itr; // points to 20

		list.Insert(itr, 99);
		const std::vector<int> afterInsert = { 10, 99, 20, 30 };
		TEST_EXPECT(ToVector(list) == afterInsert);

		itr = list.Find(20);
		list.Erase(itr);

		const std::vector<int> afterErase = { 10, 99, 30 };
		TEST_EXPECT(ToVector(list) == afterErase);
		TEST_EXPECT(list.Size() == 3);
		TEST_EXPECT(list.Find(20) == list.End());
	}

	{
		TEST_CASE("4", "Remove by Value (removes every matching element, not just the first)");

		wtr::List<int> list = { 1, 2, 1, 3, 1 };
		list.Remove(1);

		const std::vector<int> expected = { 2, 3 };
		TEST_EXPECT(list.Size() == 2);
		TEST_EXPECT(ToVector(list) == expected);
	}

	{
		TEST_CASE("5", "Splice (whole list / single element / range)");

		// 5a. Whole-list splice: every node of 'donor' moves to the end of 'target' in one call.
		wtr::List<int> target = { 1, 2, 3 };
		wtr::List<int> donor = { 4, 5, 6 };

		target.Splice(target.End(), donor);
		TEST_EXPECT(target.Size() == 6);
		TEST_EXPECT(donor.Size() == 0);

		// 5b. Single-element splice: only '100' moves from 'single' to the front of 'target'.
		wtr::List<int> single = { 100, 200 };
		auto singleItr = single.Begin(); // 100

		target.Splice(target.Begin(), single, singleItr);
		TEST_EXPECT(target.Size() == 7);
		TEST_EXPECT(single.Size() == 1);
		TEST_EXPECT(target.Front() == 100);

		// 5c. Range splice: [rangeFirst, rangeLast) == just '7' moves into the middle of 'target'.
		wtr::List<int> range = { 7, 8, 9, 10 };
		auto rangeFirst = range.Begin();  // 7
		auto rangeLast = range.Begin();
		++rangeLast;                      // 8, so [rangeFirst, rangeLast) == { 7 }

		auto middle = target.Begin();
		++middle;

		target.Splice(middle, range, rangeFirst, rangeLast);
		TEST_EXPECT(target.Size() == 8);
		TEST_EXPECT(range.Size() == 3);

		for (const auto& value : target) { TEST_INFO() << "target Val : " << value; }
	}

	{
		TEST_CASE("6", "Move Construction & Assignment (copy is intentionally deleted on List)");

		wtr::List<int> source = { 1, 2, 3 };

		wtr::List<int> moved = std::move(source);
		TEST_INFO() << "Moved Size : " << moved.Size() << ", Source Size (After Move) : " << source.Size();
		TEST_EXPECT(moved.Size() == 3);
		TEST_EXPECT(source.Empty());

		wtr::List<int> assigned;
		assigned = std::move(moved);
		TEST_INFO() << "Assigned Size : " << assigned.Size() << ", Moved Size (After Move) : " << moved.Size();
		TEST_EXPECT(assigned.Size() == 3);
		TEST_EXPECT(moved.Empty());
	}

	// Note: List::Insert placement-constructs the Node's item directly from the forwarded
	// argument (Node's variadic constructor), so PushBack(TrackedObject(id)) only constructs once -
	// no default-construct-then-assign step, matching emplace-style construction.
	{
		TEST_CASE("7", "Object Lifecycle via Insert/Erase");

		const int aliveBefore = TrackedObject::s_alive;

		{
			wtr::List<TrackedObject> list;

			TEST_STEP() << "PushBack(TrackedObject(1))";
			list.PushBack(TrackedObject(1));

			TEST_STEP() << "PushBack(TrackedObject(2))";
			list.PushBack(TrackedObject(2));
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 2);

			TEST_STEP() << "PopFront (TrackedObject(1) destroyed)";
			list.PopFront();
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 1);
			TEST_EXPECT(list.Front().m_id == 2);
		} // TrackedObject(2) destroyed here via ~List -> Clear()

		TEST_EXPECT(TrackedObject::s_alive == aliveBefore);
	}

	TEST_SUITE_END();
}

void StaticArrayTest()
{
	TEST_SUITE_BEGIN("StaticArray");

	{
		TEST_CASE("1", "Basic Access & Fill");

		wtr::StaticArray<int, 5> arr;
		TEST_EXPECT(arr.Size() == 5);

		arr.Fill(10);
		arr[0] = 99;
		arr.Back() = 77;

		TEST_INFO() << "Index 0 : " << arr[0] << ", Front : " << arr.Front() << ", Back : " << arr.Back() << ", At(2) : " << arr.At(2);
		TEST_EXPECT(arr[0] == 99);
		TEST_EXPECT(arr.Front() == 99);
		TEST_EXPECT(arr.Back() == 77);
		TEST_EXPECT(arr.At(2) == 10);
	}

	// A short initializer list pads the remainder with the last given value.
	{
		TEST_CASE("2", "Initializer List & Iteration");

		wtr::StaticArray<std::string, 3> arr = { "Apple", "Banana" };

		const std::vector<std::string> expected = { "Apple", "Banana", "Banana" };
		TEST_EXPECT(arr.Size() == 3);
		TEST_EXPECT(ToVector(arr) == expected);
	}

	{
		TEST_CASE("3", "Object Lifecycle via Assignment");

		const int aliveBefore = TrackedObject::s_alive;

		{
			TEST_STEP() << "Create array with default constructors";
			wtr::StaticArray<TrackedObject, 2> arr; // 2x Default Constructor
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 2);

			TEST_STEP() << "Assign R-Value";
			arr[0] = TrackedObject(10); // Constructor(10) -> Move Assign -> Destructor(10)
			TEST_EXPECT(arr[0].m_id == 10);
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 2);

			TEST_STEP() << "Assign L-Value";
			TrackedObject obj(20);
			arr[1] = obj; // Copy Assign
			TEST_EXPECT(arr[1].m_id == 20);
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 3);
		} // Locals destruct in reverse declaration order: obj(20) first, then arr's slots

		TEST_EXPECT(TrackedObject::s_alive == aliveBefore);
	}

	// StaticArray move is element-wise, not a pointer swap.
	{
		TEST_CASE("4", "Copy & Move Semantics");

		wtr::StaticArray<int, 3> original = { 1, 2, 3 };

		wtr::StaticArray<int, 3> copyArr = original;
		copyArr[0] = 999;
		TEST_INFO() << "Copy[0] modified : " << copyArr[0] << ", Original[0] unaffected : " << original[0];
		TEST_EXPECT(copyArr[0] == 999);
		TEST_EXPECT(original[0] == 1);

		wtr::StaticArray<int, 3> moveArr = std::move(original);
		TEST_INFO() << "Move[0] : " << moveArr[0] << ", Original Size : " << original.Size();
		TEST_EXPECT(moveArr[0] == 1);
		TEST_EXPECT(original.Size() == 3); // StaticArray can't shrink
	}

	{
		TEST_CASE("5", "Const Access");

		const wtr::StaticArray<int, 3> constArr = { 100, 200, 300 };

		TEST_EXPECT(constArr.Front() == 100);
		TEST_EXPECT(constArr.Back() == 300);
		TEST_EXPECT(constArr.At(1) == 200);

		// constArr[0] = 500; // Expected compile error - const StaticArray is read-only
	}

	TEST_SUITE_END();
}

void DynamicArrayTest()
{
	TEST_SUITE_BEGIN("DynamicArray");

	{
		TEST_CASE("1", "Basic PushBack & Access");

		wtr::DynamicArray<int> arr;
		arr.Reserve(4);
		TEST_INFO() << "Initial Capacity : " << arr.Capacity();
		TEST_EXPECT(arr.Capacity() >= 4);

		arr.PushBack(10);
		arr.PushBack(20);
		arr.PushBack(30);

		TEST_EXPECT(arr.Size() == 3);
		TEST_EXPECT(arr.Front() == 10);
		TEST_EXPECT(arr.Back() == 30);
	}

	{
		TEST_CASE("2", "Initializer List & Iterator");

		wtr::DynamicArray<std::string> arr = { "Apple", "Banana", "Cherry" };

		const std::vector<std::string> expected = { "Apple", "Banana", "Cherry" };
		TEST_EXPECT(ToVector(arr) == expected);
	}

	// PushBack(T&&) moves via EmplaceBack(std::move(data)), matching std::vector.
	// EmplaceBack still wins for a fresh object: it constructs T directly in place from the
	// given args, so there's no temporary to move from at all.
	{
		TEST_CASE("3", "Object Lifecycle - PushBack vs EmplaceBack");

		const int aliveBefore = TrackedObject::s_alive;

		{
			wtr::DynamicArray<TrackedObject> arr;

			TEST_STEP() << "PushBack R-Value (Move Constructor expected)";
			arr.PushBack(TrackedObject(1));
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 1);

			TEST_STEP() << "EmplaceBack (constructed directly in place, no copy/move)";
			arr.EmplaceBack(2);
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 2);

			TEST_STEP() << "PopBack (Destructor(2) expected)";
			arr.PopBack();
			TEST_EXPECT(TrackedObject::s_alive == aliveBefore + 1);
			TEST_EXPECT(arr.Back().m_id == 1);
		} // Destructor(1) expected here via ~DynamicArray -> Clear()

		TEST_EXPECT(TrackedObject::s_alive == aliveBefore);
	}

	{
		TEST_CASE("4", "Copy & Move Semantics");

		wtr::DynamicArray<int> original = { 1, 2, 3 };

		wtr::DynamicArray<int> copyArr = original;
		TEST_EXPECT(copyArr.Size() == 3);
		TEST_EXPECT(copyArr[0] == 1);

		wtr::DynamicArray<int> assignArr;
		assignArr = original;
		TEST_EXPECT(assignArr.Size() == 3);

		wtr::DynamicArray<int> moveArr = std::move(original);
		TEST_INFO() << "Move Size : " << moveArr.Size() << ", Original Size (After Move) : " << original.Size();
		TEST_EXPECT(moveArr.Size() == 3);
		TEST_EXPECT(original.Size() == 0);
	}

	{
		TEST_CASE("5", "Insert & Erase");

		wtr::DynamicArray<int> arr = { 10, 20, 30, 40, 50 };

		auto it = arr.begin();
		++it; ++it; // points to 30

		arr.Insert(it, 99);
		const std::vector<int> afterInsert = { 10, 20, 99, 30, 40, 50 };
		TEST_EXPECT(ToVector(arr) == afterInsert);

		it = arr.begin();
		++it; // points to 20

		arr.Erase(it);
		const std::vector<int> afterErase = { 10, 99, 30, 40, 50 };
		TEST_EXPECT(ToVector(arr) == afterErase);
	}

	{
		TEST_CASE("6", "Resize & Clear");

		wtr::DynamicArray<int> arr = { 1, 2, 3 };

		arr.Resize(5);
		TEST_INFO() << "Resize(5), Size : " << arr.Size() << ", Capacity : " << arr.Capacity();
		const std::vector<int> grown = { 1, 2, 3, 0, 0 };
		TEST_EXPECT(ToVector(arr) == grown);

		arr.Resize(2);
		const std::vector<int> shrunk = { 1, 2 };
		TEST_EXPECT(ToVector(arr) == shrunk);

		arr.Clear();
		TEST_EXPECT(arr.Size() == 0);
		TEST_EXPECT(arr.Empty());
	}

	TEST_SUITE_END();
}

void HashSetTest()
{
	TEST_SUITE_BEGIN("HashSet");

	{
		TEST_CASE("1", "Integer Set (Duplicate Check)");

		wtr::HashSet<int> set{ 3, 1, 2, 3, 4, 2, 2, 4 }; // dedup to {1,2,3,4}

		set.Insert(10);
		set.Insert(15);
		auto result = set.Insert(10); // duplicate

		TEST_EXPECT(!result.second);
		TEST_EXPECT(set.Size() == 6);
		TEST_EXPECT(set.Contains(1) && set.Contains(2) && set.Contains(3) && set.Contains(4));
		TEST_EXPECT(set.Contains(10) && set.Contains(15));

		for (const auto& val : set) { TEST_INFO() << "Val : " << val; }
	}

	{
		TEST_CASE("2", "String Set & Erase");

		wtr::HashSet<std::string> set;
		set.Insert("Apple");
		set.Insert("Banana");
		set.Insert("Cherry");
		TEST_EXPECT(set.Size() == 3);

		set.Erase("Apple");
		TEST_EXPECT(set.Size() == 2);

		set.Erase("Ghost"); // non-existent key, must be a safe no-op
		TEST_EXPECT(set.Size() == 2);

		auto it = set.Begin();
		while (it != set.End())
		{
			it = set.Erase(it);
		}

		TEST_EXPECT(set.Empty());
	}

	{
		TEST_CASE("3", "Custom Struct Set (custom hasher)");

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
		vecSet.Emplace(1, 1); // duplicate, ignored
		vecSet.Insert({ 3, 3 });

		TEST_EXPECT(vecSet.Size() == 3);
		for (const auto& v : vecSet) { TEST_INFO() << "Vector : " << v.x << " " << v.y; }
	}

	// Large insert count forces multiple rehashes.
	{
		TEST_CASE("4", "Rehash Stress Test");

		wtr::HashSet<int> set;
		const int count = 200;
		for (int i = 0; i < count; ++i)
		{
			set.Insert(i);
		}

		bool allFound = true;
		for (int i = 0; i < count; ++i)
		{
			if (!set.Contains(i))
			{
				allFound = false;
				break;
			}
		}

		TEST_EXPECT(set.Size() == static_cast<size_t>(count));
		TEST_EXPECT(allFound);
	}

	TEST_SUITE_END();
}

void HashMapTest()
{
	TEST_SUITE_BEGIN("HashMap");

	{
		TEST_CASE("1", "Int-String Map (Basic Ops)");

		wtr::HashMap<int, std::string> map;
		map[1] = "One";
		map[2] = "Two";
		map[10] = "Ten";
		map.Emplace(5, "Five");
		map[1] = "Uno"; // update existing key

		TEST_EXPECT(map.Size() == 4);
		TEST_EXPECT(map[1] == "Uno");
		TEST_EXPECT(map[5] == "Five");

		for (auto& pair : map) { TEST_INFO() << "Key: " << pair.first << ", Value: " << pair.second; }
	}

	{
		TEST_CASE("2", "Const Map Access (At)");

		wtr::HashMap<std::string, int> map;
		map["HP"] = 100;
		map["MP"] = 50;

		const auto& constMap = map;
		TEST_EXPECT(constMap.At("HP") == 100);
		TEST_EXPECT(constMap.At("MP") == 50);
	}

	{
		TEST_CASE("3", "TryEmplace (only inserts when the key is missing)");

		wtr::HashMap<int, int> map;
		map[1] = 100;

		auto first = map.TryEmplace(1, 999);  // key exists -> ignored, returns (itr, false)
		auto second = map.TryEmplace(2, 200); // key missing -> inserted, returns (itr, true)

		TEST_EXPECT(!first.second);
		TEST_EXPECT(map[1] == 100);
		TEST_EXPECT(second.second);
		TEST_EXPECT(map[2] == 200);
	}

	{
		TEST_CASE("4", "Custom Struct Key/Value");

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
		playerMap[p1] -= 10; // take damage, HP: 100 -> 90

		TEST_EXPECT(playerMap[p1] == 90);

		playerMap.Erase(p2);
		TEST_EXPECT(playerMap.Find(p2) == playerMap.End());
		TEST_EXPECT(playerMap.Find(p1) != playerMap.End());
	}

	{
		TEST_CASE("5", "Rehash Stress Test");

		wtr::HashMap<int, int> map;
		const int count = 200;
		for (int i = 0; i < count; ++i)
		{
			map[i] = i * 10;
		}

		bool allFound = true;
		for (int i = 0; i < count; ++i)
		{
			if (map.Find(i) == map.End() || map[i] != i * 10)
			{
				allFound = false;
				break;
			}
		}

		TEST_EXPECT(map.Size() == static_cast<size_t>(count));
		TEST_EXPECT(allFound);
	}

	TEST_SUITE_END();
}

void ArenaTest()
{
	TEST_SUITE_BEGIN("Arena");

	// Each Allocate call is backed by its own operator new block.
	{
		TEST_CASE("1", "Basic Allocate & Deallocate");

		wtr::Arena arena;

		void* memory = arena.Allocate(sizeof(int));
		TEST_EXPECT(nullptr != memory);

		if (nullptr != memory)
		{
			int* value = new (memory) int(42);
			TEST_EXPECT(*value == 42);

			arena.Deallocate(memory);
		}
	}

	// Arena has no shared buffer, so writing through one block must never disturb another,
	// and freeing out of order (b, then a, then c) must not corrupt the page list.
	{
		TEST_CASE("2", "Multiple Independent Allocations");

		wtr::Arena arena;

		void* a = arena.Allocate(64);
		void* b = arena.Allocate(128);
		void* c = arena.Allocate(256);

		TEST_EXPECT(a != b && b != c && a != c);

		std::memset(a, 0xAA, 64);
		std::memset(c, 0xCC, 256);

		TEST_EXPECT(static_cast<unsigned char*>(a)[63] == 0xAA);
		TEST_EXPECT(static_cast<unsigned char*>(c)[255] == 0xCC);

		arena.Deallocate(b);
		arena.Deallocate(a);
		arena.Deallocate(c);
	}

	// alignSize here only controls where the internal Page header is placed right after the
	// payload, not the returned pointer itself. 'memory' is always the raw base of the
	// ::operator new block, so its alignment is whatever operator new's default guarantee is
	// (__STDCPP_DEFAULT_NEW_ALIGNMENT__), regardless of what alignSize is passed in.
	{
		TEST_CASE("3", "Default operator new Alignment");

		wtr::Arena arena;

		void* memory = arena.Allocate(sizeof(double), alignof(double));
		TEST_INFO() << "Requested align : " << alignof(double);
		TEST_EXPECT((reinterpret_cast<uintptr_t>(memory) % alignof(double)) == 0);

		arena.Deallocate(memory);
	}

	{
		TEST_CASE("4", "Move Constructor Transfers Ownership");

		wtr::Arena source;
		void* memory = source.Allocate(32);
		TEST_EXPECT(nullptr != memory);

		wtr::Arena moved = std::move(source);

		// The moved-from arena no longer owns any page, so only 'moved' may Deallocate it safely.
		moved.Deallocate(memory);
		TEST_EXPECT(true); // reaching this line means the Deallocate did not crash
	}

	TEST_SUITE_END();
}

void LinearArenaTest()
{
	TEST_SUITE_BEGIN("LinearArena");

	// Consecutive Allocate<T>() calls land in the same page at increasing addresses,
	// since this is a pure bump pointer, not a free-list allocator.
	{
		TEST_CASE("1", "Basic Bump Allocation");

		wtr::LinearArena arena;

		int* a = new (arena.Allocate<int>()) int(1);
		int* b = new (arena.Allocate<int>()) int(2);
		int* c = new (arena.Allocate<int>()) int(3);

		TEST_INFO() << "A : " << *a << ", B : " << *b << ", C : " << *c;
		TEST_EXPECT(*a == 1 && *b == 2 && *c == 3);
		TEST_EXPECT(a < b && b < c);
	}

	// Mixed-size allocations must still land on aligned addresses.
	{
		TEST_CASE("2", "Alignment Within a Page");

		wtr::LinearArena arena;

		arena.Allocate(1, alignof(char)); // misalign the bump offset first
		double* aligned = static_cast<double*>(arena.Allocate(sizeof(double), alignof(double)));

		TEST_EXPECT((reinterpret_cast<uintptr_t>(aligned) % alignof(double)) == 0);
	}

	// Page::MIN_SIZE is 64KB.
	{
		TEST_CASE("3", "Oversized Allocation Forces a New Page");

		wtr::LinearArena arena;

		const size_t bigSize = 128 * 1024; // bigger than Page::MIN_SIZE
		void* big = arena.Allocate(bigSize, alignof(std::max_align_t));

		TEST_EXPECT(nullptr != big);

		if (nullptr != big)
		{
			std::memset(big, 0xEE, bigSize);
			TEST_EXPECT(static_cast<unsigned char*>(big)[bigSize - 1] == 0xEE);
		}
	}

	// Once one page can no longer fit the next request, GetPage() falls through and a second
	// page is created automatically.
	{
		TEST_CASE("4", "Multiple Pages Chain Together");

		wtr::LinearArena arena;

		const size_t blockSize = 20 * 1024; // 4 of these exceed one 64KB page
		void* first = arena.Allocate(blockSize, alignof(std::max_align_t));
		void* second = arena.Allocate(blockSize, alignof(std::max_align_t));
		void* third = arena.Allocate(blockSize, alignof(std::max_align_t));
		void* fourth = arena.Allocate(blockSize, alignof(std::max_align_t)); // spills into a new page

		TEST_EXPECT(nullptr != first && nullptr != second && nullptr != third && nullptr != fourth);
	}

	// Reset() rewinds every page's bump offset back to 0 without releasing the underlying
	// memory, so the next Allocate() reuses the same address as before. There is no per-object
	// Deallocate() here - LinearArena only supports resetting the whole arena at once.
	{
		TEST_CASE("5", "Reset Reuses Page Memory");

		wtr::LinearArena arena;

		int* before = new (arena.Allocate<int>()) int(10);
		void* beforeAddr = before;

		arena.Reset();

		int* after = new (arena.Allocate<int>()) int(20);
		void* afterAddr = after;

		TEST_EXPECT(beforeAddr == afterAddr);
	}

	TEST_SUITE_END();
}

void TLSFArenaTest()
{
	TEST_SUITE_BEGIN("TLSFArena");

	{
		TEST_CASE("1", "Init & Single Allocate");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024); // 1MB

		auto alloc = arena.Allocate(1000);

		TEST_INFO() << "Offset : " << alloc.offset << ", Size : " << alloc.size << ", Index : " << alloc.index;
		TEST_EXPECT(alloc.offset == 0);
		TEST_EXPECT(alloc.size >= 1000);
	}

	// Offsets should be contiguous, no overlap.
	{
		TEST_CASE("2", "Sequential Allocate (No Overlap)");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		auto a = arena.Allocate(1024);
		auto b = arena.Allocate(2048);
		auto c = arena.Allocate(512);

		TEST_INFO() << "A : offset=" << a.offset << " size=" << a.size;
		TEST_INFO() << "B : offset=" << b.offset << " size=" << b.size;
		TEST_INFO() << "C : offset=" << c.offset << " size=" << c.size;

		TEST_EXPECT(b.offset == a.offset + a.size);
		TEST_EXPECT(c.offset == b.offset + b.size);
	}

	// Freed space should be reusable.
	{
		TEST_CASE("3", "Free & Reallocate");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		auto a = arena.Allocate(1024);
		arena.Deallocate(a);

		auto b = arena.Allocate(1024);

		TEST_INFO() << "Freed A : offset=" << a.offset << ", Reallocated B : offset=" << b.offset;
		TEST_EXPECT(b.offset == a.offset);
	}

	// Freeing neighbors should merge back into one block.
	{
		TEST_CASE("4", "Merge on Free (Left/Right Neighbor)");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		auto a = arena.Allocate(1024);
		auto b = arena.Allocate(1024);
		auto c = arena.Allocate(1024);

		TEST_STEP() << "Free B first : both neighbors still allocated -> no merge";
		arena.Deallocate(b);

		TEST_STEP() << "Free A : right neighbor(B) is free -> merges into A";
		arena.Deallocate(a);

		TEST_STEP() << "Free C : left neighbor(A+B merged) is free -> merges into one block";
		arena.Deallocate(c);

		const size_t mergedTarget = a.size + b.size + c.size;
		auto merged = arena.Allocate(mergedTarget);

		TEST_INFO() << "Merged Allocate : offset=" << merged.offset << " size=" << merged.size;
		TEST_EXPECT(merged.offset == a.offset);
		TEST_EXPECT(merged.size >= mergedTarget);
	}

	// Allocate several blocks, free all, the whole arena should be reclaimable.
	{
		TEST_CASE("5", "Full Cycle (Alloc All -> Free All -> Reclaim Whole Arena)");

		const size_t totalSize = 1024 * 1024;
		wtr::TLSFArena arena;
		arena.Init(totalSize);

		auto x = arena.Allocate(10000);
		auto y = arena.Allocate(20000);
		auto z = arena.Allocate(5000);

		TEST_STEP() << "Free in a mixed order (not purely sequential) to exercise all merge directions";
		arena.Deallocate(y);
		arena.Deallocate(x);
		arena.Deallocate(z);

		auto full = arena.Allocate(totalSize);

		TEST_INFO() << "Full Reclaim : offset=" << full.offset << " size=" << full.size;
		TEST_EXPECT(full.offset == 0);
		TEST_EXPECT(full.size == totalSize);
	}

	// Reusing an isolated free block that exactly fits.
	{
		TEST_CASE("6", "Exact-Size Match Allocate & Double-Allocation Guard");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		auto a = arena.Allocate(2048);
		auto b = arena.Allocate(2048);
		auto c = arena.Allocate(2048);

		// B is sandwiched between two still-allocated blocks, so freeing it
		// cannot merge with either neighbor - it stays an isolated, exact-size free block.
		arena.Deallocate(b);

		auto d = arena.Allocate(2048);

		TEST_INFO() << "B (freed) : offset=" << b.offset << " size=" << b.size;
		TEST_INFO() << "D (reallocated) : offset=" << d.offset << " size=" << d.size;
		TEST_EXPECT(d.offset == b.offset);
		TEST_EXPECT(d.size == b.size);

		// D is now allocated again (not free). Requesting the same size again must NOT
		// hand back the same block - this guards against the exact-match double-allocation bug.
		auto e = arena.Allocate(2048);

		TEST_INFO() << "E (should differ from D) : offset=" << e.offset << " size=" << e.size;
		TEST_EXPECT(e.offset != d.offset);
	}

	{
		TEST_CASE("7", "Multiple Free Blocks Sharing One Size Bucket");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		// Wall off each candidate with an allocated neighbor so freeing it
		// can never merge away - forces a,b,c to stay free at the exact same time.
		auto a = arena.Allocate(1024);      // offset 0
		auto wall1 = arena.Allocate(1024);  // offset 1024, stays allocated
		auto b = arena.Allocate(1024);      // offset 2048
		auto wall2 = arena.Allocate(1024);  // offset 3072, stays allocated
		auto c = arena.Allocate(1024);      // offset 4096
		auto wall3 = arena.Allocate(1024);  // offset 5120, stays allocated

		arena.Deallocate(a);
		arena.Deallocate(b);
		arena.Deallocate(c);

		TEST_INFO() << "Freed A : offset=" << a.offset << ", B : offset=" << b.offset << ", C : offset=" << c.offset;

		// All three now sit free, at the same time, in the same size bucket.
		auto d = arena.Allocate(1024);
		auto e = arena.Allocate(1024);
		auto f = arena.Allocate(1024);

		TEST_INFO() << "D : offset=" << d.offset << ", E : offset=" << e.offset << ", F : offset=" << f.offset;

		std::vector<size_t> expected = { a.offset, b.offset, c.offset };
		std::vector<size_t> actual = { d.offset, e.offset, f.offset };

		std::sort(expected.begin(), expected.end());
		std::sort(actual.begin(), actual.end());

		TEST_EXPECT(expected == actual); // all three reused, no loss, no duplication
	}

	// The block of the size class can be smaller than the request, it is never returned.
	{
		TEST_CASE("8", "Never Smaller Than The Request");

		wtr::TLSFArena arena;
		arena.Init(4 * 1024 * 1024);

		auto a = arena.Allocate(4096);
		auto wall = arena.Allocate(100);

		arena.Deallocate(a);

		auto b = arena.Allocate(4097);

		TEST_INFO() << "A : size=" << a.size << ", B (request 4097) : offset=" << b.offset << " size=" << b.size;
		TEST_EXPECT(b.index != wtr::TLSFArena::NULL_INDEX);
		TEST_EXPECT(b.size >= 4097);
		TEST_EXPECT(b.offset != a.offset);

		arena.Deallocate(wall);
		arena.Deallocate(b);
		TEST_EXPECT(arena.IsEmpty());
	}

	{
		TEST_CASE("9", "Aligned Offset (Gap Returned To The Free List)");

		wtr::TLSFArena arena;
		arena.Init(1024 * 1024);

		const size_t aligns[] = { 4, 16, 256, 4096, 65536 };

		std::vector<wtr::TLSFArena::Allocation> allocations;
		bool aligned = true;
		bool enough = true;
		for (const size_t align : aligns)
		{
			// An odd sized block in front shifts the offset, so each alignment needs a gap
			allocations.push_back(arena.Allocate(1));
			auto a = arena.Allocate(100, align);

			TEST_INFO() << "Align : " << align << ", offset=" << a.offset << " size=" << a.size;
			aligned = aligned && (a.index != wtr::TLSFArena::NULL_INDEX) && (a.offset % align == 0);
			enough = enough && (a.size >= 100);

			allocations.push_back(a);
		}

		TEST_EXPECT(aligned);
		TEST_EXPECT(enough);

		for (const auto& allocation : allocations)
		{
			arena.Deallocate(allocation);
		}

		TEST_STEP() << "All the gaps are returned and merged, the whole arena is reclaimable";
		TEST_EXPECT(arena.IsEmpty());

		auto full = arena.Allocate(1024 * 1024);
		TEST_EXPECT(full.offset == 0);
		TEST_EXPECT(full.size == 1024 * 1024);
	}

	// The arena of the single block (the dedicated arena) must serve the whole size, even if the size is not on the class boundary.
	{
		TEST_CASE("10", "Whole Size Request (Dedicated Arena)");

		const size_t sizes[] = { 8294400, 7372800, 5000000, 6 * 1024 * 1024 + 1, 22369792 };
		const size_t aligns[] = { 0, 256 };

		bool passed = true;
		for (const size_t size : sizes)
		{
			for (const size_t align : aligns)
			{
				// The size of the aligned allocation is the multiple of the alignment, so the arena has the aligned size
				const size_t total = (align == 0) ? size : (((size + align - 1) / align) * align);

				wtr::TLSFArena arena;
				arena.Init(total);

				auto whole = arena.Allocate(size, align);

				TEST_INFO() << "Size : " << size << ", Align : " << align << ", offset=" << whole.offset << " size=" << whole.size;
				passed = passed && (whole.index != wtr::TLSFArena::NULL_INDEX) && (whole.offset == 0) && (whole.size == total);
			}
		}

		TEST_EXPECT(passed);
	}

	{
		TEST_CASE("11", "Free All & Whole Size Again (IsEmpty)");

		const size_t sizes[] = { 8294400, 5000000, 22369792 };

		bool passed = true;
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

			TEST_INFO() << "Size : " << size << ", offset=" << whole.offset << " size=" << whole.size;
			passed = passed && (whole.index != wtr::TLSFArena::NULL_INDEX) && (whole.offset == 0) && (whole.size == size);

			arena.Deallocate(whole);
			passed = passed && arena.IsEmpty();
		}

		TEST_EXPECT(passed);
	}

	TEST_SUITE_END();
}

void VariantTest()
{
	TEST_SUITE_BEGIN("Variant");

	{
		TEST_CASE("1", "Base Type");

		wtr::Variant<int, float, double> var;

		var.Set(1.0f);

		TEST_EXPECT(var.Is<float>());
		TEST_EXPECT(var.Get<float>() == 1.0f);
		TEST_EXPECT(var.GetIndex() == 1);

		var.Set(2.0);

		TEST_EXPECT(var.Is<double>());
		TEST_EXPECT(!var.Is<float>());
		TEST_EXPECT(var.Get<double>() == 2.0);
		TEST_EXPECT(var.GetIndex() == 2);
	}

	{
		TEST_CASE("2", "Copy");

		wtr::Variant<int, float, double> var;

		var.Set(100);

		wtr::Variant<int, float, double> var1 = var;

		TEST_EXPECT(var1.Is<int>());
		TEST_EXPECT(var1.Get<int>() == 100);
	}

	{
		TEST_CASE("3", "Object Destruct");

		class Object
		{
		public:
			Object()
			{
				LOGINFO() << "Object Constructor!";
			}
			~Object()
			{
				LOGINFO() << "Object Destructor!";
			}
		};

		wtr::Variant<int, Object> var2;

		var2.Set(Object());
		TEST_EXPECT(var2.Is<Object>());

		TEST_STEP() << "Set(1) must destroy the held Object";
		var2.Set(1);
		TEST_EXPECT(var2.Is<int>());
		TEST_EXPECT(!var2.Is<Object>());
	}

	{
		TEST_CASE("4", "STL Container");

		wtr::Variant<std::vector<int>, std::vector<float>, std::vector<double>> var3;
		var3.Set(std::vector<int>{ 1, 2, 3, 4, 5 });

		TEST_EXPECT(var3.Is<std::vector<int>>());
		TEST_EXPECT(var3.Get<std::vector<int>>()[0] == 1);
		TEST_EXPECT(var3.Get<std::vector<int>>().size() == 5);
	}

	{
		TEST_CASE("5", "Deep Copy");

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

		TEST_EXPECT(var2.Get<std::string>() == "Hello World!");
		TEST_EXPECT(var1.Get<std::string>() == "Hello World!"); // source untouched by the copy

		var3 = std::move(var1);

		TEST_EXPECT(var3.Get<std::string>() == "Hello World!");
	}

	{
		TEST_CASE("6", "Hash Value");

		wtr::Variant<int, float, double> var4, var5, var6, var7;
		var4.Set(1.0f);
		var5.Set(1.2f);
		var6.Set(0.0f);
		var7.Set(2.0f);

		TEST_INFO() << "Hash Value : " << var4.GetHash();
		TEST_INFO() << "Hash Value : " << var5.GetHash();
		TEST_INFO() << "Hash Value : " << var6.GetHash();
		TEST_INFO() << "Hash Value : " << var7.GetHash();

		wtr::Variant<int, float, double> sameAsVar4 = var4;
		TEST_EXPECT(sameAsVar4.GetHash() == var4.GetHash());

		wtr::HashSet<wtr::Variant<int, float, double>> set;

		set.Insert(var4);
		set.Insert(var5);
		set.Insert(var6);
		set.Insert(var7);
		set.Insert(sameAsVar4); // duplicate of var4

		TEST_EXPECT(set.Size() == 4);

		for (auto& iter : set)
		{
			TEST_INFO() << "Value : " << iter.Get<float>() << " | Hash Value : " << iter.GetHash();
		}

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

		TEST_INFO() << "Hash Value : " << var8.GetHash();
		TEST_INFO() << "Hash Value : " << var9.GetHash();

		wtr::Variant<std::string, int, Object, std::vector<float>> sameAsVar8 = var8;
		TEST_EXPECT(sameAsVar8.GetHash() == var8.GetHash());
	}

	TEST_SUITE_END();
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

// Logs the input before applying it, so the log reads as a step-by-step scenario.
static void AddLogged(RangeList& list, size_t start, size_t end, eBit bit)
{
	TEST_STEP() << "Add [" << start << ", " << end << ") bit=" << BitToString(bit);
	list.AddRange(MakeRange(start, end, bit));
}

static void RemoveLogged(RangeList& list, size_t start, size_t end, eBit bit)
{
	TEST_STEP() << "Remove [" << start << ", " << end << ") bit=" << BitToString(bit);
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

// Compares the list's ranges (in order) with the expected ones and logs both.
static void ExpectRanges(RangeList& list, const std::vector<Range>& expected)
{
	std::vector<Range> actual;
	for (const auto& range : list.GetRanges())
	{
		actual.push_back(range);
	}

	bool same = actual.size() == expected.size();
	for (size_t i = 0; same && i < actual.size(); ++i)
	{
		same = actual[i].start == expected[i].start
			&& actual[i].end == expected[i].end
			&& actual[i].bit == expected[i].bit;
	}

	TEST_INFO() << "Expected : " << RangesToString(expected);
	TEST_INFO() << "Actual   : " << RangesToString(actual);
	Harness::Check(same, "ranges match expected");
}

// Ranges are half-open [start, end). Overlapping bits are OR-ed together; touching ranges with
// identical bits are merged; RemoveRange clears bits and drops ranges left with none.
void RangeListTest()
{
	TEST_SUITE_BEGIN("RangeList");

	{
		TEST_CASE("1", "Add To Empty List");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("2", "Non-Overlapping, Out-Of-Order Insert (must end up sorted by start)");

		RangeList list;
		AddLogged(list, 30, 40, eBit_0);
		AddLogged(list, 10, 20, eBit_1); // before the first
		AddLogged(list, 50, 60, eBit_2); // after the last
		AddLogged(list, 22, 28, eBit_3); // in between

		ExpectRanges(list, { MakeRange(10, 20, eBit_1), MakeRange(22, 28, eBit_3), MakeRange(30, 40, eBit_0), MakeRange(50, 60, eBit_2) });
	}

	{
		TEST_CASE("3", "Empty Range Is Ignored");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 15, 15, eBit_1); // start == end

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("4", "Adjacent Ranges (touching is not overlapping)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 20, 30, eBit_1);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, eBit_1) });
	}

	{
		TEST_CASE("5a", "Overlap Left (different bit)");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		AddLogged(list, 0, 20, eBit_1); // overlap = [10, 20)

		ExpectRanges(list, { MakeRange(0, 10, eBit_1), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 30, eBit_0) });
	}

	{
		TEST_CASE("5b", "Overlap Right (different bit)");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		AddLogged(list, 20, 40, eBit_1); // overlap = [20, 30)

		ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, Or(eBit_0, eBit_1)), MakeRange(30, 40, eBit_1) });
	}

	{
		TEST_CASE("5c", "Overlap Middle (new range inside existing, different bit)");

		RangeList list;
		AddLogged(list, 0, 40, eBit_0);
		AddLogged(list, 10, 20, eBit_1); // overlap = [10, 20)

		ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 40, eBit_0) });
	}

	{
		TEST_CASE("5d", "Overlap Covers Existing (new range contains existing, different bit)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 0, 40, eBit_1); // overlap = [10, 20)

		ExpectRanges(list, { MakeRange(0, 10, eBit_1), MakeRange(10, 20, Or(eBit_0, eBit_1)), MakeRange(20, 40, eBit_1) });
	}

	{
		TEST_CASE("6", "Overlap With Same Bit (merged into one range)");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		AddLogged(list, 20, 40, eBit_0); // overlap = [20, 30)

		ExpectRanges(list, { MakeRange(10, 40, eBit_0) });
	}

	{
		TEST_CASE("7", "Identical Range Added Twice");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("8", "Range Spanning Multiple Existing Ranges");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 20, 30, eBit_1);
		AddLogged(list, 40, 50, eBit_2);
		AddLogged(list, 5, 45, eBit_3); // touches all three

		ExpectRanges(list, {
			MakeRange(0, 5, eBit_0),
			MakeRange(5, 10, Or(eBit_0, eBit_3)),
			MakeRange(10, 20, eBit_3),
			MakeRange(20, 30, Or(eBit_1, eBit_3)),
			MakeRange(30, 40, eBit_3),
			MakeRange(40, 45, Or(eBit_2, eBit_3)),
			MakeRange(45, 50, eBit_2) });
	}

	{
		TEST_CASE("9a", "Merge With Left Neighbor (same bit, touching)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 20, 30, eBit_0);

		ExpectRanges(list, { MakeRange(10, 30, eBit_0) });
	}

	{
		TEST_CASE("9b", "Merge With Right Neighbor (same bit, touching)");

		RangeList list;
		AddLogged(list, 20, 30, eBit_0);
		AddLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(10, 30, eBit_0) });
	}

	{
		TEST_CASE("9c", "Merge With Both Neighbors At Once (3 ranges -> 1)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 30, 40, eBit_0);
		AddLogged(list, 20, 30, eBit_0); // fills the gap exactly

		ExpectRanges(list, { MakeRange(10, 40, eBit_0) });
	}

	{
		TEST_CASE("9d", "Overlap Pieces Merge With Outer Neighbors");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 20, 30, eBit_0);
		AddLogged(list, 5, 25, eBit_0); // overlaps both, fills the gap between them

		ExpectRanges(list, { MakeRange(0, 30, eBit_0) });
	}

	{
		TEST_CASE("9e", "No Merge When Bit Differs (touching on both sides)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 30, 40, eBit_0);
		AddLogged(list, 20, 30, eBit_1);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 30, eBit_1), MakeRange(30, 40, eBit_0) });
	}

	{
		TEST_CASE("10a", "Remove Exactly One Range");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, {});
	}

	{
		TEST_CASE("10b", "Remove Left Part");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		RemoveLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(20, 30, eBit_0) });
	}

	{
		TEST_CASE("10c", "Remove Right Part");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		RemoveLogged(list, 20, 30, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("10d", "Remove Middle Part (range splits in two)");

		RangeList list;
		AddLogged(list, 0, 40, eBit_0);
		RemoveLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(20, 40, eBit_0) });
	}

	{
		TEST_CASE("10e", "Remove Across Multiple Ranges (gaps are not filled)");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 20, 30, eBit_0);
		AddLogged(list, 40, 50, eBit_0);
		RemoveLogged(list, 5, 45, eBit_0);

		ExpectRanges(list, { MakeRange(0, 5, eBit_0), MakeRange(45, 50, eBit_0) });
	}

	{
		TEST_CASE("10f", "Remove Where Nothing Exists (no-op)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 30, 40, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("10g", "Remove Empty Range (no-op)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 15, 15, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("10h", "Remove One Bit From Multi-Bit Range");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, eBit_1); // -> eBit_0 | eBit_1
		RemoveLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_1) });
	}

	{
		TEST_CASE("10i", "Remove A Bit That Is Not Set (no-op)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 10, 20, eBit_1);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("10j", "Remove Partial Bit, Then Merge With Neighbor");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 10, 20, eBit_0); // merges into [0, 20) = eBit_0
		AddLogged(list, 10, 20, eBit_1); // -> [0, 10) = eBit_0, [10, 20) = eBit_0 | eBit_1
		RemoveLogged(list, 10, 20, eBit_1);

		ExpectRanges(list, { MakeRange(0, 20, eBit_0) });
	}

	// Edge cases / invalid input. Policy: invalid input (start > end, no bit set) is ignored.
	{
		TEST_CASE("11a", "Remove From Empty List");

		RangeList list;
		RemoveLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, {});
	}

	{
		TEST_CASE("11b", "Add Inverted Range (start > end)");

		RangeList list;
		AddLogged(list, 20, 10, eBit_0);

		ExpectRanges(list, {});
	}

	{
		TEST_CASE("11c", "Remove Inverted Range (start > end)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 20, 10, eBit_0);

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("11d", "Remove Range Larger Than Existing (superset)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 0, 100, eBit_0);

		ExpectRanges(list, {});
	}

	{
		TEST_CASE("11e", "Remove Only Touching The Boundary (no overlap)");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 0, 10, eBit_0);  // ends exactly where the range starts
		RemoveLogged(list, 20, 30, eBit_0); // starts exactly where the range ends

		ExpectRanges(list, { MakeRange(10, 20, eBit_0) });
	}

	{
		TEST_CASE("11f", "Range Starting At 0");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		RemoveLogged(list, 0, 5, eBit_0);

		ExpectRanges(list, { MakeRange(5, 10, eBit_0) });
	}

	{
		TEST_CASE("11g", "Very Large Values (near size_t max, no overflow, sorted)");

		const size_t maxValue = static_cast<size_t>(-1);

		RangeList list;
		AddLogged(list, maxValue - 10, maxValue, eBit_0);
		AddLogged(list, 0, 10, eBit_0);

		ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(maxValue - 10, maxValue, eBit_0) });
	}

	{
		TEST_CASE("11h", "Zero Bit (no flag set)");

		RangeList list;
		AddLogged(list, 10, 20, static_cast<eBit>(0)); // adding nothing is ignored
		AddLogged(list, 30, 40, eBit_0);
		RemoveLogged(list, 30, 40, static_cast<eBit>(0)); // removing nothing is a no-op

		ExpectRanges(list, { MakeRange(30, 40, eBit_0) });
	}

	{
		TEST_CASE("11i", "Add Fully Inside Existing Range With Same Bit (no split, no duplicate)");

		RangeList list;
		AddLogged(list, 0, 40, eBit_0);
		AddLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(0, 40, eBit_0) });
	}

	{
		TEST_CASE("11j", "Remove One Bit Across Ranges With Different Bits");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, eBit_1); // [0,10)=eBit_0, [10,20)=eBit_0|eBit_1
		AddLogged(list, 20, 30, eBit_1); // [20,30)=eBit_1
		RemoveLogged(list, 5, 25, eBit_0);

		// [5,10) vanishes, the remaining eBit_1 pieces merge
		ExpectRanges(list, { MakeRange(0, 5, eBit_0), MakeRange(10, 30, eBit_1) });
	}

	{
		TEST_CASE("11k", "Remove Then Re-Add Same Hole (should re-merge)");

		RangeList list;
		AddLogged(list, 0, 30, eBit_0);
		RemoveLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, eBit_0);

		ExpectRanges(list, { MakeRange(0, 30, eBit_0) });
	}

	{
		TEST_CASE("11l", "Remove Then Add Different Bit In The Hole");

		RangeList list;
		AddLogged(list, 0, 30, eBit_0);
		RemoveLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, eBit_1);

		ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(10, 20, eBit_1), MakeRange(20, 30, eBit_0) });
	}

	{
		TEST_CASE("11m", "Remove Middle Range, Neighbors Must Not Merge Across The Gap");

		RangeList list;
		AddLogged(list, 0, 10, eBit_0);
		AddLogged(list, 10, 20, eBit_1);
		AddLogged(list, 20, 30, eBit_0);
		RemoveLogged(list, 10, 20, eBit_1);

		ExpectRanges(list, { MakeRange(0, 10, eBit_0), MakeRange(20, 30, eBit_0) });
	}

	{
		TEST_CASE("11n", "Many Adjacent Ranges Added In Reverse Order (stress)");

		RangeList list;
		TEST_STEP() << "Add 100 ranges [i*10, (i+1)*10) bit=eBit_0, i = 99 down to 0";
		for (int i = 99; i >= 0; --i)
		{
			list.AddRange(MakeRange(i * 10, (i + 1) * 10, eBit_0));
		}

		ExpectRanges(list, { MakeRange(0, 1000, eBit_0) });
	}

	// Multi-bit Range values (several flags in one Range)
	{
		TEST_CASE("12a", "Add Multi-Bit Range On Top Of Single Bit");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		AddLogged(list, 10, 20, Or(eBit_0, eBit_1)); // shares eBit_0, must still add eBit_1

		ExpectRanges(list, { MakeRange(10, 20, Or(eBit_0, eBit_1)) });
	}

	{
		TEST_CASE("12b", "Remove Multi-Bit Range Containing A Bit That Is Not Set");

		RangeList list;
		AddLogged(list, 10, 20, eBit_0);
		RemoveLogged(list, 10, 20, Or(eBit_0, eBit_1)); // eBit_1 was never set, must not become set

		ExpectRanges(list, {});
	}

	{
		TEST_CASE("12c", "Add Multi-Bit Range Across Partial Overlap");

		RangeList list;
		AddLogged(list, 10, 30, eBit_0);
		AddLogged(list, 20, 40, Or(eBit_0, eBit_1));

		ExpectRanges(list, { MakeRange(10, 20, eBit_0), MakeRange(20, 40, Or(eBit_0, eBit_1)) });
	}

	TEST_SUITE_END();
}

int MAIN()
{
	Log::Init(1024, Log::Enum::eMode_Print | Log::Enum::eMode_Save, Log::Enum::eLevel_Type);

	ListTest();
	StaticArrayTest();
	DynamicArrayTest();
	HashSetTest();
	HashMapTest();
	ArenaTest();
	LinearArenaTest();
	TLSFArenaTest();
	VariantTest();
	RangeListTest();

	const int failed = Harness::Summary();

	system("pause");

	return failed == 0 ? 0 : 1;
}
