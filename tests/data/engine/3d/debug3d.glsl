// The lines of the debug drawings of a 3D view, which `debug3d` draws over the destination of the view after its image, one instance for each line. The vertex stage places a quad around the line in pixels of the destination, its thickness and one pixel of fade on each side, after it moves an end behind the camera along the line to the front of the camera. The fragment stage fades the edge over its last pixel and hides a line whose depth test is on where the depth of the G-buffer of the view holds a surface in front of it, in the variant compiled with `HAYLEN_TESTED`, which a view takes when the device samples its depth, and with `HAYLEN_LAYER` also for a depth of two eyes, of which it reads the layer of the eye that the third number of the settings names. An instance whose style holds 2 is a band in place of a line, which tints the surfaces of the whole view from the first distance of its start to the second, and the variants without a depth draw nothing of it.
@feature tested HAYLEN_TESTED
@feature layer HAYLEN_LAYER
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl

@vs debug3d_vs
// The view matrix and the projection of the view without jitter. The frame: the size of the area of the view in pixels of the destination and the pixels in a point of the screen. The turn holds the columns of the turn of the positions in clip space, which the turned images of a swapchain pass need and which is the identity elsewhere.
layout(binding=1) uniform debug3d_vs_params {
    mat4 view_matrix;
    mat4 projection;
    vec4 frame;
    vec4 turn;
};

in vec3 line_from;
in vec3 line_to;
in vec4 line_color;
in vec2 line_style;

out vec4 debug3d_color;
out vec2 debug3d_uv;
out float debug3d_across;
out vec2 debug3d_depth;
flat out vec2 debug3d_shape;

void main() {
    vec4 from_view = view_matrix * vec4(line_from, 1.0);
    vec4 to_view = view_matrix * vec4(line_to, 1.0);
    vec4 from_clip = projection * from_view;
    vec4 to_clip = projection * to_view;
    debug3d_color = line_color;
    debug3d_shape = vec2(line_style.x * frame.z * 0.5, line_style.y);
    debug3d_across = 0.0;
    debug3d_depth = vec2(1.0);
    debug3d_uv = vec2(0.0);

    // The six vertices of each instance make two triangles, whose corners lie at either end of the line and on either side of it, or at the corners of the view for a band.
    int index = gl_VertexIndex % 6;
    float end = index == 1 || index == 2 || index == 4 ? 1.0 : 0.0;
    float side = index == 2 || index == 4 || index == 5 ? 1.0 : -1.0;
    if (line_style.y > 1.5) {
        vec2 corner = vec2(end * 2.0 - 1.0, side);
        debug3d_shape.x = 1.0;
        debug3d_depth = line_from.xy;
        debug3d_uv = vec2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
        gl_Position = vec4(mat2(turn.xy, turn.zw) * corner, 0.5, 1.0);
        return;
    }

    // An end behind the camera moves along the line to just in front of it, and a line wholly behind it draws nothing.
    float near_w = 1e-5;
    if (from_clip.w < near_w && to_clip.w < near_w) {
        gl_Position = vec4(0.0, 0.0, 0.5, 1.0);
        return;
    }
    if (from_clip.w < near_w) {
        float t = (near_w - from_clip.w) / (to_clip.w - from_clip.w);
        from_clip = mix(from_clip, to_clip, t);
        from_view = mix(from_view, to_view, t);
    }
    if (to_clip.w < near_w) {
        float t = (near_w - to_clip.w) / (from_clip.w - to_clip.w);
        to_clip = mix(to_clip, from_clip, t);
        to_view = mix(to_view, from_view, t);
    }

    // The corners of a line lie one pixel past its thickness on every side.
    vec2 half_pixels = frame.xy * 0.5;
    vec2 from_place = from_clip.xy / from_clip.w;
    vec2 to_place = to_clip.xy / to_clip.w;
    vec2 along = (to_place - from_place) * half_pixels;
    float length_pixels = length(along);
    vec2 unit = length_pixels > 1e-6 ? along / length_pixels : vec2(1.0, 0.0);
    vec2 normal = vec2(-unit.y, unit.x);
    float reach = debug3d_shape.x + 1.0;
    vec2 offset = (normal * side + unit * (end * 2.0 - 1.0)) * reach / half_pixels;
    vec2 place = mix(from_place, to_place, end) + offset;

    // The distance along the camera reaches the fragments through its share of w, so it interpolates as the line does in perspective.
    float w = mix(from_clip.w, to_clip.w, end);
    float distance = -mix(from_view.z, to_view.z, end);
    debug3d_depth = vec2(distance / w, 1.0 / w);
    debug3d_across = side * reach;
    debug3d_uv = vec2(place.x * 0.5 + 0.5, 0.5 - place.y * 0.5);
    gl_Position = vec4(mat2(turn.xy, turn.zw) * place, 0.5, 1.0);
}
@end

@fs debug3d_fs
// The settings: the share of its distance by which a surface may lie in front of a line without hiding it, 1 in the second number where the destination keeps its colors encoded in sRGB, and the layer of the eye whose depth the variant `layer` reads in the third. The area is the rectangle that the view covers in pixels of the destination and the lines are the lines of the display that the view covers with their parity. The numbers of the view turn a depth into a distance, and the rows of the output turn a linear color of sRGB into the color space of the output.
layout(binding=0) uniform debug3d_fs_params {
    vec4 settings;
    vec4 area;
    vec4 lines;
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 to_output[3];
};
#ifdef HAYLEN_TESTED
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
#ifdef HAYLEN_LAYER
layout(binding=0) uniform texture2DArray depth_image;
#define debug3d_surface_depth(texel) texelFetch(sampler2DArray(depth_image, depth_sampler), ivec3(texel, int(settings.z)), 0).r
#else
layout(binding=0) uniform texture2D depth_image;
#define debug3d_surface_depth(texel) texelFetch(sampler2D(depth_image, depth_sampler), texel, 0).r
#endif
layout(binding=0) uniform sampler depth_sampler;
#endif

in vec4 debug3d_color;
in vec2 debug3d_uv;
in float debug3d_across;
in vec2 debug3d_depth;
flat in vec2 debug3d_shape;
out vec4 frag_color;

@include_block haylen_view3d
@include_block haylen_srgb
@include_block haylen_encode
@include_block haylen_lines3d

void main() {
    if (haylen_skips_line(lines.xy, area, debug3d_uv)) {
        discard;
    }

#ifdef HAYLEN_TESTED
    if (debug3d_shape.y > 0.5) {
        ivec2 size = ivec2(view_size.xy);
        ivec2 at = clamp(ivec2(debug3d_uv * view_size.xy), ivec2(0), size - 1);
        float depth = debug3d_surface_depth(at);
        float surface = haylen_view_distance(depth, view_size, view_offsets, view_depth);
        bool hidden = debug3d_shape.y > 1.5 ? surface < debug3d_depth.x || surface >= debug3d_depth.y : surface < debug3d_depth.x / debug3d_depth.y * (1.0 - settings.x);
        if (hidden) {
            discard;
        }
    }
#else
    if (debug3d_shape.y > 1.5) {
        discard;
    }
#endif

    float alpha = clamp(debug3d_shape.x + 0.5 - abs(debug3d_across), 0.0, 1.0) * debug3d_color.a;
    vec3 linear = haylen_decode_srgb(debug3d_color.rgb);
    vec3 output_color = clamp(mat3(to_output[0].xyz, to_output[1].xyz, to_output[2].xyz) * linear, 0.0, 1.0);
    if (settings.y > 0.5) {
        output_color = haylen_encode_srgb(output_color);
    }
    frag_color = vec4(output_color * alpha, alpha);
}
@end

@program debug3d debug3d_vs debug3d_fs
@variants debug3d [tested|tested layer]
