// The threshold of hashed alpha, which a program pastes into its fragment stage with `@include_block haylen_alpha3d`. A surface draws a point where its alpha reaches the threshold, a noise from 0 to 1, so the share of the points that draw follows the alpha. Without a turn of the noise, the noise stays on the point of the surface it takes, so the pattern moves with the surface and keeps its grain about one pixel wide at every distance. With a turn from 0 to 1, which a view whose antialiasing gathers frames changes every frame, the noise spreads evenly over the pixels of the screen, so every few pixels around a pixel hold about the share of the alpha in every frame and the frames average into the alpha.
@block haylen_alpha3d
// A number from 0 to 1 for each cell of a grid in space, without a pattern that the eye picks up.
float haylen_hash_cell(vec3 cell) {
    uvec3 value = uvec3(ivec3(floor(cell))) * 1664525u + 1013904223u;
    value.x += value.y * value.z;
    value.y += value.z * value.x;
    value.z += value.x * value.y;
    value ^= value >> 16u;
    value.x += value.y * value.z;
    return float(value.x >> 8u) * (1.0 / 16777216.0);
}

// The noise of a pixel from 0 to 1, which spreads evenly over every few pixels around it.
float haylen_screen_noise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(floor(pixel), vec2(0.06711056, 0.00583715))));
}

// Whether a surface leaves a pixel out while its instance changes its level of detail. The level that comes draws where the noise is below its share, and the level that leaves, whose share is below 0, draws every other pixel. A share of 0 leaves out none.
bool haylen_fade_leaves_out(vec2 pixel, float share, float turn) {
    float noise = fract(haylen_screen_noise(pixel) + max(turn, 0.0));
    return share > 0.0 ? noise >= share : noise < -share;
}

// The threshold at a point of the surface, in the space of its mesh, and at a pixel counted from the top of the image, for a turn of the noise below 0 for noise that stays on the surface, or from 0 to 1 for noise of the screen turned by that much. The grid of the noise of the surface takes the two sizes of a power of 2 around one pixel and blends them, and the blend keeps the thresholds spread evenly from 0 to 1.
float haylen_hashed_alpha_threshold(vec3 point, vec2 pixel, float turn) {
    if (turn >= 0.0) {
        return clamp(fract(haylen_screen_noise(pixel) + turn), 1e-6, 1.0);
    }

    float footprint = max(length(dFdx(point)), length(dFdy(point)));
    float level = log2(1.0 / max(footprint, 1e-8));
    float fine = exp2(floor(level));
    float coarse = exp2(ceil(level));
    float blend = fract(level);
    float x = mix(haylen_hash_cell(point * fine), haylen_hash_cell(point * coarse), blend);
    float a = min(blend, 1.0 - blend);
    float spread = max(2.0 * a * (1.0 - a), 1e-6);
    float low = x * x / spread;
    float middle = (x - 0.5 * a) / max(1.0 - a, 1e-6);
    float high = 1.0 - (1.0 - x) * (1.0 - x) / spread;
    float threshold = x < 1.0 - a ? (x < a ? low : middle) : high;
    return clamp(threshold, 1e-6, 1.0);
}
@end
