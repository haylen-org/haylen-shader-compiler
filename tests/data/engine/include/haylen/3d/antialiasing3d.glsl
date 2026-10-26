// The antialiasing materials of 3D views, shaders of an app or a plugin that smooth the edges of a view once its samples resolved, before its exposure and its post chain read its light. A source includes this file and is written as a post material of `haylen/3d/post3d.glsl` is: it pastes `haylen_post3d_fragment` into its fragment stage, defines `vec4 haylen_post(HaylenPost p)`, which returns the smooth light of the pixel, pastes `haylen_post3d_main` after it and declares one program with the vertex stage `haylen_post3d_vs`. A stage that reads the depth or the motion of the view pastes `haylen_post3d_depth` or `haylen_post3d_motion`, and one that reads the image of the frame before pastes `haylen_antialiasing3d_history`, which holds what `haylen_antialiasing3d_frame` tells of the frame, or that block alone where it reads no history. The uniform blocks of the source start at binding 3 and its textures at binding 6. The light holds colors premultiplied by their alpha times the exposure of the camera, and compressed as x / (1 + x) in a view of 8 bits.
@include haylen/3d/post3d.glsl

@block haylen_antialiasing3d_frame
// The offset of the samples of this frame and of the frame before as shares of the image, right and down. The frame: 1 when the history holds the frame before and the frames in a row that it gathered while the view held still.
layout(binding=2) uniform haylen_antialiasing3d_params {
    vec4 haylen_antialiasing_offsets;
    vec4 haylen_antialiasing_info;
};

// Where the samples of this frame lie from the center of each pixel, as a share of the image, which the jitter of the material moves in every frame.
vec2 haylen_antialiasing_jitter() {
    return haylen_antialiasing_offsets.xy;
}

// Where the samples of the frame before lay from the center of each pixel, as a share of the image.
vec2 haylen_antialiasing_previous_jitter() {
    return haylen_antialiasing_offsets.zw;
}

// Whether the light is compressed as x / (1 + x), as in a view of 8 bits.
bool haylen_antialiasing_compressed() {
    return haylen_post_view_info.w > 0.5;
}

// Whether the history holds the frame before, which it does not in the first frame of a view, after it changed its size and after a cut of its camera.
bool haylen_antialiasing_has_history() {
    return haylen_antialiasing_info.x > 0.5;
}

// The frames in a row that the history gathered while the view held still, 0 while it moves. A shader that gives the history the share n / (n + 1) of the pixel gathers their plain average.
float haylen_antialiasing_still_frames() {
    return haylen_antialiasing_info.y;
}
@end

@block haylen_antialiasing3d_history
@include_block haylen_antialiasing3d_frame
layout(binding=5) uniform haylen_layer_texture haylen_antialiasing_history;
layout(binding=5) uniform sampler haylen_antialiasing_history_sampler;

// The light that the material drew in the frame before at a place from 0 to 1, filtered between its pixels. A shader that follows the motion of a surface reads it at the place minus `haylen_post_read_motion`. It holds nothing to read while `haylen_antialiasing_has_history` is false.
vec4 haylen_antialiasing_read_history(vec2 place) {
    return textureLod(haylen_layer_sampler(haylen_antialiasing_history, haylen_antialiasing_history_sampler), haylen_layer_point(place), 0.0);
}
@end
