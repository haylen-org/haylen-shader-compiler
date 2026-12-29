// The algorithms over the numbers of storage buffers that `graphics::GpuAlgorithms` runs: sums of prefixes, reductions, compactions, histograms and sorts. Every buffer holds words of 32 bits, whose type the block names, and one workgroup works on a block of 1024 of them unless its program says otherwise.
@block algorithms_params
// The count of the numbers, the blocks that hold them, and two numbers that each program explains. The type of the numbers, the operation, the word that stands for no numbers, and a switch of the program. The range of a histogram with the bins for each unit of it.
layout(binding=0) uniform algorithms_run {
    ivec4 run_counts;
    ivec4 run_modes;
    vec4 run_range;
};

const int kFloat = 2;
const int kDescending = 4;

// The type is 0 for integers without a sign, 1 for integers with one and 2 for floats, and 4 more turn the order around.
bool holdsFloats() {
    return (run_modes.x & kFloat) != 0;
}
@end

@block algorithms_order
// The key of a word, whose order as an integer without a sign is the order of the numbers.
uint orderKey(uint word) {
    uint key = word;
    if ((run_modes.x & 3) != 0) {
        key = holdsFloats() && (word >> 31u) != 0u ? ~word : word ^ 0x80000000u;
    }

    return (run_modes.x & kDescending) != 0 ? ~key : key;
}

// The word of a key.
uint readKey(uint key) {
    uint word = (run_modes.x & kDescending) != 0 ? ~key : key;
    if ((run_modes.x & 3) == 0) {
        return word;
    }

    return holdsFloats() && (word >> 31u) == 0u ? ~word : word ^ 0x80000000u;
}
@end

@block algorithms_sum
uint addWords(uint left, uint right) {
    return holdsFloats() ? floatBitsToUint(uintBitsToFloat(left) + uintBitsToFloat(right)) : left + right;
}
@end

// Writes one word into every number, the third word of the modes.
@cs algorithms_fill_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) buffer algorithms_target {
    uint run_target[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        run_target[index] = uint(run_modes.z);
    }
}
@end

// Copies the numbers, or writes 1 for each one that is not zero and 0 for the others when the switch is on, as a compaction counts them.
@cs algorithms_copy_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) buffer algorithms_target {
    uint run_target[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        uint word = run_source[index];
        run_target[index] = run_modes.w == 0 ? word : uint(word != 0u);
    }
}
@end

// Reduces each block to one number with the operation, 0 for the sum, 1 for the minimum and 2 for the maximum, and writes it from the place that the third count names. No numbers reduce to the third word of the modes.
@cs algorithms_reduce_cs
@include_block algorithms_params
@include_block algorithms_order
@include_block algorithms_sum
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) buffer algorithms_target {
    uint run_target[];
};

shared uint run_parts[128];

uint foldWords(uint left, uint right) {
    if (run_modes.y == 0) {
        return addWords(left, right);
    }

    uint first = orderKey(left);
    uint second = orderKey(right);
    return readKey(run_modes.y == 1 ? min(first, second) : max(first, second));
}

void main() {
    int group = int(gl_WorkGroupID.x);
    int invocation = int(gl_LocalInvocationID.x);
    int first = group * 1024 + invocation * 8;
    uint part = uint(run_modes.z);
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        part = foldWords(part, run_source[index]);
    }

    run_parts[invocation] = part;
    barrier();
    if (invocation == 0) {
        uint result = uint(run_modes.z);
        for (int index = 0; index < 128; ++index) {
            result = foldWords(result, run_parts[index]);
        }

        run_target[run_counts.z + group] = result;
    }
}
@end

// Writes the sum before each number of a block in its place, or the sum up to it when the switch is on. Each block starts from the sum of the blocks before it, which the sums hold, and the only block of a buffer from 0 when the third count is 0.
@cs algorithms_scan_cs
@include_block algorithms_params
@include_block algorithms_sum
layout(local_size_x=128) in;

layout(binding=0) buffer algorithms_target {
    uint run_target[];
};

layout(binding=1) readonly buffer algorithms_sums {
    uint run_sums[];
};

shared uint run_parts[128];

void main() {
    int group = int(gl_WorkGroupID.x);
    int invocation = int(gl_LocalInvocationID.x);
    int first = group * 1024 + invocation * 8;
    int end = min(first + 8, run_counts.x);
    uint part = 0u;
    for (int index = first; index < end; ++index) {
        part = addWords(part, run_target[index]);
    }

    run_parts[invocation] = part;
    barrier();
    if (invocation == 0) {
        uint total = run_counts.z != 0 ? run_sums[group] : 0u;
        for (int index = 0; index < 128; ++index) {
            uint own = run_parts[index];
            run_parts[index] = total;
            total = addWords(total, own);
        }
    }

    barrier();
    uint before = run_parts[invocation];
    for (int index = first; index < end; ++index) {
        uint after = addWords(before, run_target[index]);
        run_target[index] = run_modes.w != 0 ? after : before;
        before = after;
    }
}
@end

// Moves the numbers whose flag is not zero to the places that the sum of the flags before them gives, or their indices when the switch is on.
@cs algorithms_compact_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_flags {
    uint run_flags[];
};

layout(binding=1) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=2) readonly buffer algorithms_sums {
    uint run_sums[];
};

layout(binding=3) buffer algorithms_target {
    uint run_target[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        if (run_flags[index] != 0u) {
            run_target[run_sums[index]] = run_modes.w != 0 ? uint(index) : run_source[index];
        }
    }
}
@end

// Counts the numbers of each bin of the range, whose last bin holds the end of the range too, and leaves out the numbers beyond it. The third count is the count of the bins.
@cs algorithms_histogram_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) buffer algorithms_target {
    uint run_target[];
};

float readNumber(uint word) {
    if (holdsFloats()) {
        return uintBitsToFloat(word);
    }

    return run_modes.x == 1 ? float(int(word)) : float(word);
}

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        float number = readNumber(run_source[index]);
        if (number >= run_range.x && number <= run_range.y) {
            int bin = clamp(int((number - run_range.x) * run_range.z), 0, run_counts.z - 1);
            atomicAdd(run_target[bin], 1u);
        }
    }
}
@end

// Counts the digits of the keys of each block into a table, digit by digit. The third count is the lowest bit of the digit, which takes four bits.
@cs algorithms_digits_cs
@include_block algorithms_params
@include_block algorithms_order
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) buffer algorithms_target {
    uint run_target[];
};

shared uint run_digits[16];

void main() {
    int block = int(gl_WorkGroupID.x);
    int invocation = int(gl_LocalInvocationID.x);
    int first = block * 1024 + invocation * 8;
    if (invocation < 16) {
        run_digits[invocation] = 0u;
    }

    barrier();
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        uint digit = (orderKey(run_source[index]) >> uint(run_counts.z)) & 15u;
        atomicAdd(run_digits[digit], 1u);
    }

    barrier();
    if (invocation < 16) {
        run_target[invocation * run_counts.y + block] = run_digits[invocation];
    }
}
@end

// Moves the keys and values of each block to the places that the table gives their digits, in their order.
@cs algorithms_scatter_cs
@include_block algorithms_params
@include_block algorithms_order
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) readonly buffer algorithms_values {
    uint run_values[];
};

layout(binding=2) readonly buffer algorithms_sums {
    uint run_sums[];
};

layout(binding=3) buffer algorithms_target {
    uint run_target[];
};

layout(binding=4) buffer algorithms_moved {
    uint run_moved[];
};

// The counts of the sixteen digits of the eight keys of each invocation, two digits in each word.
shared uint run_counted[1024];

uint readDigit(uint word) {
    return (orderKey(word) >> uint(run_counts.z)) & 15u;
}

void main() {
    int block = int(gl_WorkGroupID.x);
    int invocation = int(gl_LocalInvocationID.x);
    int first = block * 1024 + invocation * 8;
    int end = min(first + 8, run_counts.x);
    uint own[8];
    for (int word = 0; word < 8; ++word) {
        own[word] = 0u;
    }

    for (int index = first; index < end; ++index) {
        uint digit = readDigit(run_source[index]);
        own[digit >> 1u] += 1u << ((digit & 1u) * 16u);
    }

    for (int word = 0; word < 8; ++word) {
        run_counted[word * 128 + invocation] = own[word];
    }

    // The first eight invocations turn the counts of two digits each into the counts of the invocations before.
    barrier();
    if (invocation < 8) {
        uint total = 0u;
        for (int index = invocation * 128; index < invocation * 128 + 128; ++index) {
            uint counted = run_counted[index];
            run_counted[index] = total;
            total += counted;
        }
    }

    barrier();
    for (int word = 0; word < 8; ++word) {
        own[word] = run_counted[word * 128 + invocation];
    }

    for (int index = first; index < end; ++index) {
        uint key = run_source[index];
        uint digit = readDigit(key);
        uint shift = (digit & 1u) * 16u;
        uint before = (own[digit >> 1u] >> shift) & 65535u;
        own[digit >> 1u] += 1u << shift;
        uint place = run_sums[int(digit) * run_counts.y + block] + before;
        run_target[place] = key;
        run_moved[place] = run_values[index];
    }
}
@end

// Sorts each block of 256 keys with their values by comparisons, or ends the merge of a bitonic sort inside each block when the switch is on. A place past the last key holds the last key of the order, which no comparison moves.
@cs algorithms_bitonic_block_cs
@include_block algorithms_params
@include_block algorithms_order
layout(local_size_x=128) in;

layout(binding=0) buffer algorithms_target {
    uint run_target[];
};

layout(binding=1) buffer algorithms_moved {
    uint run_moved[];
};

shared uint run_keys[256];
shared uint run_carried[256];

// Compares the pair of the invocation over a distance, from both ends of the merged halves toward their middle when it is mirrored.
void compareShared(int pair, int distance, bool mirrored) {
    int base = pair / distance * distance * 2;
    int offset = pair % distance;
    int low = base + offset;
    int high = mirrored ? base + distance * 2 - 1 - offset : low + distance;
    if (run_keys[low] > run_keys[high]) {
        uint key = run_keys[low];
        run_keys[low] = run_keys[high];
        run_keys[high] = key;
        uint carried = run_carried[low];
        run_carried[low] = run_carried[high];
        run_carried[high] = carried;
    }
}

void main() {
    int invocation = int(gl_LocalInvocationID.x);
    int first = int(gl_WorkGroupID.x) * 256;
    for (int place = invocation; place < 256; place += 128) {
        bool holds = first + place < run_counts.x;
        run_keys[place] = holds ? orderKey(run_target[first + place]) : 0xffffffffu;
        run_carried[place] = holds ? run_moved[first + place] : 0u;
    }

    for (int reach = run_modes.w != 0 ? 128 : 1; reach <= 128; reach *= 2) {
        barrier();
        compareShared(invocation, reach, run_modes.w == 0);
        for (int distance = reach / 2; distance > 0; distance /= 2) {
            barrier();
            compareShared(invocation, distance, false);
        }
    }

    barrier();
    for (int place = invocation; place < 256; place += 128) {
        if (first + place < run_counts.x) {
            run_target[first + place] = readKey(run_keys[place]);
            run_moved[first + place] = run_carried[place];
        }
    }
}
@end

// Compares 1024 pairs of keys that lie the third count apart, mirrored around the middle of the merged halves when the switch is on, and leaves out the pairs that reach past the last key.
@cs algorithms_bitonic_step_cs
@include_block algorithms_params
@include_block algorithms_order
layout(local_size_x=128) in;

layout(binding=0) buffer algorithms_target {
    uint run_target[];
};

layout(binding=1) buffer algorithms_moved {
    uint run_moved[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    int distance = run_counts.z;
    for (int pair = first; pair < first + 8; ++pair) {
        int base = pair / distance * distance * 2;
        int offset = pair % distance;
        int low = base + offset;
        int high = run_modes.w != 0 ? base + distance * 2 - 1 - offset : low + distance;
        if (high < run_counts.x) {
            uint left = run_target[low];
            uint right = run_target[high];
            if (orderKey(left) > orderKey(right)) {
                run_target[low] = right;
                run_target[high] = left;
                uint carried = run_moved[low];
                run_moved[low] = run_moved[high];
                run_moved[high] = carried;
            }
        }
    }
}
@end

// Counts each key one place after its own, so the sums before them leave the start of a key one place after it, which its keys then move to its end, where the next key starts. The third count is the count of the keys, and a key past the last one counts as the last.
@cs algorithms_tally_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) buffer algorithms_target {
    uint run_target[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        uint key = min(run_source[index], uint(run_counts.z - 1));
        atomicAdd(run_target[key + 1u], 1u);
    }
}
@end

// Moves each key with its value to the next free place of the key.
@cs algorithms_place_cs
@include_block algorithms_params
layout(local_size_x=128) in;

layout(binding=0) readonly buffer algorithms_source {
    uint run_source[];
};

layout(binding=1) readonly buffer algorithms_values {
    uint run_values[];
};

layout(binding=2) buffer algorithms_starts {
    uint run_starts[];
};

layout(binding=3) buffer algorithms_target {
    uint run_target[];
};

layout(binding=4) buffer algorithms_moved {
    uint run_moved[];
};

void main() {
    int first = int(gl_WorkGroupID.x) * 1024 + int(gl_LocalInvocationID.x) * 8;
    for (int index = first; index < min(first + 8, run_counts.x); ++index) {
        uint key = run_source[index];
        uint place = atomicAdd(run_starts[min(key, uint(run_counts.z - 1)) + 1u], 1u);
        run_target[place] = key;
        run_moved[place] = run_values[index];
    }
}
@end

@program algorithms_fill algorithms_fill_cs
@program algorithms_copy algorithms_copy_cs
@program algorithms_reduce algorithms_reduce_cs
@program algorithms_scan algorithms_scan_cs
@program algorithms_compact algorithms_compact_cs
@program algorithms_histogram algorithms_histogram_cs
@program algorithms_digits algorithms_digits_cs
@program algorithms_scatter algorithms_scatter_cs
@program algorithms_bitonic_block algorithms_bitonic_block_cs
@program algorithms_bitonic_step algorithms_bitonic_step_cs
@program algorithms_tally algorithms_tally_cs
@program algorithms_place algorithms_place_cs
