// The post materials of 3D views, shaders of an app or a plugin that a view runs on its image at a stage of its post chain, such as a vignette, scanlines, a palette of a screen, an outline or a glow. A source includes this file, pastes `haylen_post3d_fragment` into its fragment stage, declares its own uniform blocks from binding 2 and its own textures from binding 5, defines `vec4 haylen_post(HaylenPost p)`, which returns the color of the pixel, pastes `haylen_post3d_main` after it and declares its program with the vertex stage `haylen_post3d_vs`. A stage that reads the G-buffer of the view pastes `haylen_post3d_depth`, `haylen_post3d_normals` or `haylen_post3d_motion` after `haylen_post3d_fragment`, and the material asks the view for what they declare. A material of several passes declares the program of each pass as a variant of its program with `@feature` and a `@variants` tag that names its program, such as `@variants glow [bright] [stereo]`, and each pass reads the image of the pass before it. The image holds colors premultiplied by their alpha: light times the exposure at the stages of the scene and the lens, linear colors of the display at the stage of the display, and the encoded colors of the destination at the stage of the output. Every program also compiles with the feature `stereo` for a view of two eyes, which draws both eyes at once in a pass of two views into images that are arrays of two layers, the first eye in the first layer: the functions of the library read the layer of the eye of each pixel and the numbers of that eye, which `haylen_eye` names, so the same code of a material draws both kinds of view. The library gives the variant with `stereo` only to a program without a `@variants` tag of its own, so a material that declares its variants keeps the group `[stereo]` in them.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl

@variants * [stereo]

@vs haylen_post3d_vs
@requires multiview feature=stereo
@include_block haylen_screen_corner

#ifdef HAYLEN_STEREO
flat out int haylen_view_eye;
#endif

void main() {
    haylen_screen_place();
#ifdef HAYLEN_STEREO
    haylen_view_eye = int(gl_ViewIndex);
#endif
}
@end

@block haylen_post3d_fragment
@include_block haylen_stereo3d

// The size of the image that the pass draws in pixels in its first two numbers and 1 over it in its last two, then the numbers of the view that `haylen/3d/view3d.glsl` reads, whose size row holds the size of the G-buffer of the view, then a row with the depth that the depth image holds where no surface drew, the exposure that the light holds, the pixels of the view in a point of the screen and 1 where the light is compressed as x / (1 + x), and last the left and top edges of the view in the whole image it draws a part of, as a tile of a capture does, and the size of that image in pixels. A view of two eyes holds the four rows of the view for each eye, which the names of the rows read for the eye of the pixel.
#ifdef HAYLEN_STEREO
layout(binding=0) uniform haylen_post3d_params {
    vec4 haylen_post_size;
    vec4 haylen_post_eye_view_size[2];
    vec4 haylen_post_eye_view_projection[2];
    vec4 haylen_post_eye_view_offsets[2];
    vec4 haylen_post_eye_view_depth[2];
    vec4 haylen_post_view_info;
    vec4 haylen_post_image_place;
};
#define haylen_post_view_size haylen_post_eye_view_size[haylen_eye]
#define haylen_post_view_projection haylen_post_eye_view_projection[haylen_eye]
#define haylen_post_view_offsets haylen_post_eye_view_offsets[haylen_eye]
#define haylen_post_view_depth haylen_post_eye_view_depth[haylen_eye]
#else
layout(binding=0) uniform haylen_post3d_params {
    vec4 haylen_post_size;
    vec4 haylen_post_view_size;
    vec4 haylen_post_view_projection;
    vec4 haylen_post_view_offsets;
    vec4 haylen_post_view_depth;
    vec4 haylen_post_view_info;
    vec4 haylen_post_image_place;
};
#endif
layout(binding=0) uniform haylen_layer_texture haylen_post_image;
layout(binding=0) uniform sampler haylen_post_sampler;
layout(binding=1) uniform haylen_layer_texture haylen_post_light;
layout(binding=1) uniform sampler haylen_post_light_sampler;

in vec2 uv;
out vec4 frag_color;

// What the material reads of a pixel: its place on the image from 0 to 1 from the top-left corner, its place in pixels, the size of the image in pixels and the color of the image there.
struct HaylenPost {
    vec2 uv;
    vec2 pixel;
    vec2 size;
    vec4 color;
};

@include_block haylen_view3d

// The color of the image that the pass reads at a place from 0 to 1, filtered between its pixels, such as to read the pixels around the one the material draws. The first pass reads the image of the view, and every later pass reads the image that the pass before it drew.
vec4 haylen_post_read(vec2 place) {
    return textureLod(haylen_layer_sampler(haylen_post_image, haylen_post_sampler), haylen_layer_point(place), 0.0);
}

// The color of the image of the view at a place from 0 to 1, as the material received it, which the last pass of a glow adds its light to.
vec4 haylen_post_read_light(vec2 place) {
    return textureLod(haylen_layer_sampler(haylen_post_light, haylen_post_light_sampler), haylen_layer_point(place), 0.0);
}

// The pixels of the view in a point of the screen, so a pattern keeps its size on screens of any density.
float haylen_post_points() {
    return haylen_post_view_info.z;
}

// The place of a pixel of the last pass in the whole image, in pixels from its top-left corner, so a pattern joins across the tiles of a capture.
vec2 haylen_post_image_pixel(vec2 pixel) {
    return haylen_post_image_place.xy + pixel;
}

// The pixel of the G-buffer of the view under a place from 0 to 1 of the image.
ivec2 haylen_post_view_texel(vec2 place) {
    ivec2 last = ivec2(haylen_post_view_size.xy) - 1;
    return clamp(ivec2(place * haylen_post_view_size.xy), ivec2(0), last);
}
@end

@block haylen_post3d_depth
@sample_type haylen_post_depth depth
@sampler_type haylen_post_depth_sampler nonfiltering
layout(binding=2) uniform haylen_layer_texture haylen_post_depth;
layout(binding=2) uniform sampler haylen_post_depth_sampler;

// The depth that the depth image of the view holds at a place from 0 to 1.
float haylen_post_read_depth(vec2 place) {
    return texelFetch(haylen_layer_sampler(haylen_post_depth, haylen_post_depth_sampler), haylen_layer_texel(haylen_post_view_texel(place)), 0).r;
}

// Whether a surface of the view drew at a place from 0 to 1, where the sky and the clear color show otherwise.
bool haylen_post_surface(vec2 place) {
    return haylen_post_read_depth(place) != haylen_post_view_info.x;
}

// The distance in meters along the camera of the surface at a place from 0 to 1.
float haylen_post_distance(vec2 place) {
    return haylen_view_distance(haylen_post_read_depth(place), haylen_post_view_size, haylen_post_view_offsets, haylen_post_view_depth);
}

// The point in the space of the camera of the surface at a place from 0 to 1, with the camera looking along negative z.
vec3 haylen_post_position(vec2 place) {
    ivec2 texel = haylen_post_view_texel(place);
    float depth = texelFetch(haylen_layer_sampler(haylen_post_depth, haylen_post_depth_sampler), haylen_layer_texel(texel), 0).r;
    return haylen_view_position(vec2(texel) + 0.5, depth, haylen_post_view_size, haylen_post_view_projection, haylen_post_view_offsets, haylen_post_view_depth);
}
@end

@block haylen_post3d_normals
@sampler_type haylen_post_normals_sampler nonfiltering
layout(binding=3) uniform haylen_layer_texture haylen_post_normals;
layout(binding=3) uniform sampler haylen_post_normals_sampler;

// The normal in the world of the surface at a place from 0 to 1, of length 1.
vec3 haylen_post_normal(vec2 place) {
    return haylen_unfold_normal(texelFetch(haylen_layer_sampler(haylen_post_normals, haylen_post_normals_sampler), haylen_layer_texel(haylen_post_view_texel(place)), 0).rg);
}

// The identity of the instance at a place from 0 to 1, which tells it from the instances around it, and 1 for a raw shader, which writes none.
float haylen_post_identity(vec2 place) {
    return texelFetch(haylen_layer_sampler(haylen_post_normals, haylen_post_normals_sampler), haylen_layer_texel(haylen_post_view_texel(place)), 0).a;
}

// The roughness of the surface at a place from 0 to 1, from 0 for a mirror to 1.
float haylen_post_roughness(vec2 place) {
    return texelFetch(haylen_layer_sampler(haylen_post_normals, haylen_post_normals_sampler), haylen_layer_texel(haylen_post_view_texel(place)), 0).b;
}
@end

@block haylen_post3d_motion
@sampler_type haylen_post_motion_sampler nonfiltering
layout(binding=4) uniform haylen_layer_texture haylen_post_motion;
layout(binding=4) uniform sampler haylen_post_motion_sampler;

// How far the surface at a place from 0 to 1 moved on the image since the frame before, as a share of the image, current minus previous, so the place it came from is the place minus the motion.
vec2 haylen_post_read_motion(vec2 place) {
    return texelFetch(haylen_layer_sampler(haylen_post_motion, haylen_post_motion_sampler), haylen_layer_texel(haylen_post_view_texel(place)), 0).rg / haylen_post_view_size.xy;
}
@end

@block haylen_post3d_main
void main() {
    HaylenPost p;
    p.uv = uv;
    p.pixel = uv * haylen_post_size.xy;
    p.size = haylen_post_size.xy;
    p.color = haylen_post_read(uv);
    frag_color = haylen_post(p);
}
@end
