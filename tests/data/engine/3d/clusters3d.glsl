// The programs that list the lights of the clusters of a view of 3D on a device with compute, in the words that `haylen/3d/lighting3d.glsl` reads, as `LightClusters3D` lists them on the CPU: `clusters3d_count` counts the lights of each cluster and clears the list, `clusters3d_scan` places the list of each cluster after the one before it, and `clusters3d_fill` writes the places of its lights into its list, in the order of the lights. Each light comes as the box of clusters that its sphere reaches, two words: its first and last column and row, a byte each, and its first and last slice, a byte each, with its place in the lights of the view in the upper half. The grid holds 16 columns, 9 rows and 24 slices, which match `kColumns`, `kRows` and `kSlices` of `LightClusters3D`, so 3456 clusters, whose table of two words each takes the first 6912 words.
@block clusters3d_grid
// The count of the boxes in its first number and the words of the list in its second.
layout(binding=0) uniform clusters3d_params {
    ivec4 clusters_counts;
};

layout(binding=0) readonly buffer clusters3d_boxes {
    uint clusters_boxes[];
};

layout(binding=1) buffer clusters3d_words {
    uint clusters_words[];
};

// Whether the box of the light at the place reaches the cluster at the column, the row and the slice.
bool clusters_reaches(int light, int column, int row, int slice) {
    uint across = clusters_boxes[light * 2];
    uint deep = clusters_boxes[light * 2 + 1];
    bool columns = column >= int(across & 0xFFu) && column <= int((across >> 8u) & 0xFFu);
    bool rows = row >= int((across >> 16u) & 0xFFu) && row <= int(across >> 24u);
    bool slices = slice >= int(deep & 0xFFu) && slice <= int((deep >> 8u) & 0xFFu);
    return columns && rows && slices;
}
@end

@cs clusters3d_count_cs
@include_block clusters3d_grid
layout(local_size_x=64) in;

void main() {
    int cell = int(gl_GlobalInvocationID.x);
    if (cell >= 3456) {
        return;
    }

    int column = cell % 16;
    int row = (cell / 16) % 9;
    int slice = cell / 144;
    uint count = 0u;
    for (int light = 0; light < clusters_counts.x; ++light) {
        if (clusters_reaches(light, column, row, slice)) {
            count += 1u;
        }
    }

    clusters_words[cell * 2 + 1] = count;

    // The fill joins the places of two clusters in one word, so every word of the list starts at zero.
    for (int word = cell; word < clusters_counts.y; word += 3456) {
        clusters_words[6912 + word] = 0u;
    }
}
@end

@cs clusters3d_scan_cs
@include_block clusters3d_grid
layout(local_size_x=128) in;

// The lights of the 27 clusters of each invocation, and then the lights of the clusters before them.
shared uint clusters_sums[128];

void main() {
    int invocation = int(gl_LocalInvocationID.x);
    int first = invocation * 27;
    uint sum = 0u;
    for (int cell = first; cell < first + 27; ++cell) {
        sum += clusters_words[cell * 2 + 1];
    }

    clusters_sums[invocation] = sum;
    barrier();

    if (invocation == 0) {
        uint total = 0u;
        for (int index = 0; index < 128; ++index) {
            uint lights = clusters_sums[index];
            clusters_sums[index] = total;
            total += lights;
        }
    }

    barrier();

    uint offset = clusters_sums[invocation];
    for (int cell = first; cell < first + 27; ++cell) {
        clusters_words[cell * 2] = offset;
        offset += clusters_words[cell * 2 + 1];
    }
}
@end

@cs clusters3d_fill_cs
@include_block clusters3d_grid
layout(local_size_x=64) in;

void main() {
    int cell = int(gl_GlobalInvocationID.x);
    if (cell >= 3456) {
        return;
    }

    int column = cell % 16;
    int row = (cell / 16) % 9;
    int slice = cell / 144;
    uint place = clusters_words[cell * 2];
    for (int light = 0; light < clusters_counts.x; ++light) {
        if (clusters_reaches(light, column, row, slice)) {
            uint index = clusters_boxes[light * 2 + 1] >> 16u;
            atomicOr(clusters_words[6912 + int(place / 2u)], index << ((place & 1u) * 16u));
            place += 1u;
        }
    }
}
@end

@program clusters3d_count clusters3d_count_cs
@program clusters3d_scan clusters3d_scan_cs
@program clusters3d_fill clusters3d_fill_cs
