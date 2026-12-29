# Container

A header-only C++17 container and allocator library for data with different sizes and lifetimes.

Provides `DynamicArray`, `StaticArray`, `List`, `HashMap`, `HashSet`, and `Variant` in the `wtr` namespace.

| | |
|---|---|
| **Period** | 2023 – 2026 |
| **Tech** | C++17, CMake |
| **Result** | 1M integer keys (Debug build): 430 ms insert and 216 ms lookup, vs 743 ms and 274 ms for `std::unordered_map`. |
| **Details** | [Portfolio page](https://winteradio.github.io/en/container.html) |

## Design

### Robin Hood Hashing

- Each slot of `HashMap` and `HashSet` stores its PSL, the distance from the home slot
- Insertion swaps with an entry that is closer to its home slot
- Deletion shifts the following entries back, so no tombstones are left
- The table doubles its capacity at a 70% load factor

### Arena

- Each `Allocate` call requests one block with `::operator new`
- Blocks are linked in a page list, so `Deallocate` frees them one by one
- The destructor releases everything that is left
- Containers take the `Allocator` as a template parameter

### LinearArena

- Advances an offset inside pages of 64 KB or more
- `Reset()` reclaims all memory at once, for scratch or per-frame data

### TLSFArena

- Manages byte offsets instead of memory, so it can also divide a GPU heap
- A size-class bitmap finds a free bucket
- Freed neighbors merge back into one block

## Example

```cpp
#include "HashMap.h"
#include "TLSFArena.h"
#include <iostream>
#include <string>

int main()
{
	// Robin Hood hash map
	wtr::HashMap<int, std::string> map;
	map[1] = "Apple";
	map.Emplace(2, "Banana");

	if (map.Find(2) != map.End())
	{
		std::cout << map.At(2) << '\n';
	}

	// Offset-only TLSF suballocator
	wtr::TLSFArena arena;
	arena.Init(1024 * 1024);
	auto a = arena.Allocate(4096);
	arena.Deallocate(a); // Returns the range to the free list.
}
```

## Build

- Requires C++17 and CMake 3.20 or later
- Tested on Windows (MSVC) and Linux (GCC 13, Clang 18)
- The first configure downloads googletest

```sh
git clone https://github.com/Winteradio/Container.git
cd Container
git submodule update --init
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

Container is header-only, as the `INTERFACE` target `ContainerProject`.<br>
Do not use `--recursive`. The build only uses the submodules at the top level.

The tests are in `demofile` and build as `ContainerDemo`.

| Option | Effect |
|---|---|
| `-DCMAKE_BUILD_TYPE=Release` | Release build on Linux |
| `-DCONTAINER_DEMO_FILE=OFF` | Skip the tests and the googletest download |

## Limits

### HashMap · HashSet

- Insertion, deletion, and `Reserve` can move entries, so references and iterators may become invalid

### Arena · LinearArena

- `Allocate` returns `nullptr` when the alignment is not a power of two
- `LinearArena::Deallocate` does nothing. Use `Reset` to reclaim the memory

### TLSFArena

- `Allocate` with an `alignSize` can occasionally return `NULL_INDEX` even though a fitting block exists, because it does not search every free block

## Related

| Repository | Relation |
|---|---|
| [Game-Engine](https://github.com/Winteradio/Game-Engine), [ECS](https://github.com/Winteradio/ECS-with-Scene-and-Node), [MemoryPool](https://github.com/Winteradio/MemoryPool), [Reflection](https://github.com/Winteradio/Reflection) | Use Container |
| [CMake](https://github.com/Winteradio/CMake) | Build setup |
| [Log](https://github.com/Winteradio/Log) | Test output |

## License

MIT
