// The trail that the bright parts of a 3D view leave as they move: each pixel shows the brighter of its color and of what stays of the image that the frame before showed.
@include haylen/3d/stereo3d.glsl

@fs afterimage3d_fs
// The share of the image of the frame before that stays in this one.
layout(binding=0) uniform afterimage3d_params {
    vec4 trail;
};

@include_block haylen_stereo3d

@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
@sampler_type before_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture before_image;
layout(binding=1) uniform sampler before_sampler;

out vec4 frag_color;

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(at), 0);
    vec4 before = texelFetch(haylen_layer_sampler(before_image, before_sampler), haylen_layer_texel(at), 0) * trail.x;

    // A trail too faint for a screen ends, so the image comes to rest.
    before = max(before - 0.0005, vec4(0.0));
    frag_color = max(light, before);
}
@end

@program afterimage3d stereo3d_vs afterimage3d_fs
@variants afterimage3d [stereo]
