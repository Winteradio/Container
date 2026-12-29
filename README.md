# Container

A header-only C++17 container and allocator library for data with different sizes and lifetimes. It provides `DynamicArray`, `StaticArray`, `List`, `HashMap`, `HashSet`, and `Variant` in the `wtr` namespace.

| | |
|---|---|
| **Period** | 2023 – 2026 |
| **Tech** | C++17, CMake |
| **Result** | 1M integer keys (Debug build): 430 ms insert and 216 ms lookup, vs 743 ms and 274 ms for `std::unordered_map`. |
| **Details** | [Portfolio page](https://winteradio.github.io/en/container.html) |

## Design

- **Robin Hood hashing.** Each slot in `HashMap` and `HashSet` stores its probe sequence length (PSL, the distance from its home slot), and the table doubles at 70% load. Insertion swaps with an entry closer to its home slot, and deletion shifts following entries back so no tombstones are left.
- **Arena.** Each `Allocate` call requests a heap block with `::operator new` and links it into a page list so `Deallocate` frees pointers individually and destruction releases the rest. Containers take `Allocator` as a template parameter to swap strategies.
- **LinearArena.** It bumps an offset inside 64 KB (or larger) pages and reclaims all memory at once with `Reset()`. That avoids per-object deallocation for scratch or frame-scoped data.
- **TLSFArena.** It manages byte offsets rather than memory, so the same Two-Level Segregated Fit allocator can divide a GPU heap. A size-class bitmap finds a free bucket, and freed neighbors merge back together.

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
	arena.Free(a); // Returns the range to the free list.
}
```

## Build

Tested on Windows with MSVC in Release mode. Requires C++17 and CMake 3.20 or later.

```powershell
git clone --recursive https://github.com/Winteradio/Container.git
cd Container
cmake -S . -B build
cmake --build build --config Release
```

Container is header-only (`INTERFACE` target `ContainerProject`). The demo builds by default at `build/Release/ContainerDemo.exe`; pass `-DCONTAINER_DEMO_FILE=OFF` to skip it.

## Limits

- `TLSFArena::Allocate` with an `alignSize` can occasionally return `NULL_INDEX` even though a fitting block exists, because it does not search every free block.
- References and iterators into `HashMap` can become invalid after any insertion or deletion, because entries move between slots.
- `LinearArena::Deallocate` does nothing. The memory is released all at once by `Reset`.
- `Arena` and `LinearArena` return `nullptr` for an alignment of 0 or above the default `operator new` alignment (16 bytes on MSVC x64).

## Related

Used by [Game-Engine](https://github.com/Winteradio/Game-Engine), [ECS-with-Scene-and-Node](https://github.com/Winteradio/ECS-with-Scene-and-Node), [MemoryPool](https://github.com/Winteradio/MemoryPool), and [Reflection](https://github.com/Winteradio/Reflection).

Uses [CMake](https://github.com/Winteradio/CMake) for build setup and [Log](https://github.com/Winteradio/Log) for the demo executable.

## License

MIT
