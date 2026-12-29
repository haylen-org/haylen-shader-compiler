#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Translates each distinct stage of a compilation once for each target, since most variants of a source share their stages, such as the vertex stage of the variants that differ only in what their fragment stage reads. A stage is distinct by its code in the `StagePool`, its requirements, the version of the language of its program and the parts of the code of its program that `Translation::view` keeps. The thread that adds a stage first translates it, and the threads that add the same stage later take its number and go on without waiting, so the variants take their translations once every target translated.
class TranslationPool {
  public:
    // The translation of a stage for one target: its function, whose source is the number of its code in the `SourcePool` of the compilation, or the errors of the target.
    struct Result {
        Package::Function function;
        std::vector<Diagnostic> errors;
    };

    // A stage of a program: its place in the stages of the source, its number in the `StagePool` of the compilation and the bits of its requirements in the variant, which choose the options of the translators.
    struct Stage {
        std::size_t place = 0;
        std::size_t number = 0;
        unsigned requirements = 0;

        friend bool operator==(const Stage&, const Stage&) = default;
    };

    // Returns the number of the translation of the stage, and the result that the caller fills with its translation when no thread added that stage before, or null. The result stays in place while other threads add stages, so the caller fills it without waiting for them.
    [[nodiscard]] std::pair<std::size_t, Result*> add(const Stage& stage, std::uint32_t version, const Package::Code& view);

    // A translation, once every thread that adds stages finished.
    [[nodiscard]] const Result& get(std::size_t number) const;

  private:
    static constexpr std::uint64_t kHashOffset = 14695981039346656037ULL;
    static constexpr std::uint64_t kHashPrime = 1099511628211ULL;

    struct Key {
        Stage stage;
        std::uint32_t version = 0;
        Package::Code view;
    };

    std::mutex mutex;
    std::deque<Key> keys;
    std::multimap<std::size_t, std::size_t> numbers;
    std::deque<Result> results;

    [[nodiscard]] static std::size_t hash(const Stage& stage, std::uint32_t version, Package::Target target);
};

} // namespace haylen::shaderc
