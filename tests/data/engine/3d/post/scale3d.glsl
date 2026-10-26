// The filter that takes the light of a 3D view drawn at another size than its area, at the resolution scale of its camera, to the size of its area before its output. Each pixel of the area averages the light of the view over the pixels of the view it spans, through a grid of lookups between them, one for each pixel it spans along each side, so a view of twice the size averages two by two pixels as supersampling does, and a smaller view stretches its light between its pixels. Its variant `stereo` takes both eyes of a view of two eyes at once, in the layer of each eye.
@include haylen/3d/stereo3d.glsl

@variants scale3d [stereo]

@fs scale3d_fs
// The settings: how many pixels of the view each pixel of the area spans across and down, and how many lookups each pixel of the area takes along each side. The size: 1 over the size of the view in pixels.
layout(binding=0) uniform scale3d_params {
    vec4 settings;
    vec4 size;
};

@include_block haylen_stereo3d

layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

void main() {
    vec2 start = (gl_FragCoord.xy - 0.5) * settings.xy;
    vec2 spacing = settings.xy / settings.z;
    int lookups = int(settings.z);
    vec4 sum = vec4(0.0);
    for (int y = 0; y < lookups; ++y) {
        for (int x = 0; x < lookups; ++x) {
            vec2 place = start + (vec2(float(x), float(y)) + 0.5) * spacing;
            sum += textureLod(haylen_layer_sampler(light_image, light_sampler), haylen_layer_point(place * size.xy), 0.0);
        }
    }
    frag_color = sum / (settings.z * settings.z);
}
@end

@program scale3d stereo3d_vs scale3d_fs
