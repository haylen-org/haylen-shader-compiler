// The mix of an effect of the post chain of a 3D camera that a mask limits: the light or the colors that the effect returned where the mask covers the pixel, the ones it read everywhere else, and a share of each at the smoothed edges of the mask. A view of two eyes mixes the images of both eyes at once in a pass of two views with the feature `stereo`.
@include haylen/3d/stereo3d.glsl

@variants mask3d [stereo]

@fs mask3d_fs
// The settings: 1 in the first number to change the pixels that the mask leaves out instead of those it covers.
layout(binding=0) uniform mask3d_params {
    vec4 settings;
};

@include_block haylen_stereo3d

layout(binding=0) uniform haylen_layer_texture input_image;
layout(binding=0) uniform sampler input_sampler;
layout(binding=1) uniform haylen_layer_texture effect_image;
layout(binding=1) uniform sampler effect_sampler;
layout(binding=2) uniform haylen_layer_texture mask_image;
layout(binding=2) uniform sampler mask_sampler;

in vec2 uv;
out vec4 frag_color;

// The green channel of the mask holds the share of the pixel that the surfaces of the mask cover in sight.
void main() {
    float covered = texture(haylen_layer_sampler(mask_image, mask_sampler), haylen_layer_point(uv)).g;
    float share = settings.x > 0.5 ? 1.0 - covered : covered;
    vec4 before = texture(haylen_layer_sampler(input_image, input_sampler), haylen_layer_point(uv));
    vec4 after = texture(haylen_layer_sampler(effect_image, effect_sampler), haylen_layer_point(uv));
    frag_color = mix(before, after, share);
}
@end

@program mask3d stereo3d_vs mask3d_fs
