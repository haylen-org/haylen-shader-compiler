#include "LayoutPool.hpp"

#include <algorithm>
#include <functional>
#include <string_view>
#include <utility>

#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

// The bytes of a reflection in a package hold everything it says, so they tell two reflections apart, and each thread writes them and takes their hash before it waits for the others.
std::shared_ptr<const Package::Layout> LayoutPool::add(Package::Layout layout) {
    std::vector<std::uint8_t> bytes = PackageWriter::describeLayout(layout);
    const std::size_t hash = std::hash<std::string_view>{}({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    const std::scoped_lock lock(mutex);
    const auto [first, last] = layouts.equal_range(hash);
    const auto found = std::find_if(first, last, [&bytes](const auto& entry) { return entry.second.bytes == bytes; });
    if (found != last) {
        return found->second.layout;
    }
    auto kept = std::make_shared<const Package::Layout>(std::move(layout));
    layouts.emplace(hash, Entry{.bytes = std::move(bytes), .layout = kept});
    return kept;
}

} // namespace haylen::shaderc
