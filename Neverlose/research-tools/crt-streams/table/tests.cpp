#include "table.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace descriptor_table;

void require(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

Record read_slot(const Table& table, Word index) {
    const auto* slot = table.lookup(index);
    require(slot != nullptr, "Expected an allocated slot");
    return *slot;
}

void growth_and_retry() {
    Table table;
    for (Word index : {8192u, 8193u, 0x80000000u, 0xffffffffu}) {
        require(table.ensure(index) == 9 && table.error == 9, "Invalid descriptor accepted");
    }
    require(table.counts.invalid == 4 && table.counts.entered == 0 && table.counts.requests == 0,
            "An invalid index must fail before locking or allocation");

    table.remaining_pages = 2;
    require(table.ensure(128) == 12 && table.error == 12, "Expected failure on page three");
    require(table.capacity() == 128 && table.counts.requests == 3, "Lost partially allocated pages");
    require(read_slot(table, 127) == Record{} && !table.lookup(128), "Wrong end of partial table");
    require(table.ensure(64) == 0 && table.counts.requests == 3, "Allocated an existing page again");
    table.remaining_pages = 1;
    require(table.ensure(128) == 0 && table.capacity() == 192, "Retry failed to extend the table");
    require(table.counts.requests == 4 && table.error == 12, "Retry lost the previous error or pages");
    require(table.counts.entered == 3 && table.counts.left == 3, "Unbalanced capacity locks");

    table.shutdown();
    require(table.capacity() == 192 && !table.lookup(0) && !table.lookup(191),
            "Stale slots at shutdown");
    table.shutdown();
    require(table.counts.released == 3, "Each page must be released once");
}

void sparse_shutdown() {
    Directory pages{};
    for (Word i : {0u, 1u, 7u, 63u, 64u, 127u}) {
        pages[i] = std::make_unique<Page>();
    }
    require(release_pages(pages) == 6, "Shutdown skipped an occupied page beyond a gap");
    for (const auto& page : pages) {
        require(!page, "Shutdown left an occupied directory entry");
    }
    require(release_pages(pages) == 0, "Empty shutdown released a page");
}

void startup_boundaries() {
    struct Case {
        Word count;
        Word budget;
        Word capacity;
        Word error;
    };
    constexpr Case cases[] = {
        {0, 0, 0, 12},     {0, 1, 64, 0},        {1, 1, 64, 0},      {63, 1, 64, 0},
        {64, 1, 64, 12},   {64, 2, 128, 0},      {127, 2, 128, 0},   {128, 3, 192, 0},
        {129, 2, 128, 12}, {8191, 128, 8192, 0}, {8192, 128, 64, 9}, {8193, 128, 64, 9},
    };
    for (const auto& test : cases) {
        std::vector<Inherited> files;
        for (Word i = 0; i < test.count; ++i) {
            files.push_back({1, 100 + i, 1});
        }
        Table table;
        table.remaining_pages = test.budget;
        Startup input;
        input.inherited = files;
        require(table.start(input) == (test.capacity != 0), "Only first page failure stops startup");
        require(table.capacity() == test.capacity && table.error == test.error, "Unexpected growth");
        const Word locks = test.capacity == 0 || test.error == 9 ? 2 : 3;
        require(table.counts.entered == locks && table.counts.left == locks,
                "Unexpected startup locks");
        const auto imported = std::min(test.count, test.capacity);
        require(table.counts.inherited_queries == imported, "Queried a file beyond usable capacity");
        for (Word i = 0; i < imported; ++i) {
            const Byte flags = i < 3 ? 0x81 : 0x01;
            require(read_slot(table, i) == Record{100 + i, flags}, "Unexpected imported descriptor");
        }
        require(!table.lookup(test.capacity), "Published too many slots");
        if (test.capacity == 0) {
            require(table.counts.standard_calls == 0, "Standard handles queried after startup failed");
        }
        table.shutdown();
        require(table.counts.released == test.capacity / page_size, "Wrong number of pages released");
    }
}

void inherited_flags() {
    // Keep the first three slots separate because standard setup adds the text bit there.
    struct Case {
        Word handle;
        Word kind;
        Word queries;
        Word required_flags; // Zero rejects every flag byte.
    };
    constexpr Case cases[] = {
        {invalid_handle, 1, 0, 0}, {no_console, 2, 0, 0}, {0, 1, 64, 1}, {17, 0, 64, 9}, {18, 3, 64, 1},
        {19, 0x100, 64, 1},
    };
    for (const auto& test : cases) {
        std::vector<Inherited> files(3);
        for (Word flags = 0; flags < 256; ++flags) {
            files.push_back({static_cast<Byte>(flags), test.handle, test.kind});
        }
        Table table;
        Startup input;
        input.inherited = files;
        require(table.start(input), "Flag fixture failed to initialize");
        require(table.counts.inherited_queries == test.queries, "Wrong number of file type queries");
        for (Word flags = 0; flags < 256; ++flags) {
            const Record slot = read_slot(table, 3 + flags);
            const bool keep =
                test.required_flags != 0 && (flags & test.required_flags) == test.required_flags;
            const Record expected = keep ? Record{test.handle, static_cast<Byte>(flags)} : Record{};
            require(slot == expected, "Wrong inherited handle or flags");
        }
    }
}

void standard_handles() {
    Table table;
    Startup input;
    input.standard = {{{20, 0x100}, {21, 0x8002}, {22, 0x80000003u}}};
    require(table.start(input), "Startup without inherited files failed");
    require(table.counts.entered == 2 && table.counts.left == 2, "Absent block caused extra growth");
    require(read_slot(table, 0) == Record{20, 0x81}, "Nonzero type with low byte zero was rejected");
    require(read_slot(table, 1) == Record{21, 0xc1}, "Character device classification failed");
    require(read_slot(table, 2) == Record{22, 0x89}, "Pipe classification failed");

    const Inherited files[] = {{9, 0, 0}, {1, 32, 0}, {1, no_console, 1}};
    input.inherited = files;
    input.standard = {{{40, 1}, {0, 2}, {no_console, 1}}};
    input.mounted = true;
    Table mixed;
    require(mixed.start(input), "Mixed standard handles failed");
    require(read_slot(mixed, 0) == Record{0, 0x89}, "Inherited zero handle should survive");
    require(read_slot(mixed, 1) == Record{no_console, 0xc1}, "Fallback accepted a zero handle");
    require(read_slot(mixed, 2) == Record{no_console, 0x81}, "Fallback skipped type query for -2");
    require(mixed.counts.standard_calls == 2 && mixed.counts.standard_queries == 1,
            "Wrong fallback calls");
    require(mixed.streams == std::array<Word, 3>{0, no_console, 2}, "Updated the wrong stream");

    for (bool mounted : {false, true}) {
        Table missing;
        Startup absent;
        absent.mounted = mounted;
        absent.standard = {{{invalid_handle, 2}, {0, 1}, {41, 0}}};
        require(missing.start(absent), "Missing standard handles stopped startup");
        require(missing.counts.standard_queries == 1, "Queried a missing standard handle");
        for (Word i = 0; i < 3; ++i) {
            require(read_slot(missing, i) == Record{no_console, 0xc1}, "Wrong missing handle state");
            require(missing.streams[i] == (mounted ? no_console : i), "Unexpected stream write");
        }
    }
}

} // namespace

int main() {
    try {
        growth_and_retry();
        startup_boundaries();
        sparse_shutdown();
        inherited_flags();
        standard_handles();
        std::cout << "Descriptor table growth, startup and shutdown passed\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
