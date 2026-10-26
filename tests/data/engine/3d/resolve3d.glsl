// Resolves the samples of the color of a 3D view into its image of one sample, each sample weighted by 1 / (1 + luma), so a very bright sample on an edge does not wash out the dark samples of its pixel.
@include haylen/screen.glsl

@fs resolve3d_fs
// The settings: the count of samples of each pixel in the first number.
layout(binding=0) uniform resolve3d_params {
    vec4 settings;
};
@sampler_type samples_sampler nonfiltering
layout(binding=0) uniform texture2DMS view_samples;
layout(binding=0) uniform sampler samples_sampler;

out vec4 frag_color;

// The samples hold light premultiplied by its alpha, and the weights apply to the alpha too, which keeps the color of a pixel of one light. Light that a color outside sRGB leaves below 0 in luminance weighs as black, so no weight falls to 0 or below.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int count = int(settings.x);
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int index = 0; index < count; ++index) {
        vec4 light = texelFetch(sampler2DMS(view_samples, samples_sampler), pixel, index);
        float weight = 1.0 / (1.0 + max(dot(light.rgb, vec3(0.2126, 0.7152, 0.0722)), 0.0));
        sum += light * weight;
        weights += weight;
    }
    frag_color = sum / weights;
}
@end

@program resolve3d screen_vs resolve3d_fs
