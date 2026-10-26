// The colors of a 3D view as a deficiency of color vision sees them, or corrected for it, from the colors of the display through one matrix. Its variant `stereo` draws both eyes of a view of two eyes at once.
@include haylen/3d/stereo3d.glsl

@fs colorvision3d_fs
// The rows of the matrix that turns a color into the one that shows.
layout(binding=0) uniform colorvision3d_params {
    vec4 vision_red;
    vec4 vision_green;
    vec4 vision_blue;
};

@include_block haylen_stereo3d

@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

void main() {
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0);
    vec3 seen = vec3(dot(vision_red.rgb, light.rgb), dot(vision_green.rgb, light.rgb), dot(vision_blue.rgb, light.rgb));
    frag_color = vec4(max(seen, vec3(0.0)), light.a);
}
@end

@program colorvision3d stereo3d_vs colorvision3d_fs
@variants colorvision3d [stereo]
