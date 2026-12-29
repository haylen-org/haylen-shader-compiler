// The subpixel morphological antialiasing of 3D views, which turns the stairs that the edges of one frame show back into the lines they came from, in three passes. The program `smaa3d_edges` marks the edges between each pixel and the pixels before it in its row and in its column, where the brightness changes past a threshold and the change is not much weaker than the strongest change around it, so a strong edge does not mark the weak stairs beside it. The program `smaa3d_weights` follows each edge both ways until it ends, finds at each end whether an edge crosses it toward one side or the other, which tells a stair from a step, and measures how much of the pixel and of its neighbor across the edge the line through the stair covers, keeping the sharp corners of shapes by a share. The program `smaa3d_blend` mixes each pixel with its neighbors across the edges by those shares. Every lookup stays inside its image, and every pass reads whole pixels. Each program also compiles with `stereo`, which draws both eyes of a view of two eyes at once, each in its own layer of the images.
@include haylen/3d/stereo3d.glsl

@fs smaa3d_edges_fs
@include_block haylen_stereo3d
// The settings: the change of brightness under which no edge shows, how many times a change around a pixel may be stronger than its own before its edge goes, and 1 for a view whose light is already compressed, as in a view of 8 bits.
layout(binding=0) uniform smaa3d_edges_params {
    vec4 settings;
};
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

// The brightness of the light of a pixel, compressed as x / (1 + x) under a curve close to that of sRGB, as the eye sees it, so bright light does not hide the edges of dim light.
float brightness(ivec2 pixel) {
    ivec2 last = textureSize(haylen_layer_sampler(light_image, light_sampler), 0).xy - 1;
    vec3 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(clamp(pixel, ivec2(0), last)), 0).rgb;
    float luma = dot(light, vec3(0.299, 0.587, 0.114));
    if (settings.z < 0.5) {
        luma = luma / (1.0 + luma);
    }
    return sqrt(max(luma, 0.0));
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float middle = brightness(pixel);
    vec2 before = vec2(brightness(pixel - ivec2(1, 0)), brightness(pixel - ivec2(0, 1)));
    vec2 change = abs(middle - before);
    vec2 edges = step(settings.x, change);

    // The strongest change around the pixel: toward the pixels after it, and between the pixels before it and the ones before those.
    vec2 after = vec2(brightness(pixel + ivec2(1, 0)), brightness(pixel + ivec2(0, 1)));
    vec2 farther = vec2(brightness(pixel - ivec2(2, 0)), brightness(pixel - ivec2(0, 2)));
    vec2 around = max(abs(middle - after), abs(before - farther));
    float strongest = max(max(change.x, change.y), max(around.x, around.y));
    edges *= step(strongest, settings.y * change);
    frag_color = vec4(edges, 0.0, 0.0);
}
@end

@fs smaa3d_weights_fs
@include_block haylen_stereo3d
// The settings: the most pixels that the search follows an edge each way, the share of the blend that a sharp corner of a shape keeps, and the most pixels that the search follows a run of stairs one pixel long each way, 0 for none.
layout(binding=0) uniform smaa3d_weights_params {
    vec4 settings;
};
@sampler_type edges_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture edges_image;
layout(binding=0) uniform sampler edges_sampler;

out vec4 frag_color;

// The edges of a pixel, between it and the pixel before it in its row in red and in its column in green, and none outside the image.
vec2 edges_at(ivec2 pixel) {
    ivec2 size = textureSize(haylen_layer_sampler(edges_image, edges_sampler), 0).xy;
    bool inside = all(greaterThanEqual(pixel, ivec2(0))) && all(lessThan(pixel, size));
    vec2 edges = texelFetch(haylen_layer_sampler(edges_image, edges_sampler), haylen_layer_texel(clamp(pixel, ivec2(0), size - 1)), 0).rg;
    return inside ? edges : vec2(0.0);
}

// The edge that a search follows, along the rows for the edge between a pixel and the one before it in its column, and the edge that crosses it.
float follows(ivec2 pixel, bool rows) {
    vec2 edges = edges_at(pixel);
    return rows ? edges.g : edges.r;
}

float crosses(ivec2 pixel, bool rows) {
    vec2 edges = edges_at(pixel);
    return rows ? edges.r : edges.g;
}

// The height of the line at an end of an edge, at the boundary before the pixel `boundary`: half a pixel into the side of the pixel when an edge crosses there on that side alone, half a pixel into the side before when it crosses on that side alone, and 0 where nothing or both sides cross.
float end_height(ivec2 boundary, ivec2 across, bool rows) {
    float here = crosses(boundary, rows);
    float there = crosses(boundary - across, rows);
    return (here - there) * 0.5;
}

// Whether the edge that crosses an end goes on past the pixel next to the edge, which makes the end a sharp corner of a shape rather than one stair.
float continues(ivec2 boundary, ivec2 across, float height, bool rows) {
    float onward = height > 0.0 ? crosses(boundary + across, rows) : crosses(boundary - across * 2, rows);
    return height == 0.0 ? 0.0 : onward;
}

// The area under the line through the stair over the stretch of the edge from `start` to `end`, from 0 at the start of the edge to `span` at its end, which falls from `first` at the start to 0 in the middle and rises from there to `second` at the end. The area into the side of the pixel is the first value, and into the side before is the second.
vec2 cover(float start, float end, float span, float first, float second) {
    float middle = span * 0.5;
    float a = min(start, middle);
    float b = min(end, middle);
    float toward_start = (b - a) - (b * b - a * a) / span;
    float c = max(start, middle);
    float d = max(end, middle);
    float toward_end = (d * d - c * c) / span - (d - c);
    float sum_first = first * toward_start;
    float sum_second = second * toward_end;
    return vec2(max(sum_first, 0.0) + max(sum_second, 0.0), max(-sum_first, 0.0) + max(-sum_second, 0.0));
}

// The edges of a place of the frame of a search, whose first axis runs along the edge that the search follows: the side along the frame from the corner `place` toward the next corner, between the pixel at `place` and the one before it across the frame, and the side across the frame from the corner `place`, between the pixel at `place` and the one before it along the frame. A search along the rows takes the image as its frame, and a search along the columns swaps its axes.
float side_along(ivec2 place, bool rows) {
    return follows(rows ? place : place.yx, rows);
}

float side_across(ivec2 place, bool rows) {
    return crosses(rows ? place : place.yx, rows);
}

// The sides that meet the corner `corner` of a run of stairs that goes toward `ahead` along the frame and `rise` across it, after a side along the frame when `along` is true and across it otherwise: the side that turns the way of the run, the side that goes on straight and the side that turns back against it.
vec3 meeting(ivec2 corner, int ahead, int rise, bool along, bool rows) {
    float onward_along = side_along(ivec2(ahead > 0 ? corner.x : corner.x - 1, corner.y), rows);
    float back_along = side_along(ivec2(ahead > 0 ? corner.x - 1 : corner.x, corner.y), rows);
    float onward_across = side_across(ivec2(corner.x, rise > 0 ? corner.y : corner.y - 1), rows);
    float back_across = side_across(ivec2(corner.x, rise > 0 ? corner.y - 1 : corner.y), rows);
    return along ? vec3(onward_across, onward_along, back_across) : vec3(onward_along, onward_across, back_along);
}

// Follows the boundary of the edges from the corner `corner`, which a side along the frame reached, while each corner turns the way of a run of stairs one pixel long, toward `ahead` along the frame and `rise` across it, and nothing else meets the corner, for at most `limit` sides. Returns the corner where the run ends, the sides it followed, and 1 where the boundary goes on straight past that corner for one side and then turns the way of the run again, as a line that leans off the diagonal draws between its runs. A boundary that turns any other way past the straight side is another side of the shape, so the run ends at a sharp corner there.
vec4 follow_run(ivec2 corner, int ahead, int rise, int limit, bool rows) {
    bool along = true;
    int count = 0;
    float straight = 0.0;
    for (int index = 0; index < limit; ++index) {
        vec3 sides = meeting(corner, ahead, rise, along, rows);
        if (sides.x < 0.5 || sides.y > 0.5 || sides.z > 0.5) {
            ivec2 past = corner + (along ? ivec2(ahead, 0) : ivec2(0, rise));
            vec3 next = meeting(past, ahead, rise, along, rows);
            bool leans = sides.y > 0.5 && sides.x < 0.5 && sides.z < 0.5 && next.x > 0.5 && next.y < 0.5 && next.z < 0.5;
            straight = leans ? 1.0 : 0.0;
            break;
        }
        corner += along ? ivec2(0, rise) : ivec2(ahead, 0);
        along = !along;
        count += 1;
    }
    return vec4(vec2(corner), float(count), straight);
}

// The mean of a height clamped to the pixel, from 0 to 1, as the height runs in a straight line from `start` to `end`, through the antiderivative of the clamp.
float clamped_mean(float start, float end) {
    vec2 heights = vec2(start, end);
    vec2 integrals = mix(heights - 0.5, heights * heights * 0.5, step(heights, vec2(1.0)));
    integrals *= step(0.0, heights);
    float rise = end - start;
    return abs(rise) > 0.0001 ? (integrals.y - integrals.x) / rise : clamp((start + end) * 0.5, 0.0, 1.0);
}

// The area of the pixel whose low corner is `low` under the segment from `from` to `to`, over the part of the pixel between their places along the frame.
float area_under(vec2 low, vec2 from, vec2 to) {
    float left = max(low.x, from.x);
    float right = min(low.x + 1.0, to.x);
    float width = right - left;
    float slope = (to.y - from.y) / max(to.x - from.x, 0.0001);
    float start = from.y + slope * (left - from.x) - low.y;
    float end = start + slope * width;
    return width > 0.0 ? clamped_mean(start, end) * width : 0.0;
}

// The point of the middle line of a run of stairs nearest to a corner, where the middle line runs through the middles of the sides along the frame with the slope `rise`.
vec2 onto_middle(vec2 corner, vec2 middle, float rise) {
    float off = corner.y - (middle.y + rise * (corner.x - middle.x));
    return corner + vec2(rise * off, -off) * 0.5;
}

// The shares of the blend across the edge along the frame at `place` when the edge lies on a run of stairs one pixel long, as the edges of a line close to the diagonal draw, in x and y as `weigh` returns them, and 1 in z when it does. The line through the run starts and ends at the corners where the boundary goes on straight, which a line that leans off the diagonal draws between its runs, or at the middle line of the run where it turns or ends, and bends at the middle of the run as the line through a stair does.
vec3 diagonal(ivec2 place, bool rows) {
    int limit = int(settings.z) * 2;
    vec3 found = vec3(0.0);
    for (int way = 0; way < 2; ++way) {
        int rise = way == 0 ? 1 : -1;
        vec4 back = follow_run(place, -1, -rise, limit, rows);
        vec4 front = follow_run(place + ivec2(1, 0), 1, rise, limit, rows);
        if (found.z < 0.5 && back.z + front.z >= 3.0) {
            float slope = float(rise);
            vec2 middle = vec2(place) + vec2(0.5, 0.0);
            vec2 start_foot = onto_middle(back.xy, middle, slope);
            vec2 end_foot = onto_middle(front.xy, middle, slope);
            vec2 start = back.w > 0.5 ? back.xy : start_foot;
            vec2 end = front.w > 0.5 ? front.xy : end_foot;
            vec2 bend = (start_foot + end_foot) * 0.5;

            // The pixel after the edge lies above the boundary and takes the area under the line, and the pixel before it lies below and takes the area above, each over the part of it that the run spans.
            vec2 low = vec2(place);
            vec2 below = low - vec2(0.0, 1.0);
            float under = area_under(low, start, bend) + area_under(low, bend, end);
            float spanned = clamp(min(low.x + 1.0, end.x) - max(low.x, start.x), 0.0, 1.0);
            float over = spanned - area_under(below, start, bend) - area_under(below, bend, end);
            found = vec3(under, over, 1.0);
        }
    }
    return found;
}

// The shares of the blend across the edge between a pixel and the one before it across the edge: of the pixel toward that one, and of that one toward the pixel.
vec2 weigh(ivec2 pixel, bool rows) {
    ivec2 along = rows ? ivec2(1, 0) : ivec2(0, 1);
    ivec2 across = rows ? ivec2(0, 1) : ivec2(1, 0);
    int steps = int(settings.x);

    // The search ends where the edge ends or where an edge crosses it.
    int before = 0;
    for (int count = 1; count <= steps; ++count) {
        ivec2 next = pixel - along * count;
        bool crossed = crosses(next + along, rows) + crosses(next + along - across, rows) > 0.0;
        if (follows(next, rows) < 0.5 || crossed) {
            break;
        }
        before = count;
    }
    int after = 0;
    for (int count = 1; count <= steps; ++count) {
        ivec2 next = pixel + along * count;
        bool crossed = crosses(next, rows) + crosses(next - across, rows) > 0.0;
        if (follows(next, rows) < 0.5 || crossed) {
            break;
        }
        after = count;
    }

    ivec2 start = pixel - along * before;
    ivec2 end = pixel + along * (after + 1);
    float first = end_height(start, across, rows);
    float second = end_height(end, across, rows);
    float span = float(before + after + 1);
    vec2 shares = cover(float(before), float(before + 1), span, first, second);

    // The nearer end with a crossing edge decides whether the line rounds a sharp corner, both ends where they lie as near.
    float near_start = before <= after && first != 0.0 ? 1.0 : 0.0;
    float near_end = after <= before && second != 0.0 ? 1.0 : 0.0;
    float corners = near_start * continues(start, across, first, rows) + near_end * continues(end, across, second, rows);
    float kept = mix(1.0, settings.y, corners / max(near_start + near_end, 1.0));
    return shares * kept;
}

// The shares of an edge on a run of stairs one pixel long come from the line through the run, and those of any other edge from the search along it.
vec2 shares_of(ivec2 pixel, bool rows) {
    ivec2 place = rows ? pixel : pixel.yx;
    vec3 run = diagonal(place, rows);
    return run.z > 0.5 ? run.xy : weigh(pixel, rows);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec2 edges = edges_at(pixel);
    vec2 rows = edges.g > 0.5 ? shares_of(pixel, true) : vec2(0.0);
    vec2 columns = edges.r > 0.5 ? shares_of(pixel, false) : vec2(0.0);
    frag_color = vec4(rows, columns);
}
@end

@fs smaa3d_blend_fs
@include_block haylen_stereo3d
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
@sampler_type weights_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture weights_image;
layout(binding=1) uniform sampler weights_sampler;

out vec4 frag_color;

vec4 light_at(ivec2 pixel) {
    ivec2 last = textureSize(haylen_layer_sampler(light_image, light_sampler), 0).xy - 1;
    return texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(clamp(pixel, ivec2(0), last)), 0);
}

vec4 weights_at(ivec2 pixel) {
    ivec2 last = textureSize(haylen_layer_sampler(weights_image, weights_sampler), 0).xy - 1;
    return texelFetch(haylen_layer_sampler(weights_image, weights_sampler), haylen_layer_texel(clamp(pixel, ivec2(0), last)), 0);
}

void main() {
    // The shares of the pixel toward the pixels before and after it in its column and in its row, from its own weights and from those of the pixels after it. A pixel past the last row or column reads the weights of the last, whose edges toward the pixel before give it nothing.
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(haylen_layer_sampler(weights_image, weights_sampler), 0).xy - 1;
    vec4 own = weights_at(pixel);
    float down = pixel.y < last.y ? weights_at(pixel + ivec2(0, 1)).g : 0.0;
    float right = pixel.x < last.x ? weights_at(pixel + ivec2(1, 0)).a : 0.0;
    vec2 column = vec2(own.r, down);
    vec2 row = vec2(own.b, right);
    vec4 light = light_at(pixel);

    // The pixel blends along the axis whose edges move it most.
    bool by_column = max(column.x, column.y) >= max(row.x, row.y);
    vec2 shares = by_column ? column : row;
    ivec2 offset = by_column ? ivec2(0, 1) : ivec2(1, 0);
    vec4 blended = light * (1.0 - shares.x - shares.y) + light_at(pixel - offset) * shares.x + light_at(pixel + offset) * shares.y;
    frag_color = shares.x + shares.y > 0.0 ? blended : light;
}
@end

@program smaa3d_edges stereo3d_vs smaa3d_edges_fs
@program smaa3d_weights stereo3d_vs smaa3d_weights_fs
@program smaa3d_blend stereo3d_vs smaa3d_blend_fs
@variants smaa3d_edges [stereo]
@variants smaa3d_weights [stereo]
@variants smaa3d_blend [stereo]
