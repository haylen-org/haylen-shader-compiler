// The surface of an impostor on the surface contract of `haylen/3d/surface3d.glsl`: a quad that stands upright at the origin of its copy and turns around its vertical axis toward the camera, and shows the frame of an atlas of views of a model, taken around the model at even angles, that faces the camera most, so a far tree costs two triangles. The quad of `graphics3d.newImpostorMesh` runs from -0.5 to 0.5 along x and from 0 to 1 along y, the matrix of each copy gives its width with its x axis and its height with its y axis, and the atlas holds its frames in one row, the first seen from the positive z axis of the model and the next ones turning counter-clockwise seen from above.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The count of the frames of the atlas in the first number.
layout(binding=1) uniform impostor3d_frames {
    vec4 impostor_frames;
};

void haylen_vertex(inout HaylenVertex v) {
    vec3 root = v.model[3].xyz;
    float width = length(v.model[0].xyz);
    float height = length(v.model[1].xyz);
    vec3 toward = v.eye - root;
    toward.y = 0.0;
    toward = dot(toward, toward) > 1e-8 ? normalize(toward) : vec3(0.0, 0.0, 1.0);
    vec3 across = vec3(toward.z, 0.0, -toward.x);
    v.world_position = root + across * (v.object_position.x * width) + vec3(0.0, v.object_position.y * height, 0.0);
    v.world_normal = toward;

    // The frame that faces the camera: the angle of the camera around the model, measured from the z axis of the model as its matrix turns it. The angle starts half a frame before the first frame, so the cut of the arc tangent at a half turn falls between two frames, and a camera straight behind the model never asks a driver for the arc tangent on that cut, which some drivers answer wrongly.
    vec3 facing = normalize(vec3(v.model[2].x, 0.0, v.model[2].z) + vec3(0.0, 0.0, 1e-6));
    float count = max(impostor_frames.x, 1.0);
    float half_frame = 3.14159265 / count;
    vec2 around = vec2(dot(toward, facing), dot(toward, vec3(facing.z, 0.0, -facing.x)));
    vec2 shifted = vec2(around.x * cos(half_frame) - around.y * sin(half_frame), around.x * sin(half_frame) + around.y * cos(half_frame));
    float angle = atan(shifted.y, shifted.x);
    float frame = mod(floor(angle / 6.2831853 * count) + count, count);
    v.custom0 = vec4(frame, count, 0.0, 0.0);
}
@end

@block surface_fragment
// The material of the impostor: the base color in linear light that multiplies the atlas, and its roughness with 1 in its second number when the atlas holds sRGB values that the sampler does not decode.
layout(binding=6) uniform impostor3d_material {
    vec4 impostor_color;
    vec4 impostor_settings;
};

layout(binding=0) uniform texture2D impostor_atlas;
layout(binding=0) uniform sampler impostor_sampler;

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec2 uv = vec2((f.custom0.x + f.uv.x) / f.custom0.y, f.uv.y);
    vec4 texel = texture(sampler2D(impostor_atlas, impostor_sampler), uv);
    if (impostor_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    vec4 color = impostor_color * texel;
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = impostor_settings.x;
}
@end

// An impostor takes texture coordinates and normals, and cuts its outline by its mask in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends, and a blended impostor draws with the variants of `additive` in a view whose camera clears only its depth. An impostor in the views of two eyes that a pass of two views draws at once takes every variant of the views, `additive` ones among them, of the G-buffer of their depth prepass, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
@variants surface3d (lit) (normal) (uv) [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (uv) [mask] [logdepth]
@variants surface3d (additive) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (additive) (uv) [logdepth]
@variants surface3d (gbuffer) (normal) (uv) [mask] [motion] [logdepth]
@variants surface3d (caster) (uv) [mask] [depthmoments]
@variants surface3d (caster) (transmittance) (uv)
@variants surface3d (outline) (normal) (uv) [mask] [logdepth]
@variants surface3d (stereo) (lit) (normal) (uv) [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (uv) [mask] [logdepth]
@variants surface3d (stereo) (gbuffer) (normal) (uv) [mask] [motion] [logdepth]
@variants surface3d (stereo) (caster) (uv) [mask]
@variants surface3d (stereo) (outline) (normal) (uv) [mask] [logdepth]
@variants surface3d (stereo) (additive) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (additive) (uv) [logdepth]
