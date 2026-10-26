// Lays the weighted transparency of a 3D view over its light: the program `weighted3d` reads the sums of the light and the alpha of its blended surfaces, each weighed by its alpha and its distance, and the share of what lies behind them that still shows, and writes their weighted average light premultiplied by the share that they cover, which the blending of the pipeline lays over the view.
@include haylen/screen.glsl

@fs weighted3d_fs
@sampler_type sums_sampler nonfiltering
layout(binding=0) uniform texture2D weighted_sums;
layout(binding=0) uniform sampler sums_sampler;
@sampler_type revealage_sampler nonfiltering
layout(binding=1) uniform texture2D revealage;
layout(binding=1) uniform sampler revealage_sampler;

out vec4 frag_color;

// A pixel that no surface covers keeps what the view holds, and the sum of the weights stays above the smallest that half floats keep, so the average holds no division by 0.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 sums = texelFetch(sampler2D(weighted_sums, sums_sampler), pixel, 0);
    float shown = texelFetch(sampler2D(revealage, revealage_sampler), pixel, 0).r;
    float covered = 1.0 - shown;
    vec3 average = sums.rgb / max(sums.a, 1e-4);
    frag_color = vec4(average * covered, covered);
}
@end

@program weighted3d screen_vs weighted3d_fs
