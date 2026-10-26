// Keeps the light that a 3D view drew for the effects of the next frame, such as its reflections and indirect light: the program `history3d` reads the image of the view after its samples resolved, expands the light of a view of 8 bits and divides it by the exposure of the view, so the history holds the light of the surfaces themselves.
@include haylen/screen.glsl
@include haylen/tone3d.glsl

@fs history3d_fs
// The settings: 1 over the exposure of the view and 1 for a view of 8 bits, which keeps its light compressed.
layout(binding=0) uniform history3d_params {
    vec4 settings;
};
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform texture2D view_light;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

@include_block haylen_tone3d

void main() {
    vec4 light = texelFetch(sampler2D(view_light, light_sampler), ivec2(gl_FragCoord.xy), 0);
    vec3 color = light.a > 0.0 ? light.rgb / light.a : vec3(0.0);
    if (settings.y > 0.5) {
        color = haylen_expand_light(color);
    }
    frag_color = vec4(color * settings.x, 1.0);
}
@end

@program history3d screen_vs history3d_fs
