// Every kind of texture and of sampler, with every way to read a texel.
@vs textures_vs
in vec3 position;
out vec3 direction;

void main() {
    direction = position;
    gl_Position = vec4(position.xy, 0.0, 1.0);
}
@end

@fs textures_fs
layout(binding=0) uniform texture2D flat_texture;
layout(binding=1) uniform texture2DArray array_texture;
layout(binding=2) uniform texture3D volume_texture;
layout(binding=3) uniform textureCube cube_texture;
layout(binding=0) uniform sampler smooth_sampler;
@sample_type data_texture unfilterable_float
@sampler_type exact_sampler nonfiltering
layout(binding=4) uniform texture2D data_texture;
layout(binding=1) uniform sampler exact_sampler;
layout(binding=5) uniform itexture2D signed_texture;
layout(binding=6) uniform utexture2DArray unsigned_texture;
in vec3 direction;
layout(location=0) out vec4 frag_color;
layout(location=1) out ivec4 frag_signed;
layout(location=2) out uvec4 frag_unsigned;

void main() {
    vec2 uv = direction.xy * 0.5 + 0.5;
    ivec2 size = textureSize(sampler2D(data_texture, exact_sampler), 0);
    ivec2 pixel = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
    vec4 color = texture(sampler2D(flat_texture, smooth_sampler), uv);
    color += texture(sampler2D(flat_texture, smooth_sampler), uv, -1.0);
    color += textureLod(sampler2D(flat_texture, smooth_sampler), uv, 1.0);
    color += textureGrad(sampler2D(flat_texture, smooth_sampler), uv, dFdx(uv), dFdy(uv));
    color += texture(sampler2DArray(array_texture, smooth_sampler), vec3(uv, 1.0));
    color += textureLod(sampler3D(volume_texture, smooth_sampler), direction, 0.0);
    color += texture(samplerCube(cube_texture, smooth_sampler), direction);
    color += texelFetch(sampler2D(data_texture, exact_sampler), pixel, 0);
    frag_color = color + vec4(textureSize(sampler3D(volume_texture, smooth_sampler), 0), 1.0);
    frag_signed = texelFetch(isampler2D(signed_texture, exact_sampler), pixel, 0);
    frag_unsigned = texelFetch(usampler2DArray(unsigned_texture, exact_sampler), ivec3(pixel, 2), 0);
}
@end

@fs shadows_fs
@sample_type flat_shadow depth
@sample_type array_shadow depth
@sample_type cube_shadow depth
@sample_type depth_texture depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform texture2D flat_shadow;
layout(binding=1) uniform texture2DArray array_shadow;
layout(binding=2) uniform textureCube cube_shadow;
layout(binding=3) uniform texture2D depth_texture;
layout(binding=0) uniform samplerShadow shadow_sampler;
layout(binding=1) uniform sampler depth_sampler;
in vec3 direction;
out vec4 frag_color;

void main() {
    float share = texture(sampler2DShadow(flat_shadow, shadow_sampler), direction);
    share += texture(sampler2DArrayShadow(array_shadow, shadow_sampler), vec4(direction.xy, 1.0, direction.z));
    share += texture(samplerCubeShadow(cube_shadow, shadow_sampler), vec4(direction, 0.5));
    share += texelFetch(sampler2D(depth_texture, depth_sampler), ivec2(gl_FragCoord.xy), 0).x;
    frag_color = vec4(share);
}
@end

@fs samples_fs
@sampler_type samples_sampler nonfiltering
layout(binding=0) uniform texture2DMS view_samples;
layout(binding=0) uniform sampler samples_sampler;
out vec4 frag_color;

void main() {
    vec4 sum = vec4(0.0);
    for (int index = 0; index < 4; ++index) {
        sum += texelFetch(sampler2DMS(view_samples, samples_sampler), ivec2(gl_FragCoord.xy), index);
    }
    frag_color = sum / 4.0;
}
@end

@fs probes_fs
layout(binding=0) uniform textureCubeArray probe_texture;
layout(binding=0) uniform sampler probe_sampler;
in vec3 direction;
out vec4 frag_color;

void main() {
    frag_color = textureLod(samplerCubeArray(probe_texture, probe_sampler), vec4(direction, 3.0), 0.0);
}
@end

@program textures textures_vs textures_fs
@program shadows textures_vs shadows_fs
@program samples textures_vs samples_fs
@program probes textures_vs probes_fs
